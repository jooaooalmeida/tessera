// Tessera demo host: GLFW + Metal.
//
//   tessera_demo                       interactive
//   tessera_demo --shot out.png [opts] render offscreen and save a PNG (for docs and testing)
//     --frames N        frames to simulate at 60 fps (default 90)
//     --tab NAME        open a tab, --sub N picks its subtab
//     --light           light theme        --closed   menu hidden
//     --search TEXT     type into search   --toasts   show sample notifications
//     --click X,Y       click at a point     --rclick X,Y   right-click
//     --drag X,Y,X2,Y2  press, move and keep holding (to capture a drag in progress)
//     --dragrel X,Y,X2,Y2  the same, then release
//                       (actions run in order, one every 12 frames from frame 20)
//     --move X,Y        final mouse position (hover states)
//     --crop X,Y,W,H    save only this region (points), at full pixel density
//     --zoom N          upscale the saved image N times (nearest neighbour)
//     --shift           hold Shift for the whole run
//     --size WxH        window size in points (default 1280x800)
//     --configs DIR     use this config folder as-is (default: a fresh temporary one)
//     --scale F         interface scale (1.25 = 125%)   --lang FILE  load a language file
//   tessera_demo --export-lang FILE    write a translation template with every key, then exit
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_metal.h"
#include <tessera/tessera.h>
#include "demo.h"
#include "blur_metal.h"   // optional: background blur behind see-through panels

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>

struct Args {
    const char* shot = nullptr;
    int frames = 90;
    const char* tab = nullptr;
    int sub = 0;
    bool light = false, closed = false, toasts = false, shift = false;
    const char* search = nullptr;
    struct Action { int kind; ImVec2 a, b; };   // 0 click, 1 right click, 2 drag
    std::vector<Action> actions;
    float crop[4] = {0, 0, 0, 0};
    int zoom = 1;
    ImVec2 move = ImVec2(-1, -1);
    int w = 1280, h = 800;
    float scale = 0.f;
    const char* lang = nullptr;
    const char* export_lang = nullptr;
    const char* configs = nullptr;
};

static ImVec2 parse_xy(const char* s) { float x = 0, y = 0; sscanf(s, "%f,%f", &x, &y); return ImVec2(x, y); }

static Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; i++) {
        auto is = [&](const char* f) { return strcmp(argv[i], f) == 0 && i + 1 < argc; };
        if (is("--shot")) a.shot = argv[++i];
        else if (is("--frames")) a.frames = atoi(argv[++i]);
        else if (is("--tab")) a.tab = argv[++i];
        else if (is("--sub")) a.sub = atoi(argv[++i]);
        else if (is("--search")) a.search = argv[++i];
        else if (is("--click")) a.actions.push_back({0, parse_xy(argv[++i]), ImVec2()});
        else if (is("--rclick")) a.actions.push_back({1, parse_xy(argv[++i]), ImVec2()});
        else if (is("--drag") || is("--dragrel")) { int kind = strcmp(argv[i], "--drag") ? 3 : 2; float v[4] = {}; sscanf(argv[++i], "%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]); a.actions.push_back({kind, ImVec2(v[0], v[1]), ImVec2(v[2], v[3])}); }
        else if (is("--zoom")) a.zoom = atoi(argv[++i]);
        else if (is("--crop")) sscanf(argv[++i], "%f,%f,%f,%f", &a.crop[0], &a.crop[1], &a.crop[2], &a.crop[3]);
        else if (is("--move")) a.move = parse_xy(argv[++i]);
        else if (is("--size")) sscanf(argv[++i], "%dx%d", &a.w, &a.h);
        else if (is("--scale")) a.scale = (float)atof(argv[++i]);
        else if (is("--lang")) a.lang = argv[++i];
        else if (is("--export-lang")) a.export_lang = argv[++i];
        else if (is("--configs")) a.configs = argv[++i];
        else if (!strcmp(argv[i], "--light")) a.light = true;
        else if (!strcmp(argv[i], "--closed")) a.closed = true;
        else if (!strcmp(argv[i], "--toasts")) a.toasts = true;
        else if (!strcmp(argv[i], "--shift")) a.shift = true;
    }
    return a;
}

static bool save_png(const char* path, const void* bgra, int w, int h, size_t stride, int zoom) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef src = CGBitmapContextCreate((void*)bgra, w, h, 8, stride, cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGImageRef img = CGBitmapContextCreateImage(src);
    CGContextRelease(src);
    CGContextRef ctx = nullptr;
    if (zoom > 1) {   // nearest-neighbour upscale, to inspect pixels
        ctx = CGBitmapContextCreate(nullptr, w * zoom, h * zoom, 8, 0, cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
        CGContextDrawImage(ctx, CGRectMake(0, 0, w * zoom, h * zoom), img);
        CGImageRelease(img);
        img = CGBitmapContextCreateImage(ctx);
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8*)path, (CFIndex)strlen(path), false);
    CGImageDestinationRef dst = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
    bool ok = false;
    if (dst) { CGImageDestinationAddImage(dst, img, nullptr); ok = CGImageDestinationFinalize(dst); CFRelease(dst); }
    CFRelease(url); CGImageRelease(img); if (ctx) CGContextRelease(ctx); CGColorSpaceRelease(cs);
    return ok;
}

// A stand-in for the game scene behind the menu.
static void draw_backdrop() {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImVec2 d = ImGui::GetIO().DisplaySize;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), d, IM_COL32(28, 36, 52, 255), IM_COL32(40, 52, 66, 255), IM_COL32(22, 30, 34, 255), IM_COL32(14, 18, 26, 255));
    for (int i = 0; i < 9; i++) {   // soft horizon bands
        float y = d.y * (0.55f + i * 0.05f);
        dl->AddRectFilled(ImVec2(0, y), ImVec2(d.x, y + d.y * 0.05f), IM_COL32(0, 0, 0, 10 + i * 4));
    }
}

int main(int argc, char** argv) {
    Args args = parse(argc, argv);
    const bool shot = args.shot != nullptr;

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    if (shot) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(args.w, args.h, "Tessera", nullptr, nullptr);
    if (!window) return 1;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // feed the gamepad (the menu's navigation uses it)
    io.IniFilename = nullptr;   // no imgui.ini: Tessera keeps its settings in configs/

    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> queue = [device newCommandQueue];
    ImGui_ImplGlfw_InitForOther(window, true);
    ImGui_ImplMetal_Init(device);
    blur_metal_install(device, MTLPixelFormatBGRA8Unorm);

    NSWindow* nswin = glfwGetCocoaWindow(window);
    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.device = device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = NO;   // the blur reads the frame back
    nswin.contentView.layer = layer;
    nswin.contentView.wantsLayer = YES;

    // --- Tessera ---
    ts::shell::Options opt;
    opt.title = "Tessera";
    opt.menu_key = ImGuiKey_Insert;
    opt.language_dir = demo_asset("lang");   // translations listed in Settings > Interface
    if (shot) {   // never touch real configs from a screenshot run, and start clean every time
        opt.config_dir = args.configs ? args.configs : "/tmp/tessera-shot-configs";   // --configs: reproduce someone's saved state
        std::error_code ec;
        if (!args.configs) std::filesystem::remove_all(opt.config_dir, ec);
    }
    demo_options(opt);
    ts::shell::init(opt);
    demo_build();
    if (shot) {
        ts::theme::set_dark(!args.light);
        if (args.tab) ts::shell::select(args.tab, args.sub);
        if (args.closed) ts::shell::set_open(false);
        if (args.scale > 0.f) ts::shell::set_scale(args.scale);
    }
    if (args.export_lang) { bool ok = ts::i18n::export_template(args.export_lang); printf("%s %s\n", ok ? "wrote" : "FAILED", args.export_lang); return ok ? 0 : 1; }
    if (args.lang) { std::string err; if (!ts::i18n::load(args.lang, &err)) fprintf(stderr, "%s\n", err.c_str()); }

    MTLRenderPassDescriptor* rpd = [MTLRenderPassDescriptor new];
    id<MTLTexture> target = nil;
    int frame = 0;

    while (!glfwWindowShouldClose(window)) {
        @autoreleasepool {
            glfwPollEvents();
            int fw, fh;
            glfwGetFramebufferSize(window, &fw, &fh);
            id<CAMetalDrawable> drawable = nil;
            if (shot) {
                if (!target || (int)target.width != fw || (int)target.height != fh) {
                    MTLTextureDescriptor* td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:fw height:fh mipmapped:NO];
                    td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
                    td.storageMode = MTLStorageModeShared;   // readable by the CPU after the GPU finishes
                    target = [device newTextureWithDescriptor:td];
                }
            } else {
                layer.drawableSize = CGSizeMake(fw, fh);
                drawable = [layer nextDrawable];
                if (!drawable) continue;
            }
            id<MTLCommandBuffer> cmd = [queue commandBuffer];
            rpd.colorAttachments[0].clearColor = MTLClearColorMake(0.06, 0.07, 0.09, 1.0);
            rpd.colorAttachments[0].texture = shot ? target : drawable.texture;
            rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
            rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

            ImGui_ImplMetal_NewFrame(rpd);
            ImGui_ImplGlfw_NewFrame();
            if (shot) {
                io.DeltaTime = 1.f / 60.f;   // deterministic animations
                if (args.shift && frame == 1) { io.AddKeyEvent(ImGuiMod_Shift, true); io.AddKeyEvent(ImGuiKey_LeftShift, true); }
                int k = frame - 20;
                for (size_t i = 0; i < args.actions.size(); i++) {
                    const Args::Action& ac = args.actions[i];
                    int at = (int)i * 12;
                    if (k == at - 1) io.AddMousePosEvent(ac.a.x, ac.a.y);
                    if (ac.kind >= 2) {   // 2 = drag and keep holding, 3 = drag and release
                        if (k == at) io.AddMouseButtonEvent(0, true);
                        if (k > at && k <= at + 10) { float t = (k - at) / 10.f; io.AddMousePosEvent(ac.a.x + (ac.b.x - ac.a.x) * t, ac.a.y + (ac.b.y - ac.a.y) * t); }
                        if (ac.kind == 3 && k == at + 11) io.AddMouseButtonEvent(0, false);
                    } else {
                        if (k == at) io.AddMouseButtonEvent(ac.kind, true);
                        if (k == at + 1) io.AddMouseButtonEvent(ac.kind, false);
                    }
                }
                int after = 20 + (int)args.actions.size() * 12 + 2;
                bool dragging = !args.actions.empty() && args.actions.back().kind == 2;
                if (frame == after && args.move.x >= 0 && !dragging) io.AddMousePosEvent(args.move.x, args.move.y);
                else if (frame == after && args.actions.empty()) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
                if (args.toasts && frame == 5) {
                    ts::shell::notify("Config saved", "Legit", ts::shell::Toast::Success);
                    ts::shell::notify("Careful", "Triggerbot is bound to a key you also use to walk.", ts::shell::Toast::Warning);
                }
            }
            ImGui::NewFrame();
            if (shot && args.search && frame == 2) ts::shell::set_search(args.search);

            draw_backdrop();
            demo_frame();
            ts::shell::render();

            ImGui::Render();
            // the background layer, a blurred copy of it for see-through panels, then the rest
            blur_metal_render(ImGui::GetDrawData(), cmd, rpd, shot ? target : drawable.texture);

            if (shot && ++frame >= args.frames) {
                [cmd commit];
                [cmd waitUntilCompleted];
                std::vector<uint8_t> px((size_t)fw * fh * 4);
                [target getBytes:px.data() bytesPerRow:(NSUInteger)fw * 4 fromRegion:MTLRegionMake2D(0, 0, fw, fh) mipmapLevel:0];
                int cx = 0, cy = 0, cw = fw, ch = fh;
                if (args.crop[2] > 0.f) {   // crop in points -> pixels
                    float sx = (float)fw / args.w, sy = (float)fh / args.h;
                    cx = std::max(0, (int)(args.crop[0] * sx)); cy = std::max(0, (int)(args.crop[1] * sy));
                    cw = std::min(fw - cx, (int)(args.crop[2] * sx)); ch = std::min(fh - cy, (int)(args.crop[3] * sy));
                }
                std::vector<uint8_t> out((size_t)cw * ch * 4);   // tight copy: CG reads stride * height bytes
                for (int row = 0; row < ch; row++) memcpy(out.data() + (size_t)row * cw * 4, px.data() + ((size_t)(cy + row) * fw + cx) * 4, (size_t)cw * 4);
                bool ok = save_png(args.shot, out.data(), cw, ch, (size_t)cw * 4, args.zoom);
                printf("%s %s (%dx%d)\n", ok ? "saved" : "FAILED", args.shot, cw, ch);
                break;
            }
            if (!shot) [cmd presentDrawable:drawable];
            [cmd commit];
        }
    }

    ts::shell::shutdown();
    ImGui_ImplMetal_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
