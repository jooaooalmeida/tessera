// Tessera demo host: Win32 + Direct3D 11 (Windows). Dear ImGui's example_win32_directx11 plus
// the three ts:: calls, with a swap chain set up for smooth, low-latency frames:
//  - flip model (FLIP_DISCARD) rather than the legacy blt model (DISCARD), which adds a copy
//    through the compositor and paces frames unevenly, worst with mixed-refresh-rate monitors
//  - a waitable swap chain with at most one frame queued, so input shows up on the next frame
//  - no rendering while the window is minimised or hidden
// It also has the headless screenshot mode (examples/shot.h): --shot out.png renders offscreen.
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <tessera/tessera.h>
#include "demo.h"
#include "blur_dx11.h"
#include "shot.h"

#include <d3d11.h>
#include <dxgi1_3.h>
#include <tchar.h>
#include <wincodec.h>

#include <cstdint>
#include <cstring>
#include <vector>

static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static HANDLE g_frame_wait = nullptr;   // signalled when the swap chain can take another frame
static UINT g_swap_flags = 0;           // ResizeBuffers must be given the flags the chain was made with
static UINT g_resize_w = 0, g_resize_h = 0;
static bool g_occluded = false;

static void create_rtv() {
    ID3D11Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    g_device->CreateRenderTargetView(back, nullptr, &g_rtv);
    back->Release();
}
static void cleanup_rtv() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }

static HRESULT create_chain(HWND hwnd, D3D_DRIVER_TYPE driver, bool flip) {
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = flip ? DXGI_SWAP_EFFECT_FLIP_DISCARD : DXGI_SWAP_EFFECT_DISCARD;
    sd.Flags = g_swap_flags = flip ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got;
    return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g_swap, &g_device, &got, &g_context);
}

static bool create_device(HWND hwnd) {
    HRESULT hr = create_chain(hwnd, D3D_DRIVER_TYPE_HARDWARE, true);
    if (hr == DXGI_ERROR_UNSUPPORTED)   // no GPU: fall back to WARP
        hr = create_chain(hwnd, D3D_DRIVER_TYPE_WARP, true);
    if (FAILED(hr))                     // flip model needs Windows 10: fall back to blt
        hr = create_chain(hwnd, D3D_DRIVER_TYPE_HARDWARE, false);
    if (hr != S_OK) return false;
    IDXGISwapChain2* swap2 = nullptr;
    if (g_swap_flags && SUCCEEDED(g_swap->QueryInterface(IID_PPV_ARGS(&swap2)))) {
        swap2->SetMaximumFrameLatency(1);
        g_frame_wait = swap2->GetFrameLatencyWaitableObject();
        swap2->Release();
    }
    create_rtv();
    return true;
}

static void cleanup_device() {
    cleanup_rtv();
    if (g_frame_wait) CloseHandle(g_frame_wait);
    if (g_swap) g_swap->Release();
    if (g_context) g_context->Release();
    if (g_device) g_device->Release();
}

// Save BGRA pixels as a PNG through WIC (zoom > 1: nearest-neighbour upscale, to inspect pixels).
static bool save_png(const char* path, const uint8_t* bgra, int w, int h, int zoom) {
    if (zoom < 1) zoom = 1;
    std::vector<uint8_t> px((size_t)w * zoom * h * zoom * 4);
    for (int y = 0; y < h * zoom; y++)
        for (int x = 0; x < w * zoom; x++) memcpy(&px[((size_t)y * w * zoom + x) * 4], &bgra[((size_t)(y / zoom) * w + x / zoom) * 4], 4);
    w *= zoom; h *= zoom;
    wchar_t wpath[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, MAX_PATH);
    bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    IWICImagingFactory* f = nullptr; IWICStream* st = nullptr; IWICBitmapEncoder* enc = nullptr; IWICBitmapFrameEncode* fr = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))
        && SUCCEEDED(f->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(wpath, GENERIC_WRITE))
        && SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache))
        && SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(w, h));
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    ok = ok && SUCCEEDED(fr->SetPixelFormat(&fmt)) && SUCCEEDED(fr->WritePixels(h, w * 4, (UINT)px.size(), px.data())) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
    if (fr) fr->Release();
    if (enc) enc->Release();
    if (st) st->Release();
    if (f) f->Release();
    if (com) CoUninitialize();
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

// Copy the offscreen target back and save it (--shot).
static bool save_shot(const shot::Args& args, ID3D11Texture2D* target, int fw, int fh) {
    D3D11_TEXTURE2D_DESC td;
    target->GetDesc(&td);
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* staging = nullptr;
    if (FAILED(g_device->CreateTexture2D(&td, nullptr, &staging))) return false;
    g_context->CopyResource(staging, target);
    D3D11_MAPPED_SUBRESOURCE m;
    bool ok = false;
    if (SUCCEEDED(g_context->Map(staging, 0, D3D11_MAP_READ, 0, &m))) {
        int cx, cy, cw, ch;
        shot::crop_px(args, fw, fh, &cx, &cy, &cw, &ch);
        std::vector<uint8_t> out((size_t)cw * ch * 4);
        for (int y = 0; y < ch; y++) {   // RGBA -> BGRA
            const uint8_t* src = (const uint8_t*)m.pData + (size_t)(cy + y) * m.RowPitch + (size_t)cx * 4;
            uint8_t* dst = &out[(size_t)y * cw * 4];
            for (int x = 0; x < cw; x++) { dst[x * 4] = src[x * 4 + 2]; dst[x * 4 + 1] = src[x * 4 + 1]; dst[x * 4 + 2] = src[x * 4]; dst[x * 4 + 3] = 255; }
        }
        g_context->Unmap(staging, 0);
        ok = save_png(args.shot, out.data(), cw, ch, args.zoom);
        printf("%s %s (%dx%d)\n", ok ? "saved" : "FAILED", args.shot, cw, ch);
    }
    staging->Release();
    return ok;
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return true;
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) { g_resize_w = LOWORD(lp); g_resize_h = HIWORD(lp); }
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_KEYMENU) return 0;   // no ALT application menu
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int main(int argc, char** argv) {
    shot::Args args = shot::parse(argc, argv);
    const bool shooting = args.shot != nullptr;
    if (!shooting) ImGui_ImplWin32_EnableDpiAwareness();   // screenshots: exactly --size pixels
    WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, wnd_proc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"Tessera", nullptr};
    RegisterClassExW(&wc);
    RECT wr = {0, 0, shooting ? args.w : 1280, shooting ? args.h : 800};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Tessera - Win32 + Direct3D 11", WS_OVERLAPPEDWINDOW, 100, 100, wr.right - wr.left, wr.bottom - wr.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (!create_device(hwnd)) { cleanup_device(); UnregisterClassW(wc.lpszClassName, wc.hInstance); return 1; }
    if (!shooting) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;            // no imgui.ini: Tessera keeps its settings in configs/
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // feed the gamepad (the menu's navigation uses it)
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);
    blur_dx11_install(g_device, g_context);   // optional: background blur behind see-through panels

    ts::shell::Options opt;
    opt.language_dir = demo_asset("lang");
    shot::prepare_options(args, opt);
    demo_options(opt);
    ts::shell::init(opt);
    demo_build();
    int exit_code = 0;
    bool done = !shot::after_init(args, &exit_code);

    // --shot: an offscreen target of exactly --size pixels
    ID3D11Texture2D* shot_tex = nullptr;
    ID3D11RenderTargetView* shot_rtv = nullptr;
    if (shooting && !done) {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = args.w; td.Height = args.h; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
        g_device->CreateTexture2D(&td, nullptr, &shot_tex);
        g_device->CreateRenderTargetView(shot_tex, nullptr, &shot_rtv);
    }
    int frame = 0;

    bool presented = true;
    while (!done) {
        // wait until the swap chain can take a frame *before* reading input, so what is drawn is
        // as fresh as possible (with plain vsync the CPU runs frames ahead and input lags behind).
        // Only after a Present: the wait is released once per presented frame.
        if (g_frame_wait && presented && !shooting) WaitForSingleObjectEx(g_frame_wait, 1000, TRUE);
        presented = false;

        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        // minimised or fully covered: nothing to show, so don't spin (a minimised flip-model
        // window isn't always reported as occluded, so check for that directly)
        if (!shooting && (IsIconic(hwnd) || (g_occluded && g_swap->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED))) { Sleep(10); continue; }
        g_occluded = false;

        if (g_resize_w != 0 && g_resize_h != 0) {
            cleanup_rtv();
            g_swap->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, g_swap_flags);
            g_resize_w = g_resize_h = 0;
            create_rtv();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        if (shooting) { ImGui::GetIO().DisplaySize = ImVec2((float)args.w, (float)args.h); shot::input(args, frame); }
        ImGui::NewFrame();
        if (shooting) shot::after_new_frame(args, frame);

        draw_backdrop();
        demo_frame();
        ts::shell::render();

        ImGui::Render();
        const float clear[4] = {0.09f, 0.11f, 0.15f, 1.f};
        ID3D11RenderTargetView* rtv = shooting ? shot_rtv : g_rtv;
        g_context->OMSetRenderTargets(1, &rtv, nullptr);
        g_context->ClearRenderTargetView(rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (shooting) {
            if (++frame >= args.frames) { exit_code = save_shot(args, shot_tex, args.w, args.h) ? 0 : 1; break; }
            continue;
        }
        g_occluded = g_swap->Present(1, 0) == DXGI_STATUS_OCCLUDED;   // vsync
        presented = true;
    }

    if (shot_rtv) shot_rtv->Release();
    if (shot_tex) shot_tex->Release();
    ts::shell::shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanup_device();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return exit_code;
}
