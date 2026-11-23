// Renders every page of the demo menu headlessly and prints a hash of the draw data per page, so
// two revisions of Tessera can be compared for identical output (see render_diff.py).
// Compiled against one revision's single header and demo; it may use internals of that revision.
#define TESSERA_IMPLEMENTATION
#include "tessera.h"
#include "demo.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

// The calls the harness needs, for each API level it has to build against (the base revision may
// be older than the working tree).
struct Page { std::string name; void* tab; int sub; };
#if !defined(TESSERA_API_LEVEL)   // 0.2: everything in ts::
static void ts_render() { ts::render(); }
static void ts_init_for_diff() {
    ts::Options o;
    o.config_dir = "/tmp/tessera-render-diff";
    o.load_last_config = false;
    ts::init(o);
}
static void ts_pin_watermark() { ts::overlay::watermark_segments([] { return std::vector<std::string>{"nova", "60 fps", "12:00"}; }); }
static std::vector<Page> pages() {
    std::vector<Page> r;
    for (auto& t : ts::ctx().tabs)
        for (size_t i = 0; i < t->subs_.size(); i++) r.push_back({t->name() + " / " + t->subs_[i]->name(), t.get(), (int)i});
    return r;
}
static void select_page(const Page& p) { ts::select(((ts::Tab*)p.tab)->name(), p.sub); }
static void ts_close() { ts::set_open(false); }
static void ts_shutdown() { ts::shutdown(); }
#else   // 3: module namespaces
static void ts_render() { ts::shell::render(); }
static void ts_init_for_diff() {
    ts::shell::Options o;
    o.config_dir = "/tmp/tessera-render-diff";
    o.load_last_config = false;
    ts::shell::init(o);
}
static void ts_pin_watermark() { ts::overlay::watermark_segments([] { return std::vector<std::string>{"nova", "60 fps", "12:00"}; }); }
static std::vector<Page> pages() {
    std::vector<Page> r;
    for (auto& t : ts::ctx().tabs)
        for (size_t i = 0; i < t->subs_.size(); i++) r.push_back({t->name() + " / " + t->subs_[i]->name(), t.get(), (int)i});
    return r;
}
static void select_page(const Page& p) { ts::shell::select(((ts::shell::Tab*)p.tab)->name(), p.sub); }
static void ts_close() { ts::shell::set_open(false); }
static void ts_shutdown() { ts::shell::shutdown(); }
#endif

static uint64_t fnv(uint64_t h, const void* p, size_t n) {
    const unsigned char* b = (const unsigned char*)p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

static ImDrawData* frame(int n) {
    for (int i = 0; i < n; i++) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1280, 800);
        io.DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        demo_frame();
        ts_render();
        ImGui::Render();
        ImDrawData* dd = ImGui::GetDrawData();
        if (dd && dd->Textures)
            for (ImTextureData* t : *dd->Textures) {
                if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) { t->SetTexID((ImTextureID)1); t->SetStatus(ImTextureStatus_OK); }
                else if (t->Status == ImTextureStatus_WantDestroy) { t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
            }
    }
    return ImGui::GetDrawData();
}

static void dump(const char* name, ImDrawData* dd, FILE* detail) {
    uint64_t h = 1469598103934665603ull;
    int vtx = 0;
    for (ImDrawList* dl : dd->CmdLists) {
        for (const ImDrawVert& v : dl->VtxBuffer) {
            int q[2] = {(int)std::lround(v.pos.x * 64.f), (int)std::lround(v.pos.y * 64.f)};   // 1/64 px
            h = fnv(h, q, sizeof q);
            h = fnv(h, &v.col, sizeof v.col);
        }
        vtx += dl->VtxBuffer.Size;
        if (detail) {
            fprintf(detail, "== %s list %s vtx %d\n", name, dl->_OwnerName ? dl->_OwnerName : "?", dl->VtxBuffer.Size);
            for (const ImDrawVert& v : dl->VtxBuffer) fprintf(detail, "%.2f %.2f %08X\n", v.pos.x, v.pos.y, v.col);
        }
    }
    printf("%-40s vtx %6d  %016llx\n", name, vtx, (unsigned long long)h);
}

// demo_build() lost its layout path argument when JSON layouts were removed
template <class F> static void build(F f) {
    if constexpr (std::is_invocable_v<F, const char*>) f("");
    else f();
}

int main(int argc, char** argv) {
    FILE* detail = argc > 1 ? fopen(argv[1], "w") : nullptr;
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigMacOSXBehaviors = false;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.AddMousePosEvent(-5000.f, -5000.f);
    ts_init_for_diff();
    build(demo_build);
    // the watermark's clock would make runs differ by the minute
    ts_pin_watermark();
    frame(120);
    for (const Page& p : pages()) {
        select_page(p);
        dump(p.name.c_str(), frame(90), detail);
    }
    ts_close();
    dump("closed", frame(90), detail);
    ts_shutdown();
    ImGui::DestroyContext();
    if (detail) fclose(detail);
    return 0;
}
