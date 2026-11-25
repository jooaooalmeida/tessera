// Background blur for Tessera on Metal (shell::set_blur_hook): behind the menu and overlays when
// users make them see-through. Objective-C++ (include it from a .mm file).
//
// Metal can't read the attachment a render pass is drawing into, so this blurs what was drawn
// *before the UI*: your game's frame (and here, the demo's backdrop and the overlays drawn under
// the menu). Per frame:
//   blur_metal_begin_frame();                        once, before anything
//   ... render your scene into `target` ...
//   blur_metal_prepare(cmd, target);                 a blurred, half-size copy of it
//   blur_metal_set_encoder(enc);                     the encoder ImGui_ImplMetal_RenderDrawData uses
//   ImGui_ImplMetal_RenderDrawData(draw_data, cmd, enc);
// The hook then draws the matching part of the blurred copy under each see-through panel. `target`
// must be readable: a CAMetalLayer needs framebufferOnly = NO.
//
// examples/glfw_metal/main.mm renders ImGui's background layer (the backdrop and overlays) first,
// prepares the blur from it, then draws the rest of the UI on top: blur_metal_render() below.
#pragma once

#import <Metal/Metal.h>
#include "imgui.h"
#include "imgui_impl_metal.h"
#include <tessera/tessera.h>

#include <algorithm>

namespace blur_metal {

struct State {
    id<MTLDevice> device = nil;
    id<MTLRenderPipelineState> blur = nil, composite = nil;
    id<MTLSamplerState> sampler = nil;
    id<MTLTexture> work[2] = {nil, nil};   // half the frame's size; the result ends in work[1]
    id<MTLRenderCommandEncoder> encoder = nil;
    MTLPixelFormat format = MTLPixelFormatBGRA8Unorm;
    float fb_w = 0.f, fb_h = 0.f;          // the frame the copy was made from, pixels
    bool ready = false;                    // prepared this frame
};
inline State& state() { static State s; return s; }

// two uniform blocks of 8 floats (float2 + float2 + float4 / float4 + float4 in the shaders)
struct BlurUniforms { float dir[2], texel[2], params[4]; };        // params.x: tap spacing
struct CompositeUniforms { float rect[4], params[4]; };            // rect: min.xy max.xy; params: fb w, fb h, rounding, alpha

static const char* kShaders = R"(
#include <metal_stdlib>
using namespace metal;
struct VOut { float4 pos [[position]]; float2 uv; };
vertex VOut vs(uint vid [[vertex_id]]) {
    float2 p = float2(float((vid << 1) & 2), float(vid & 2));
    VOut o;
    o.uv = p;
    o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}
struct BlurU { float2 dir; float2 texel; float4 params; };
fragment float4 blur(VOut in [[stage_in]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]], constant BlurU& u [[buffer(0)]]) {
    const float w[5] = {0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216};
    float4 c = t.sample(s, in.uv) * w[0];
    for (int k = 1; k < 5; k++) {
        float2 o = u.dir * u.texel * (float(k) * u.params.x);
        c += t.sample(s, in.uv + o) * w[k];
        c += t.sample(s, in.uv - o) * w[k];
    }
    return c;
}
struct CompU { float4 rect; float4 params; };
fragment float4 composite(VOut in [[stage_in]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]], constant CompU& u [[buffer(0)]]) {
    float2 p = in.pos.xy, mn = u.rect.xy, mx = u.rect.zw;
    float r = u.params.z;
    float2 q = abs(p - (mn + mx) * 0.5) - ((mx - mn) * 0.5 - r);
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;   // rounded-rect distance
    float4 c = t.sample(s, p / u.params.xy);
    return float4(c.rgb, clamp(0.5 - d, 0.0, 1.0) * u.params.w);
}
)";

inline id<MTLTexture> make_target(NSUInteger w, NSUInteger h) {
    State& s = state();
    MTLTextureDescriptor* td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:s.format width:w height:h mipmapped:NO];
    td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    td.storageMode = MTLStorageModePrivate;
    return [s.device newTextureWithDescriptor:td];
}

inline void pass(id<MTLCommandBuffer> cmd, id<MTLTexture> from, id<MTLTexture> to, float dx, float dy, float spacing) {
    State& s = state();
    MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor new];
    rp.colorAttachments[0].texture = to;
    rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> e = [cmd renderCommandEncoderWithDescriptor:rp];
    [e setRenderPipelineState:s.blur];
    [e setFragmentTexture:from atIndex:0];
    [e setFragmentSamplerState:s.sampler atIndex:0];
    BlurUniforms u = {{dx, dy}, {1.f / (float)from.width, 1.f / (float)from.height}, {spacing, 0.f, 0.f, 0.f}};
    [e setFragmentBytes:&u length:sizeof u atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [e endEncoding];
}

// the hook: the blurred copy under one panel, drawn with the encoder ImGui is using
inline void run(const ts::shell::BlurRegion& r) {
    State& s = state();
    if (!s.ready || !s.encoder) return;   // nothing prepared yet this frame (the background layer itself)
    float x0 = std::max(0.f, r.min.x), y0 = std::max(0.f, r.min.y);
    float x1 = std::min(s.fb_w, r.max.x), y1 = std::min(s.fb_h, r.max.y);
    if (x1 - x0 < 2.f || y1 - y0 < 2.f) return;
    id<MTLRenderCommandEncoder> e = s.encoder;
    [e setRenderPipelineState:s.composite];
    [e setFragmentTexture:s.work[1] atIndex:0];
    [e setFragmentSamplerState:s.sampler atIndex:0];
    CompositeUniforms u = {{x0, y0, x1, y1}, {s.fb_w, s.fb_h, r.rounding, r.alpha}};
    [e setFragmentBytes:&u length:sizeof u atIndex:0];
    MTLScissorRect sc = {(NSUInteger)x0, (NSUInteger)y0, (NSUInteger)(x1 - x0), (NSUInteger)(y1 - y0)};
    [e setScissorRect:sc];
    MTLViewport vp = {0.0, 0.0, (double)s.fb_w, (double)s.fb_h, 0.0, 1.0};
    [e setViewport:vp];
    [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
}

} // namespace blur_metal

// Builds the shaders and registers the hook. format: your render target's pixel format. false:
// something failed (no blur; the Background blur setting stays greyed out).
inline bool blur_metal_install(id<MTLDevice> device, MTLPixelFormat format = MTLPixelFormatBGRA8Unorm) {
    using namespace blur_metal;
    State& s = state();
    s.device = device;
    s.format = format;
    NSError* err = nil;
    id<MTLLibrary> lib = [device newLibraryWithSource:[NSString stringWithUTF8String:kShaders] options:nil error:&err];
    if (!lib) { NSLog(@"blur_metal: %@", err); return false; }
    MTLRenderPipelineDescriptor* pd = [MTLRenderPipelineDescriptor new];
    pd.vertexFunction = [lib newFunctionWithName:@"vs"];
    pd.fragmentFunction = [lib newFunctionWithName:@"blur"];
    pd.colorAttachments[0].pixelFormat = format;
    s.blur = [device newRenderPipelineStateWithDescriptor:pd error:&err];
    pd.fragmentFunction = [lib newFunctionWithName:@"composite"];
    pd.colorAttachments[0].blendingEnabled = YES;
    pd.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
    pd.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
    pd.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    pd.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    pd.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
    pd.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    s.composite = [device newRenderPipelineStateWithDescriptor:pd error:&err];
    if (!s.blur || !s.composite) { NSLog(@"blur_metal: %@", err); return false; }
    MTLSamplerDescriptor* sd = [MTLSamplerDescriptor new];
    sd.minFilter = MTLSamplerMinMagFilterLinear;
    sd.magFilter = MTLSamplerMinMagFilterLinear;
    sd.sAddressMode = MTLSamplerAddressModeClampToEdge;
    sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
    s.sampler = [device newSamplerStateWithDescriptor:sd];
    ts::shell::set_blur_hook([](const ts::shell::BlurRegion& r) { blur_metal::run(r); });
    return true;
}

inline void blur_metal_begin_frame() { blur_metal::state().ready = false; blur_metal::state().encoder = nil; }

// A blurred, half-size copy of `source` (what's behind the UI), for this frame's panels.
inline void blur_metal_prepare(id<MTLCommandBuffer> cmd, id<MTLTexture> source) {
    using namespace blur_metal;
    State& s = state();
    if (!s.blur || !source) return;
    NSUInteger w = std::max<NSUInteger>(1, source.width / 2), h = std::max<NSUInteger>(1, source.height / 2);
    if (!s.work[0] || s.work[0].width != w || s.work[0].height != h) { s.work[0] = make_target(w, h); s.work[1] = make_target(w, h); }
    float spacing = 1.5f;   // at half size: about 12 frame pixels each way, twice
    pass(cmd, source, s.work[0], 1.f, 0.f, spacing);    // (also halves the size)
    pass(cmd, s.work[0], s.work[1], 0.f, 1.f, spacing);
    pass(cmd, s.work[1], s.work[0], 1.f, 0.f, spacing);
    pass(cmd, s.work[0], s.work[1], 0.f, 1.f, spacing);
    s.fb_w = (float)source.width;
    s.fb_h = (float)source.height;
    s.ready = true;
}

inline void blur_metal_set_encoder(id<MTLRenderCommandEncoder> enc) { blur_metal::state().encoder = enc; }

// The demo's way of rendering a frame with blur: ImGui's background layer (the backdrop and the
// overlays under the menu) first, a blurred copy of that, then everything else on top. rpd: the
// frame's pass (its first attachment is `target`, cleared by this call).
inline void blur_metal_render(ImDrawData* dd, id<MTLCommandBuffer> cmd, MTLRenderPassDescriptor* rpd, id<MTLTexture> target) {
    blur_metal_begin_frame();
    ImDrawList* background = ImGui::GetBackgroundDrawList();
    ImDrawData under = *dd, over = *dd;   // the same frame, split in two by draw list
    under.CmdLists.clear(); over.CmdLists.clear();
    under.TotalVtxCount = under.TotalIdxCount = over.TotalVtxCount = over.TotalIdxCount = 0;
    for (ImDrawList* l : dd->CmdLists) {
        ImDrawData& to = l == background ? under : over;
        to.CmdLists.push_back(l);
        to.TotalVtxCount += l->VtxBuffer.Size;
        to.TotalIdxCount += l->IdxBuffer.Size;
    }
    // the first half uploads changed textures (the font atlas growing) unless it draws nothing,
    // in which case the backend returns before looking at them
    if (!under.CmdLists.empty()) over.Textures = nullptr;
    MTLLoadAction load = rpd.colorAttachments[0].loadAction;
    id<MTLRenderCommandEncoder> e = [cmd renderCommandEncoderWithDescriptor:rpd];
    ImGui_ImplMetal_RenderDrawData(&under, cmd, e);
    [e endEncoding];
    blur_metal_prepare(cmd, target);
    rpd.colorAttachments[0].loadAction = MTLLoadActionLoad;   // keep what the first half drew
    e = [cmd renderCommandEncoderWithDescriptor:rpd];
    blur_metal_set_encoder(e);
    ImGui_ImplMetal_RenderDrawData(&over, cmd, e);
    [e endEncoding];
    blur_metal_set_encoder(nil);
    rpd.colorAttachments[0].loadAction = load;
}
