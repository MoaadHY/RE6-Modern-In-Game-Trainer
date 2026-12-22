#pragma once
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <vector>
// Saves the back buffer as a 32-bit BMP.
inline bool Capture(IDirect3DDevice9* dev, const char* path) {
    IDirect3DSurface9 *bb = nullptr, *sys = nullptr; D3DSURFACE_DESC d; D3DLOCKED_RECT r;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return false;
    bb->GetDesc(&d);
    bool ok = SUCCEEDED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) &&
              SUCCEEDED(dev->GetRenderTargetData(bb, sys)) && SUCCEEDED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY));
    if (ok) {
        BITMAPFILEHEADER fh{0x4D42, 54 + d.Width * d.Height * 4, 0, 0, 54}; BITMAPINFOHEADER ih{40, (LONG)d.Width, -(LONG)d.Height, 1, 32};
        FILE* f = fopen(path, "wb"); fwrite(&fh, 14, 1, f); fwrite(&ih, 40, 1, f);
        for (UINT y = 0; y < d.Height; y++) fwrite((char*)r.pBits + y * r.Pitch, 4, d.Width, f);
        fclose(f); sys->UnlockRect();
    }
    if (sys) sys->Release();
    bb->Release(); return ok;
}
inline IDirect3DDevice9* MakeDevice(HWND w, D3DPRESENT_PARAMETERS& pp, UINT cx, UINT cy) {
    IDirect3D9* d9 = Direct3DCreate9(D3D_SDK_VERSION); IDirect3DDevice9* dev = nullptr;
    pp = {}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.BackBufferWidth = cx; pp.BackBufferHeight = cy; pp.hDeviceWindow = w;
    for (int i = 0; i < 20 && !dev; i++) {      // Windows can refuse for a moment when several tests start together
        HRESULT hr = d9->CreateDevice(0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &pp, &dev);
        if (FAILED(hr)) { printf("device refused %08lX, trying again\n", hr); Sleep(250); }
    }
    d9->Release(); return dev;
}
inline HWND HiddenWindow() { return CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"test", WS_POPUP, 0, 0, 1280, 900, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr); }
inline void Pump() { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } }
