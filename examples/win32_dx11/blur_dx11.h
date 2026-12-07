// Background blur for Tessera on Direct3D 11 (shell::set_blur_hook): behind the menu and overlays
// when users make them see-through. Copy this file into your app and call blur_dx11_install()
// once after ImGui_ImplDX11_Init.
//
// What runs, inside ImGui's renderer, for each see-through panel:
//   1. the part of the bound render target under the panel is copied to a texture,
//   2. blurred with a separable Gaussian (horizontal, vertical, twice) between two textures,
//   3. drawn back over the same rect, inside the panel's rounded corners.
// Tessera then draws the panel on top, and ImGui restores its render state.
#pragma once

#include <d3d11.h>
#include <d3dcompiler.h>
#include <tessera/tessera.h>

#include <algorithm>
#include <cstring>

#pragma comment(lib, "d3dcompiler")

namespace blur_dx11 {

struct State {
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps_blur = nullptr;
    ID3D11PixelShader* ps_composite = nullptr;
    ID3D11Buffer* cb = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11BlendState* blend = nullptr;
    ID3D11BlendState* no_blend = nullptr;
    ID3D11RasterizerState* raster = nullptr;
    // two work textures (ping-pong), as big as the largest panel so far
    ID3D11Texture2D* tex[2] = {};
    ID3D11ShaderResourceView* srv[2] = {};
    ID3D11RenderTargetView* rtv[2] = {};
    UINT tw = 0, th = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
};
inline State& state() { static State s; return s; }

struct Constants {
    float dir[2], texel[2];   // blur direction, 1 / work texture size
    float rect[4];            // the panel in target pixels: min.xy, max.xy
    float params[4];          // rounding, alpha, tap spacing, -
    float uv_max[2], pad[2];  // the used part of the work texture
};

static const char* kShader = R"(
cbuffer C : register(b0) { float2 dir; float2 texel; float4 rect; float4 params; float2 uv_max; float2 pad; };
Texture2D t0 : register(t0);
SamplerState s0 : register(s0);
struct V { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
V vs(uint id : SV_VertexID) {
    V o;
    float2 p = float2((id << 1) & 2, id & 2);
    o.uv = p;
    o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
float4 blur(V i) : SV_Target {
    const float w[5] = {0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216};
    float2 uv = min(i.uv, uv_max - texel * 0.5);   // the viewport is the whole work texture
    float4 c = t0.Sample(s0, uv) * w[0];
    for (int k = 1; k < 5; k++) {
        float2 o = dir * texel * (k * params.z);
        c += t0.Sample(s0, min(uv + o, uv_max - texel * 0.5)) * w[k];
        c += t0.Sample(s0, max(uv - o, texel * 0.5)) * w[k];
    }
    return c;
}
float4 composite(V i) : SV_Target {
    float2 p = i.pos.xy, mn = rect.xy, mx = rect.zw;
    float r = params.x;
    float2 q = abs(p - (mn + mx) * 0.5) - ((mx - mn) * 0.5 - r);
    float d = length(max(q, 0)) + min(max(q.x, q.y), 0) - r;   // rounded-rect distance
    float2 uv = (p - mn) / (mx - mn) * uv_max;
    float4 c = t0.Sample(s0, uv);
    c.a = saturate(0.5 - d) * params.y;
    return c;
}
)";

inline bool compile(const char* entry, const char* target, ID3DBlob** out) {
    ID3DBlob* err = nullptr;
    HRESULT hr = D3DCompile(kShader, strlen(kShader), nullptr, nullptr, nullptr, entry, target, 0, 0, out, &err);
    if (err) err->Release();
    return SUCCEEDED(hr);
}

template <class T> inline void release(T*& p) { if (p) { p->Release(); p = nullptr; } }

inline bool ensure_targets(UINT w, UINT h, DXGI_FORMAT fmt) {
    State& s = state();
    if (s.tex[0] && w <= s.tw && h <= s.th && fmt == s.format) return true;
    for (int i = 0; i < 2; i++) { release(s.srv[i]); release(s.rtv[i]); release(s.tex[i]); }
    s.tw = (std::max)(w, s.tw);
    s.th = (std::max)(h, s.th);
    s.format = fmt;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = s.tw; d.Height = s.th; d.MipLevels = 1; d.ArraySize = 1; d.Format = fmt;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    for (int i = 0; i < 2; i++) {
        if (FAILED(s.device->CreateTexture2D(&d, nullptr, &s.tex[i]))) return false;
        s.device->CreateShaderResourceView(s.tex[i], nullptr, &s.srv[i]);
        s.device->CreateRenderTargetView(s.tex[i], nullptr, &s.rtv[i]);
    }
    return true;
}

inline void run(const ts::shell::BlurRegion& r) {
    State& s = state();
    ID3D11DeviceContext* c = s.ctx;
    ID3D11RenderTargetView* target = nullptr;
    c->OMGetRenderTargets(1, &target, nullptr);
    if (!target) return;
    ID3D11Resource* res = nullptr;
    target->GetResource(&res);
    ID3D11Texture2D* tt = nullptr;
    if (!res || FAILED(res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tt))) { release(res); target->Release(); return; }
    D3D11_TEXTURE2D_DESC td;
    tt->GetDesc(&td);
    // the panel, clamped to the target
    LONG x0 = (std::max)(0L, (LONG)r.min.x), y0 = (std::max)(0L, (LONG)r.min.y);
    LONG x1 = (std::min)((LONG)td.Width, (LONG)(r.max.x + 0.999f)), y1 = (std::min)((LONG)td.Height, (LONG)(r.max.y + 0.999f));
    if (td.SampleDesc.Count == 1 && x1 - x0 >= 2 && y1 - y0 >= 2 && ensure_targets((UINT)(x1 - x0), (UINT)(y1 - y0), td.Format)) {
        UINT w = (UINT)(x1 - x0), h = (UINT)(y1 - y0);
        D3D11_BOX box = {(UINT)x0, (UINT)y0, 0, (UINT)x1, (UINT)y1, 1};
        c->CopySubresourceRegion(s.tex[0], 0, 0, 0, 0, tt, 0, &box);

        Constants k = {};
        k.texel[0] = 1.f / (float)s.tw; k.texel[1] = 1.f / (float)s.th;
        k.uv_max[0] = (float)w / (float)s.tw; k.uv_max[1] = (float)h / (float)s.th;
        k.rect[0] = (float)x0; k.rect[1] = (float)y0; k.rect[2] = (float)x1; k.rect[3] = (float)y1;
        k.params[0] = r.rounding; k.params[1] = r.alpha; k.params[2] = (std::max)(1.f, r.radius / 8.f);

        c->IASetInputLayout(nullptr);
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(s.vs, nullptr, 0);
        c->PSSetSamplers(0, 1, &s.sampler);
        c->RSSetState(s.raster);
        c->PSSetConstantBuffers(0, 1, &s.cb);
        c->OMSetBlendState(s.no_blend, nullptr, 0xffffffff);
        // blur: 0 -> 1 horizontally, 1 -> 0 vertically, twice. The viewport covers the whole work
        // texture, so a uv of 0..1 maps to it; uv_max limits sampling to the copied part.
        D3D11_VIEWPORT vp = {0, 0, (float)s.tw, (float)s.th, 0, 1};
        D3D11_RECT all = {0, 0, (LONG)w, (LONG)h};
        c->RSSetViewports(1, &vp);
        c->RSSetScissorRects(1, &all);
        c->PSSetShader(s.ps_blur, nullptr, 0);
        for (int pass = 0; pass < 4; pass++) {
            int from = pass & 1, to = from ^ 1;
            k.dir[0] = (pass & 1) ? 0.f : 1.f;
            k.dir[1] = (pass & 1) ? 1.f : 0.f;
            c->UpdateSubresource(s.cb, 0, nullptr, &k, 0, 0);
            ID3D11ShaderResourceView* none = nullptr;
            c->PSSetShaderResources(0, 1, &none);
            c->OMSetRenderTargets(1, &s.rtv[to], nullptr);
            c->PSSetShaderResources(0, 1, &s.srv[from]);
            c->Draw(3, 0);
        }
        // back onto the target, inside the rounded rect
        ID3D11ShaderResourceView* none = nullptr;
        c->PSSetShaderResources(0, 1, &none);
        c->OMSetRenderTargets(1, &target, nullptr);
        D3D11_VIEWPORT full = {0, 0, (float)td.Width, (float)td.Height, 0, 1};
        D3D11_RECT clip = {x0, y0, x1, y1};
        c->RSSetViewports(1, &full);
        c->RSSetScissorRects(1, &clip);
        c->OMSetBlendState(s.blend, nullptr, 0xffffffff);
        c->PSSetShader(s.ps_composite, nullptr, 0);
        c->UpdateSubresource(s.cb, 0, nullptr, &k, 0, 0);
        c->PSSetShaderResources(0, 1, &s.srv[0]);
        c->Draw(3, 0);
        c->PSSetShaderResources(0, 1, &none);
    }
    tt->Release();
    res->Release();
    target->Release();
}

} // namespace blur_dx11

// Sets up the shaders and states, and registers the hook. false: something failed (no blur; the
// Background blur setting stays greyed out).
inline bool blur_dx11_install(ID3D11Device* device, ID3D11DeviceContext* ctx) {
    using namespace blur_dx11;
    State& s = state();
    s.device = device;
    s.ctx = ctx;
    ID3DBlob *vsb = nullptr, *pbb = nullptr, *pcb = nullptr;
    bool ok = compile("vs", "vs_4_0", &vsb) && compile("blur", "ps_4_0", &pbb) && compile("composite", "ps_4_0", &pcb);
    if (ok) {
        device->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &s.vs);
        device->CreatePixelShader(pbb->GetBufferPointer(), pbb->GetBufferSize(), nullptr, &s.ps_blur);
        device->CreatePixelShader(pcb->GetBufferPointer(), pcb->GetBufferSize(), nullptr, &s.ps_composite);
    }
    release(vsb); release(pbb); release(pcb);
    if (!ok || !s.vs || !s.ps_blur || !s.ps_composite) return false;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(Constants); bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    device->CreateBuffer(&bd, nullptr, &s.cb);
    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &s.sampler);
    D3D11_BLEND_DESC bl = {};
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA; bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bl, &s.blend);
    bl.RenderTarget[0].BlendEnable = FALSE;
    device->CreateBlendState(&bl, &s.no_blend);
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.ScissorEnable = TRUE; rd.DepthClipEnable = TRUE;
    device->CreateRasterizerState(&rd, &s.raster);
    ts::shell::set_blur_hook([](const ts::shell::BlurRegion& r) { blur_dx11::run(r); });
    return true;
}
