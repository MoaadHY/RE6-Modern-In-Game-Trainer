// Loads the finished .asi in a hidden Direct3D 9 window: attach, draw, reset, release leaks, capture.
#include "capture.h"
#include <psapi.h>
#include <cstring>
int main(int c, char** v) {
    if (c < 3) return 2;
    LoadLibraryA("dinput8.dll");
    HWND w = HiddenWindow(); D3DPRESENT_PARAMETERS pp; IDirect3DDevice9* dev = MakeDevice(w, pp, 1280, 720);
    if (!dev) { puts("no device"); return 1; }
    if (c > 3 && !LoadLibraryA(v[3])) { puts("second mod not loaded"); return 1; }     // both mods at once
    if (!LoadLibraryA(v[1])) { printf("load failed %lu\n", GetLastError()); return 1; }
    void** vt = *(void***)dev; auto bytes = [&](const char* when) { printf("%s vt %p", when, (void*)*(void***)dev);
        for (int k : {16, 17, 42}) { auto b = (unsigned char*)(*(void***)dev)[k]; printf(" | %d %p %02X %02X %02X %02X %02X", k, b, b[0], b[1], b[2], b[3], b[4]); } puts(""); }; (void)vt;
    int fails = 0;
    for (int i = 0; i < 360; i++) {
        Pump();
        if (i == 0 || i == 200 || i == 239 || i == 242 || i == 259 || i == 262 || i == 300) { char n[16]; snprintf(n, 16, "#%d", i); bytes(n); }
        dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF405060, 1, 0);
        dev->BeginScene(); dev->EndScene();
        if (i == 230) { char p[300]; snprintf(p, 300, "%s_a.bmp", v[2]); fails += !Capture(dev, p); }
        if (i == 350) { char p[300]; snprintf(p, 300, "%s_b.bmp", v[2]); fails += !Capture(dev, p); }
        dev->Present(nullptr, nullptr, nullptr, nullptr);
        if (i == 240 || i == 260 || i == 280) {   // leaked default-pool resources would make Reset fail
            pp.BackBufferWidth = i == 260 ? 1280 : 1600; pp.BackBufferHeight = i == 260 ? 720 : 900;
            HRESULT hr = dev->Reset(&pp); printf("reset %08lX\n", hr); fails += FAILED(hr);
        }
        Sleep(10);
    }
    HMODULE m[512]; DWORD n; if (K32EnumProcessModules(GetCurrentProcess(), m, sizeof m, &n)) for (DWORD k = 0; k < n / 4; k++) { char f[300]; GetModuleFileNameA(m[k], f, 300); if (!strstr(f, "\\WINDOWS\\") && !strstr(f, "\\Windows\\") || strstr(f, "DriverStore")) puts(f); }
    printf("%s\n", fails ? "FAIL" : "PASS"); fflush(stdout);
    TerminateProcess(GetCurrentProcess(), fails);
}
