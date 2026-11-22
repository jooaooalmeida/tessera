// Tessera demo host: Win32 + Direct3D 11 (Windows). Dear ImGui's example_win32_directx11 plus
// the three ts:: calls, with a swap chain set up for smooth, low-latency frames:
//  - flip model (FLIP_DISCARD) rather than the legacy blt model (DISCARD), which adds a copy
//    through the compositor and paces frames unevenly, worst with mixed-refresh-rate monitors
//  - a waitable swap chain with at most one frame queued, so input shows up on the next frame
//  - no rendering while the window is minimised or hidden
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <tessera/tessera.h>
#include "demo.h"

#include <d3d11.h>
#include <dxgi1_3.h>
#include <tchar.h>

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

int main(int, char**) {
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, wnd_proc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"Tessera", nullptr};
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Tessera - Win32 + Direct3D 11", WS_OVERLAPPEDWINDOW, 100, 100, 1280, 800, nullptr, nullptr, wc.hInstance, nullptr);
    if (!create_device(hwnd)) { cleanup_device(); UnregisterClassW(wc.lpszClassName, wc.hInstance); return 1; }
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;            // no imgui.ini: Tessera keeps its settings in configs/
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    ts::Options opt;
    opt.language_dir = demo_asset("lang");
    ts::init(opt);
    demo_build(demo_asset("layout.json").c_str());

    bool done = false, presented = true;
    while (!done) {
        // wait until the swap chain can take a frame *before* reading input, so what is drawn is
        // as fresh as possible (with plain vsync the CPU runs frames ahead and input lags behind).
        // Only after a Present: the wait is released once per presented frame.
        if (g_frame_wait && presented) WaitForSingleObjectEx(g_frame_wait, 1000, TRUE);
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
        if (IsIconic(hwnd) || (g_occluded && g_swap->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)) { Sleep(10); continue; }
        g_occluded = false;

        if (g_resize_w != 0 && g_resize_h != 0) {
            cleanup_rtv();
            g_swap->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, g_swap_flags);
            g_resize_w = g_resize_h = 0;
            create_rtv();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        demo_frame();
        ts::render();

        ImGui::Render();
        const float clear[4] = {0.09f, 0.11f, 0.15f, 1.f};
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_context->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_occluded = g_swap->Present(1, 0) == DXGI_STATUS_OCCLUDED;   // vsync
        presented = true;
    }

    ts::shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanup_device();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
