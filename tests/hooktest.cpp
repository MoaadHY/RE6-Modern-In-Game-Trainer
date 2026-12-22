// Maps the real game executable at its own address and calls the game's functions through the real hooks.
#include "../src/game.cpp"
#include "../src/overlay.h"
#include "../src/menu.h"
#include "capture.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <xinput.h>
#include "imgui.h"
#include "imgui_internal.h"

static int fails;
#define CHECK(x) do { bool ok_ = (x); printf("%s  %s\n", ok_ ? "ok  " : "FAIL", #x); fails += !ok_; } while (0)
template <class T> T& At(void* p, int off) { return *(T*)((char*)p + off); }
static bool MapExe(const wchar_t* path) {
    MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery((void*)0x400000, &mi, sizeof mi) || mi.State != MEM_COMMIT || mi.RegionSize < 0x14AB000) return false;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::vector<char> f(GetFileSize(h, nullptr)); DWORD n; ReadFile(h, f.data(), (DWORD)f.size(), &n, nullptr); CloseHandle(h);
    auto nt = (IMAGE_NT_HEADERS32*)(f.data() + ((IMAGE_DOS_HEADER*)f.data())->e_lfanew); auto s = IMAGE_FIRST_SECTION(nt);
    memcpy((void*)0x400000, f.data(), nt->OptionalHeader.SizeOfHeaders);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (s->SizeOfRawData) memcpy((char*)0x400000 + s->VirtualAddress, f.data() + s->PointerToRawData, std::min(s->SizeOfRawData, s->Misc.VirtualSize));
    return true;
}
template <class R, class... A> R Call(uintptr_t fn, void* self, A... a) { return ((R(__thiscall*)(void*, A...))fn)(self, a...); }
static bool X87Clean() { unsigned short env[14]; __asm { fnstenv env } __asm { fldenv env } return env[4] == 0xFFFF; }   // tag word: every register empty
// Stand-ins placed in this program's import table before the overlay installs its filters on top.
static WORD padButtons; static SHORT padStick;
static DWORD WINAPI FakePad(DWORD, XINPUT_STATE* s) { *s = {}; s->dwPacketNumber = 5; s->Gamepad.wButtons = padButtons; s->Gamepad.sThumbLX = padStick; return 0; }
static bool SetImport(void* current, void* to) {
    auto b = (char*)GetModuleHandleW(nullptr); auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); bool hit = false;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress); d->Name; d++)
        for (auto s = (void**)(b + d->FirstThunk); *s; s++) if (*s == current) { DWORD o; VirtualProtect(s, 4, PAGE_READWRITE, &o); *s = to; hit = true; }
    return hit;
}

static const int SZ = 0x5200;
alignas(16) static char gm[0x5000], spl[0x5000], p0[SZ], p1[SZ], em[SZ], bio[0x2000], mainObj[0x10600], area[0x4000], save[0x50000 + 0x10000], net[0x4000], enemies[0x40], rend[0x200];
alignas(16) static char cam0[0x4C00], cam1[0x4C00], hud[20][0x300], wep[0x5000];
static void* vtPlayer[0x100]; static void* vtEnemy[0x100]; static void* vtNone[0x100];
static int moves; static float seenDt;
static int __fastcall Zero(void*) { return 0; }
static int __fastcall MoveProbe(uintptr_t self, void*) { moves++; seenDt = At<float>((void*)self, 0x20); return 1; }   // "1" makes the real function stop early
static void TryScreen(uintptr_t fn, void* self) { __try { Call<void>(fn, self); } __except (1) { __asm { fninit } } }
static void TryHit(void* self, void* info) { __try { Call<int>(sig::At(sig::PlayerHit), self, info); } __except (1) { __asm { fninit } } }   // missing engine objects may fault inside the original
static uint32_t* StubClass(const char* name, uint32_t* parent) {      // "mov eax, class / ret", like the game's
    static uint8_t* code = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); static int n;
    static uint32_t cls[8][8]; uint32_t* c = cls[n]; c[1] = (uint32_t)name; c[4] = (uint32_t)parent; 
    uint8_t* f = code + n++ * 16; f[0] = 0xB8; *(uint32_t**)(f + 1) = c; f[5] = 0xC3; c[7] = (uint32_t)f; return c;
}

static int Run(int c, char** v) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(0, [](EXCEPTION_POINTERS* e) -> LONG { static int n; if (n++ < 40) printf("  [exception %08lX at %p, access %p]\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress, (void*)e->ExceptionRecord->ExceptionInformation[1]); return EXCEPTION_CONTINUE_SEARCH; });
    if (c < 3) return 2;
    wchar_t exe[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, v[1], -1, exe, MAX_PATH);
    if (!MapExe(exe)) { puts("RETRY address range busy"); return 77; }
    logx::Open(TRAINER_NAME[4] == 'U' ? L"hooktest.log" : L"switchtest.log");
    MH_Initialize();
    using namespace game; using sig::ResolveAll; using sig::exactBuild; using sig::table; using enum sig::Id; using sig::Id;
    CHECK(ResolveAll(0x400000, exe) && exactBuild);
    for (auto& e : table) if (e.addr != e.expected) { printf("FAIL %s\n", e.name); fails++; }
    CHECK(!WritesAllowed()); CHECK(LocalPlayer() == 0);     // nothing exists yet
    CHECK(InstallHooks());
#ifdef SWITCH_ONLY
    CHECK(SwitchOk()); for (int i = 0; i < Count; i++) CHECK(g_hooked[i] == (i == PlayersUpdate));      // nothing else in the game is touched
#else
    for (int i = 0; i < T_COUNT; i++) CHECK(HookOk(i));
#endif

    // ---- a fake campaign chapter: Leon played, Helena computer-controlled, one enemy
    auto G = [](Id id, void* p) { *(void**)sig::At(id) = p; };
    G(sMain, mainObj); G(sGameMan, gm); G(sPlayer, spl); G(sBioNetwork, net); G(sInfoMan, save); G(sBioCamera, bio); G(sEnemy, enemies); G(sArea, area); G(sRender, rend);
    *(char**)0x17E4F80 = (char*)"uEnemy";
    auto cPlayer = StubClass("uPlayer", nullptr), cLeon = StubClass("uPl00LeonUsa", cPlayer), cHel = StubClass("uPl01Helena", cPlayer), cEnemy = StubClass("uEnemy", nullptr), cEm = StubClass("uEm1000", cEnemy);
    static void* vtHel[0x100];
    for (int i = 0; i < 0x100; i++) vtPlayer[i] = vtHel[i] = vtEnemy[i] = (void*)&Zero;
    vtPlayer[4] = (void*)cLeon[7]; vtHel[4] = (void*)cHel[7]; vtEnemy[4] = (void*)cEm[7];
    vtPlayer[0x88 / 4] = vtHel[0x88 / 4] = vtEnemy[0x88 / 4] = (void*)&MoveProbe;
    *(void***)p0 = vtPlayer; *(void***)p1 = vtHel; *(void***)em = vtEnemy;
    At<void*>(spl, 0x24) = p0; At<void*>(spl, 0x28) = p1;
    for (char* o : {p0, p1, em}) { At<int>(o, 0x10) = 2; At<short>(o, 0xF10) = 500; At<short>(o, 0xF12) = 1000; At<float>(o, 0x20) = 1; }
    At<uint8_t>(p1, 0x4E88) = 1; At<int>(p1, 0x4E90) = 1; At<uint8_t>(p1, 0x4E94) = 0xFF;
    At<int>(gm, 0x5A8) = 3; At<int>(gm, 0x5AC) = 1; At<int>(gm, 0x5B4) = 1; At<int>(gm, 0x5D4) = -1; for (int i = 2; i < 8; i++) At<int>(gm, 0x5B0 + i * 4) = -1;
    At<void*>(p0, 0x3324) = cam0; At<void*>(p1, 0x3324) = cam1; At<void*>(cam0, 0x80) = p0; At<void*>(cam1, 0x80) = p1; At<void*>(bio, 0x34) = cam0; At<void*>(area, 0x382C) = area;
    auto item = [](char* p, int i, int id, int n, int mx) { char* it = p + 0x46E0 + i * 0x1C; it[4] = 1; it[5] = (char)i; At<uint16_t>(it, 6) = (uint16_t)id; At<short>(it, 0xA) = (short)n; At<short>(it, 0x10) = (short)mx; };
    for (char* p : {p0, p1}) for (int i = 0; i < 24; i++) p[0x46E0 + i * 0x1C + 5] = (char)i;
    for (char* p : {p0, p1}) { item(p, 0, 0x104, 10, 12); item(p, 1, 0x11D, 5, 9); item(p, 2, 0x130, 7, 9); At<int>(p, 0x46D8) = 0; At<float>(p, 0x3B00) = 100; At<float>(p, 0x3B04) = 600; }
    auto cnt = [](char* p, int i) { return (int)At<short>(p, 0x46E0 + i * 0x1C + 0xA); };

    CHECK(WritesAllowed()); CHECK(LocalPlayer() == (uintptr_t)p0); CHECK(PartnerPlayer() == (uintptr_t)p1); CHECK(Mode() == 0);
    CHECK(IsEnemy((uintptr_t)em)); CHECK(!IsEnemy((uintptr_t)p0)); CHECK(IsEnemy((uintptr_t)em)); CHECK(CharacterName((uintptr_t)p1) == "Helena");
#ifndef SWITCH_ONLY
    auto use = [&](char* p, int slot) { Call<void>(sig::At(UseItem), p, slot, 1); return cnt(p, slot); };
    auto lose = [&](char* o, int d) { Call<void>(sig::At(EnemyLoseHp), o, d); return (int)At<short>(o, 0xF10); };
    auto move = [&](char* o) { seenDt = -1; Call<void>(sig::At(UnitMove), o); return seenDt; };
    puts("-- everything off: original behaviour");
    CHECK(use(p0, 0) == 9); CHECK(use(p0, 1) == 4); CHECK(use(p0, 2) == 6); CHECK(use(p1, 0) == 9); CHECK(lose(em, 100) == 400);
    CHECK(move(p0) == 1); CHECK(move(p1) == 1); CHECK(move(em) == 1);
    puts("-- everything on");
    for (auto& t : toggles) t.on = true;
    cfg.runSpeed = 2; cfg.aimSpeed = 0.5f;
    CHECK(use(p0, 0) == 9); CHECK(use(p0, 1) == 4); CHECK(use(p0, 2) == 5); CHECK(use(p1, 0) == 9); CHECK(use(p1, 1) == 4);
    CHECK(move(p0) == 2); CHECK(At<float>(p0, 0x20) == 1); At<int>(p0, 0x4E68) = 0x10; CHECK(move(p0) == 0.5f); At<int>(p0, 0x4E68) = 0;
    CHECK(move(p1) == 1); CHECK(move(em) == 0.001f); CHECK(At<float>(em, 0x20) == 1);
    At<short>(em, 0xF10) = 0; CHECK(move(em) == 1); At<short>(em, 0xF10) = 400; bio[0x1230] = 1; CHECK(move(em) == 1); CHECK(move(p0) == 1); bio[0x1230] = 0;
    CHECK(lose(em, 1) == 0); At<short>(em, 0xF10) = 400; CHECK(lose(em, 0) == 400);
    toggles[T_Ammo].on = false; CHECK(use(p0, 0) == 8); CHECK(use(p1, 0) == 9); toggles[T_PartnerAmmo].on = false; CHECK(use(p1, 0) == 8); toggles[T_Ammo].on = toggles[T_PartnerAmmo].on = true;
    { auto inf = [&](char* p, int id) { return Call<int>(sig::At(InfiniteAmmoState), gm, p, id, 0) & 0xFF; };      // drives the infinity sign
      CHECK(inf(p0, 0x104) == 1 && inf(p1, 0x104) == 1 && inf(p0, 0x113) == 0 && inf(p0, 0x11D) == 0);
      toggles[T_Ammo].on = false; CHECK(inf(p0, 0x104) == 0 && inf(p1, 0x104) == 1); toggles[T_Ammo].on = true;
      At<int>(gm, 0x878) = 1; CHECK(inf(p0, 0x104) == 0); At<int>(gm, 0x878) = 0; CHECK(X87Clean()); }
    KeepUp((uintptr_t)p0, T_God, T_Stamina, T_Ammo); CHECK(At<short>(p0, 0xF10) == 1000); CHECK(At<float>(p0, 0x3B00) == 600); CHECK(cnt(p0, 0) == 8);
    At<short>(p0, 0x46E0 + 0xA) = 0; KeepUp((uintptr_t)p0, -1, -1, T_Ammo); CHECK(cnt(p0, 0) == 12);
    At<int>(p0, 0x2A08) = 0x8000; At<short>(p0, 0xF10) = 1; KeepUp((uintptr_t)p0, T_God, -1, -1); CHECK(At<short>(p0, 0xF10) == 1); At<int>(p0, 0x2A08) = 0; At<short>(p0, 0xF10) = 700;
    CHECK(X87Clean());

    puts("-- hooks with several arguments keep the stack right");
    { float x = 3, y = 4; toggles[T_NoSway].on = false; Call<void>(sig::At(WeaponSway), wep, (char*)nullptr, &x, &y); CHECK(X87Clean()); toggles[T_NoSway].on = true; }
    { struct Info { short a, b; uint16_t dmg; short c; int rest[60]; } info{}; info.dmg = 300; TryHit(p0, &info); CHECK(info.dmg == 0);
      info.dmg = 300; toggles[T_God].on = false; TryHit(p0, &info); CHECK(info.dmg == 300); toggles[T_God].on = true; }
    At<short>(p0, 0xF10) = 700;

    puts("-- Mercenaries clocks");
    { float kept = 0, t = 100; Hold((uintptr_t)&t, kept, true); t = 99; Hold((uintptr_t)&t, kept, true); CHECK(t == 100); t = 130; Hold((uintptr_t)&t, kept, true); t = 129; Hold((uintptr_t)&t, kept, true); CHECK(t == 130);
      t = 0; Hold((uintptr_t)&t, kept, true); CHECK(t == 0); t = 50; Hold((uintptr_t)&t, kept, true); CHECK(t == 50); t = 49; Hold((uintptr_t)&t, kept, false); CHECK(t == 49); }

    puts("-- camera never stacks");
    { At<float>(cam0, 0x4C) = 45; At<float>(cam0, 0x78) = -100; cfg.fovAdd = 10; cfg.camDist = 50;
      for (int i = 0; i < 5; i++) { CameraRestore((uintptr_t)cam0); CHECK(At<float>(cam0, 0x4C) == 45 && At<float>(cam0, 0x58) == 0); CameraApply((uintptr_t)cam0); }
      CHECK(At<float>(cam0, 0x4C) == 55); CHECK(At<float>(cam0, 0x58) == 50); CameraRestore((uintptr_t)cam0); }

    puts("-- skill points, through the game's own function");
    { char* s = save + 0x38; At<int>(s, 0x6F4) = 1000; cfg.pointsMult = 3; Call<void>(sig::At(AddSkillPoints), s, 100); CHECK(At<int>(save, 0x72C) == 1300); cfg.pointsMult = 1; Call<void>(sig::At(AddSkillPoints), s, 100); CHECK(At<int>(save, 0x72C) == 1400);
      CHECK(SetSkillPoints(5000) && At<int>(save, 0x72C) == 5000); CHECK(SetSkillPoints(99999999) && At<int>(save, 0x72C) == 9999999); At<int>(save, 0x72C) = 48200; }

    { static char scr[2][0x800]; const int off[] = {0x588, 0x1A8};      // edit while a skill screen is open
      At<int>(save, 0x72C) = 17200; for (int i = 0; i < 2; i++) At<int>(scr[i], off[i]) = At<int>(scr[i], off[i] + 4) = 17200;
      CHECK(SetSkillPoints(49200)); for (int i = 0; i < 2; i++) { TryScreen(sig::At(i ? SkillScreen2 : SkillScreen), scr[i]); CHECK(At<int>(scr[i], off[i]) == 49200 && At<int>(scr[i], off[i] + 4) == 49200); }
      At<int>(gm, 0x878) = 1; At<int>(scr[0], 0x588) = 5; SyncSkillScreen((uintptr_t)scr[0], 0x588); CHECK(At<int>(scr[0], 0x588) == 5); At<int>(gm, 0x878) = 0; At<int>(save, 0x72C) = 48200; }

#endif
    puts("-- character switch (the game's own ownership function runs)");
    for (int i = 0; i < 17; i++) { At<void*>(p0, 0x4994 + i * 4) = hud[i]; At<void*>(hud[i], i == 6 ? 0x40 : 0x20C) = p0; }
    At<int>(p1, 0x4E74) = 0x819;                // the partner is aiming when taken over
    g_padView.rx = 30000; At<float>(cam0, 0x78) = -100; for (int i = 0; i < 25; i++) StickCheck((uintptr_t)p0); g_padView.rx = 0;
    char msg[96]; At<int>(bio, 0xD04) = 5;     // tells the game's viewport function there is nothing to rebuild here
    At<short>(p0, 0xF10) = 700; At<short>(p1, 0xF10) = 300;
    DoSwitch((uintptr_t)spl); CHECK(TakeMessage(msg, 96)); puts(msg); CHECK(!strcmp(msg, "Playing as Helena"));
    CHECK(At<int>(p1, 0x4E74) == 0x801);
    CHECK(LocalPlayer() == (uintptr_t)p1); CHECK(PartnerPlayer() == (uintptr_t)p0); CHECK(At<short>(p0, 0xF10) == 700 && At<short>(p1, 0xF10) == 300);
    CHECK(At<uint8_t>(p1, 0x4E94) == 0 && At<uint8_t>(p0, 0x4E94) == 0xFF); CHECK(At<int>(gm, 0x5AC) == 2 && At<int>(gm, 0x870) == 1 && At<int>(gm, 0x5A4) == 1);
    { bool ok = true; for (int i = 0; i < 17; i++) ok &= At<void*>(p1, 0x4994 + i * 4) == hud[i] && !At<void*>(p0, 0x4994 + i * 4) && At<void*>(hud[i], i == 6 ? 0x40 : 0x20C) == p1; CHECK(ok); }
    DoSwitch((uintptr_t)spl); TakeMessage(msg, 96); puts(msg); CHECK(LocalPlayer() == (uintptr_t)p1);   // camera still on the old hero: refused
    At<void*>(bio, 0x34) = cam1; DoSwitch((uintptr_t)spl); TakeMessage(msg, 96); puts(msg); CHECK(LocalPlayer() == (uintptr_t)p0 && At<int>(gm, 0x5AC) == 1); At<void*>(bio, 0x34) = cam0;
    auto refused = [&](const char* why) { DoSwitch((uintptr_t)spl); TakeMessage(msg, 96); printf("   %s: %s\n", why, msg); return LocalPlayer() == (uintptr_t)p0; };
    At<short>(p1, 0xF10) = 1; CHECK(refused("partner dying")); At<short>(p1, 0xF10) = 300;
    bio[0x1230] = 1; CHECK(refused("scene")); bio[0x1230] = 0; At<int>(mainObj, 0x10460) = 1 << 19; CHECK(refused("demo")); At<int>(mainObj, 0x10460) = 0;
    At<int>(p1, 0x10) = 3; CHECK(refused("partner gone")); At<int>(p1, 0x10) = 2; At<int>(gm, 0xAC) = 0x1E; CHECK(refused("Mercenaries")); At<int>(gm, 0xAC) = 0;

    puts("-- online: everything must pass through");
    auto blocked = [&](const char* how) {
        printf("   via %s\n", how);
        CHECK(!WritesAllowed());
#ifndef SWITCH_ONLY
        CHECK(!SetSkillPoints(1)); At<short>(p0, 0x46E0 + 0xA) = 10; At<short>(em, 0xF10) = 500; At<short>(p0, 0xF10) = 700; At<float>(p0, 0x3B00) = 100;
        CHECK(use(p0, 0) == 9); CHECK(lose(em, 100) == 400); CHECK(move(em) == 1 && move(p0) == 1);
        KeepUp((uintptr_t)p0, T_God, T_Stamina, T_Ammo); CHECK(At<short>(p0, 0xF10) == 700 && At<float>(p0, 0x3B00) == 100);
#endif
        DoSwitch((uintptr_t)spl); TakeMessage(msg, 96); CHECK(At<int>(gm, 0x5A4) == 0);
    };
    At<int>(gm, 0x878) = 1; blocked("co-op session"); At<int>(gm, 0x878) = 0; At<int>(gm, 0x5B4) = 2; blocked("remote partner"); At<int>(gm, 0x5B4) = 1;
    for (int m : {0x28, 0x32, 0x3C, 0x46, 7}) { At<int>(gm, 0xAC) = m; blocked("versus mode"); } At<int>(gm, 0xAC) = 0;
    At<int>(gm, 0x868) = 1; blocked("split-screen"); At<int>(gm, 0x868) = 0; At<int>(gm, 0x86C) = 1; blocked("split view"); At<int>(gm, 0x86C) = 0;
    G(sGameMan, nullptr); CHECK(!WritesAllowed()); G(sGameMan, (void*)0x7FFF0000); CHECK(!WritesAllowed()); G(sGameMan, gm); CHECK(WritesAllowed());
    puts("-- stale pointers");
    At<void*>(spl, 0x24) = (void*)0xDEAD0000; CHECK(LocalPlayer() == 0); Snapshot s; TakeSnapshot(s); CHECK(s.player == 0); At<void*>(spl, 0x24) = p0;

#ifdef SWITCH_ONLY
    puts("-- settings file, message on screen, controller passes through");
    { wchar_t ini[MAX_PATH]; GetFullPathNameW(L"switchtest.ini", MAX_PATH, ini, nullptr); auto put = [&](const wchar_t* k, const wchar_t* x) { WritePrivateProfileStringW(L"Settings", k, x, ini); };
      DeleteFileW(ini); ConfigLoad(ini); CHECK(cfg.switchKey == VK_F5 && cfg.padSwitch && cfg.showMessage && !cfg.menuKey && !cfg.padMenu);
      ConfigSave(); CHECK(GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES);
      put(L"SwitchKey", L"q"); put(L"ControllerSwitch", L"0"); ConfigLoad(ini); CHECK(cfg.switchKey == 'Q' && !cfg.padSwitch);
      put(L"SwitchKey", L"0x09"); ConfigLoad(ini); CHECK(cfg.switchKey == VK_TAB); put(L"SwitchKey", L"None"); ConfigLoad(ini); CHECK(cfg.switchKey == 0);
      DeleteFileW(ini); ConfigLoad(ini); }
    HMODULE xi = GetModuleHandleA("XINPUT1_4.dll"); CHECK(xi && SetImport((void*)GetProcAddress(xi, "XInputGetState"), (void*)&FakePad)); CHECK(OverlayInstall());
    HWND w = HiddenWindow(); auto procBefore = GetWindowLongPtrW(w, GWLP_WNDPROC); D3DPRESENT_PARAMETERS pp; auto dev = MakeDevice(w, pp, 1280, 900); CHECK(dev != nullptr);
    if (!dev) { puts("FAIL no device"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); }
    auto lit = [&](const char* file) { CHECK(Capture(dev, file)); FILE* f = fopen(file, "rb"); std::vector<uint8_t> d(54 + 1280 * 900 * 4); fread(d.data(), 1, d.size(), f); fclose(f);
        int n = 0; for (int y = 20; y < 60; y++) for (int x = 20; x < 300; x++) n += d[54 + (y * 1280 + x) * 4 + 1] > 170; return n; };
    auto frames = [&](const char* file) { int n = 0; for (int i = 0; i < 24; i++) { Pump(); dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF405060, 1, 0); dev->BeginScene(); dev->EndScene(); if (i == 23) n = lit(file); dev->Present(nullptr, nullptr, nullptr, nullptr); Sleep(8); } return n; };
    TakeMessage(msg, 96); CHECK(frames("switch_idle.bmp") == 0);
    DoSwitch((uintptr_t)spl); CHECK(frames("switch_message.bmp") > 50); At<void*>(bio, 0x34) = cam1; Sleep(1900);
    cfg.showMessage = false; DoSwitch((uintptr_t)spl); CHECK(LocalPlayer() == (uintptr_t)p0 && frames("switch_quiet.bmp") == 0);
    CHECK(GetWindowLongPtrW(w, GWLP_WNDPROC) == procBefore);
    XINPUT_STATE xs; padButtons = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB; padStick = 30000; CHECK(XInputGetState(0, &xs) == 0 && xs.Gamepad.wButtons == padButtons && xs.Gamepad.sThumbLX == 30000);
#else
    puts("-- health bars: projection built by the game's own function");
    static char ems[8][SZ]; static void* list[9];
    float* proj = (float*)(bio + 0x100); Call<void>(0xE6E800, proj, 10.0f, 100000.0f, 45.0f * 0.0174532925f, 1280.0f / 900.0f);
    float* view = (float*)(bio + 0xC0); for (int i = 0; i < 16; i++) view[i] = i % 5 == 0 ? 1.0f : 0; view[13] = -150;     // camera 150 up, looking down -Z
    int reg[4] = {0, 0, 1280, 900}; memcpy(bio + 0x48, reg, 16); At<int>(rend, 0x120) = 1280; At<int>(rend, 0x124) = 900;
    for (int i = 0; i < 8; i++) { char* o = ems[i]; *(void***)o = vtEnemy; At<int>(o, 0x10) = 2; At<short>(o, 0xF10) = (short)(120 + i * 110); At<short>(o, 0xF12) = 1000; float p[3] = {i * 130.f - 100, 0, -400.f - i * 250}; memcpy(o + 0x50, p, 12); p[1] = 110; memcpy(o + 0x190, p, 12); list[i] = o; }
    list[8] = p0; At<void*>(enemies, 0x3C) = list; At<int>(enemies, 0x30) = 9;
    Bar bars[16]; int nb = EnemyBars(bars, 16, 80); printf("bars %d, first %.3f %.3f\n", nb, bars[0].x, bars[0].y); CHECK(nb == 8);
    CHECK(bars[0].x < 0.5f && bars[3].x > 0.5f && bars[0].y < 0.5f && std::fabs(bars[0].dist - 4) < 0.1f);
    CHECK(EnemyBars(bars, 16, 6) == 1); At<int>(ems[0], 0x2BD0) = 1; CHECK(EnemyBars(bars, 16, 80) == 7); At<int>(ems[0], 0x2BD0) = 0; { float z = 500; memcpy(ems[1] + 0x58, &z, 4); CHECK(EnemyBars(bars, 16, 80) == 7); z = -650; memcpy(ems[1] + 0x58, &z, 4); }
    CHECK(X87Clean());

    // ---- screenshots with the fake state above
    ConfigLoad(L"C:\\nonexistent-dir\\x.ini"); for (int t : {T_God, T_Ammo, T_NoRecoil, T_Speed, T_PartnerGod, T_Bars}) toggles[t].on = true;
    toggles[T_God].hotkey = VK_F1; cfg.startOpen = true; cfg.barNumbers = true; At<float>(cam0, 0x4C) = 45;
    IDirectInput8A* di = nullptr; IDirectInputDevice8A* kb = nullptr;   // created before the overlay, like the game's
    CHECK(SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr), 0x800, IID_IDirectInput8A, (void**)&di, nullptr)) && SUCCEEDED(di->CreateDevice(GUID_SysKeyboard, &kb, nullptr)));
    void* diBefore = kb ? (*(void***)kb)[9] : nullptr;
    HMODULE xi = GetModuleHandleA("XINPUT1_4.dll");
    CHECK(xi && SetImport((void*)GetProcAddress(xi, "XInputGetState"), (void*)&FakePad));
    CHECK(OverlayInstall());
    CHECK(kb && (*(void***)kb)[9] != diBefore);
    HWND w = HiddenWindow(); D3DPRESENT_PARAMETERS pp; auto dev = MakeDevice(w, pp, 1280, 900); CHECK(dev != nullptr);
    auto barDrawn = [&](const char* file, const Bar& b) {      // the left end of the bar must be light grey in the picture
        FILE* f = fopen(file, "rb"); if (!f) return false; std::vector<uint8_t> d(54 + 1280 * 900 * 4); size_t n = fread(d.data(), 1, d.size(), f); fclose(f);
        int x = (int)(b.x * 1280 - b.width * 640) + 3, y = (int)(b.y * 900) - 3; const uint8_t* q = d.data() + 54 + (y * 1280 + x) * 4;
        printf("   pixel %d,%d = %d %d %d\n", x, y, q[2], q[1], q[0]); return n == d.size() && q[0] > 150 && q[1] > 150 && q[2] > 150;
    };
    if (dev) for (int t = 0; t < 4; t++) for (int i = 0; i < 24; i++) {
        Pump();
        if (ImGui::GetCurrentContext()) if (auto* win = ImGui::FindWindowByName(TRAINER_NAME " " TRAINER_VERSION)) {
            const char* names[] = {"Character", "Player", "Partner", "Enemies & Camera", "Mercenaries", "Skill Points", "Diagnostics", "Settings"}; const int shown[] = {0x7, 0x38, 0x40, 0x80};
            for (int k = 0; k < 8; k++) win->DC.StateStorage->SetInt(win->GetID(names[k]), shown[t] >> k & 1);
        }
        dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF405060, 1, 0); dev->BeginScene(); dev->EndScene();
        if (i == 23) { char p[300]; snprintf(p, 300, "%s_tab%d.bmp", v[2], t); CHECK(Capture(dev, p)); if (t) { Bar now[16]; int n = EnemyBars(now, 16, cfg.barRange); CHECK(n == 8 && barDrawn(p, now[5])); } }
        dev->Present(nullptr, nullptr, nullptr, nullptr); Sleep(8);
    }
    puts("-- input goes to the menu only");
    XINPUT_STATE xs; POINT a0, a1; padButtons = XINPUT_GAMEPAD_A; padStick = 30000;
    OverlaySetOpen(true); GetCursorPos(&a0); CHECK(XInputGetState(0, &xs) == 0 && !xs.Gamepad.wButtons && !xs.Gamepad.sThumbLX);
    GetCursorPos(&a1); CHECK(a0.x == a1.x && a0.y == a1.y);
    OverlaySetOpen(false); XInputGetState(0, &xs); CHECK(!xs.Gamepad.wButtons);            // button still held from the menu
    padButtons = 0; XInputGetState(0, &xs); padButtons = XINPUT_GAMEPAD_A; XInputGetState(0, &xs); CHECK(xs.Gamepad.wButtons == XINPUT_GAMEPAD_A && xs.Gamepad.sThumbLX == 30000);
    padButtons = 0;
    puts("-- the game's own keyboard, mouse and controller code, with everything held down");
    {
        static char pads[0x3000], keys[0xB00], mice[0x100], app[0x2600]; auto image = (char*)0x400000; auto nt = (IMAGE_NT_HEADERS*)(image + ((IMAGE_DOS_HEADER*)image)->e_lfanew);
        static SHORT(WINAPI* sHeld)(int) = [](int) -> SHORT { return (SHORT)0x8000; }; static BOOL(WINAPI* sAt)(POINT*) = [](POINT* p) -> BOOL { *p = {100, 100}; return TRUE; }; static BOOL(WINAPI* sClip)(const RECT*) = [](const RECT*) -> BOOL { return TRUE; };
        for (auto im = (IMAGE_IMPORT_DESCRIPTOR*)(image + nt->OptionalHeader.DataDirectory[1].VirtualAddress); im->Name; im++) {
            if (_stricmp(image + im->Name, "user32.dll")) continue;
            auto n = (IMAGE_THUNK_DATA*)(image + im->OriginalFirstThunk); auto a = (void**)(image + im->FirstThunk);
            for (; n->u1.AddressOfData; n++, a++) { if (IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal)) continue; const char* s = ((IMAGE_IMPORT_BY_NAME*)(image + n->u1.AddressOfData))->Name;
                *a = !strcmp(s, "GetAsyncKeyState") ? (void*)sHeld : !strcmp(s, "GetCursorPos") ? (void*)sAt : !strcmp(s, "ClipCursor") ? (void*)sClip : (void*)GetProcAddress(GetModuleHandleA("user32.dll"), s); }
        }
        static HRESULT(WINAPI* sPoll)(void*) = [](void*) -> HRESULT { return 0; }; static HRESULT(WINAPI* sState)(void*, DWORD, int*) = [](void*, DWORD n, int* p) -> HRESULT { memset(p, 0, n); p[0] = 40; p[1] = 30; p[3] = 0x80; return 0; };
        static void* mvt[32]; mvt[25] = (void*)sPoll; mvt[9] = (void*)sState; static void** mdev = mvt;
        G(sPadInput, pads); G(sKeyInput, keys); G(sMouseInput, mice); *(void**)0x186E870 = app; app[0x2559] = 1; At<HWND>(app, 300) = w;
        pads[0x21] = 1; keys[0xA08] = 1; mice[0xA2] = 1; mice[0x38] = 1; At<void*>(mice, 0xB4) = &mdev; At<float>(mice, 0xAC) = 2;
        char* pad = pads + 0x3C; pad[4] = pad[5] = 1; pad[7] = 4; memset(pad + 0x2B8, 0x31, 0x18);
        void** xslot = nullptr; for (auto dl = (IMAGE_DELAYLOAD_DESCRIPTOR*)(image + nt->OptionalHeader.DataDirectory[13].VirtualAddress); dl->DllNameRVA; dl++) { uintptr_t r = dl->Attributes.RvaBased ? 0x400000 : 0; if (_strnicmp((char*)(r + dl->DllNameRVA), "xinput", 6)) continue;
            auto n = (IMAGE_THUNK_DATA*)(r + dl->ImportNameTableRVA); auto a = (void**)(r + dl->ImportAddressTableRVA); for (; n->u1.AddressOfData; n++, a++) if ((n->u1.Ordinal & 0xFFFF) == 2) xslot = a; }
        CHECK(xslot != nullptr); if (xslot) *xslot = (void*)&FakePad; padButtons = 0xFFFF;     // straight past our filter, as a leak would be
        auto poll = [&] { Call<void>(0xF48680, keys); Call<void>(0xF48D40, mice); Call<int>(0xF46630, pad, 1); };
        auto kbd = [&] { int n = 0; for (int i = 0; i < 8; i++) n += At<uint32_t>(keys, 0x128 + i * 4) != 0; return n; };
        poll(); CHECK(kbd() == 8); CHECK(At<int>(mice, 0x3C) == 80 && At<int>(mice, 0x48) == 1); CHECK(At<uint32_t>(pad, 0x15C) != 0); CHECK(InputReaches());
        BlockInput(true); CHECK(!pads[0x21] && !keys[0xA08] && !mice[0xA2]);
        poll(); CHECK(kbd() == 0); CHECK(!At<int>(mice, 0x3C) && !At<int>(mice, 0x40) && !At<int>(mice, 0x48)); CHECK(!At<uint32_t>(pad, 0x15C) && !At<int>(pad, 0x174) && !At<int>(pad, 0x17C)); CHECK(!InputReaches());
        BlockInput(false); CHECK(pads[0x21] == 1 && keys[0xA08] == 1 && mice[0xA2] == 1); poll(); CHECK(kbd() == 8 && At<int>(mice, 0x48) == 1 && At<uint32_t>(pad, 0x15C) != 0);
        BlockInput(true); At<int>(gm, 0x878) = 1; BlockInput(true); CHECK(pads[0x21] == 1 && keys[0xA08] == 1 && mice[0xA2] == 1); At<int>(gm, 0x878) = 0;      // going online gives everything back
        BlockInput(false); keys[0xA08] = 0; BlockInput(true); BlockInput(false); CHECK(!keys[0xA08]); keys[0xA08] = 1;                                         // a switch the game turned off itself stays off
        G(sPadInput, nullptr); G(sKeyInput, (void*)0x7FFF0000); G(sMouseInput, nullptr); BlockInput(true); BlockInput(false); padButtons = 0; CHECK(X87Clean());
    }
    puts("-- the real game's delay-loaded XInput table");
    {
        auto nt = (IMAGE_NT_HEADERS*)(0x400000 + ((IMAGE_DOS_HEADER*)0x400000)->e_lfanew); auto d = (IMAGE_DELAYLOAD_DESCRIPTOR*)(0x400000 + nt->OptionalHeader.DataDirectory[13].VirtualAddress);
        void** slot = nullptr;
        for (; d->DllNameRVA && !slot; d++) { uintptr_t r = d->Attributes.RvaBased ? 0x400000 : 0; auto n = (IMAGE_THUNK_DATA*)(r + d->ImportNameTableRVA); auto a = (void**)(r + d->ImportAddressTableRVA);
            printf("   %s\n", (char*)(r + d->DllNameRVA)); if (!_strnicmp((char*)(r + d->DllNameRVA), "xinput", 6)) for (; n->u1.AddressOfData; n++, a++) { printf("   entry %lX -> %p\n", n->u1.Ordinal, *a); if ((n->u1.Ordinal & 0xFFFF) == 2 && n->u1.Ordinal >> 31) slot = a; } }
        CHECK(slot != nullptr); void* before = slot ? *slot : nullptr; CHECK(OverlayHookPad(0x400000)); CHECK(slot && *slot != before);
        if (slot) { DWORD r = ((DWORD(WINAPI*)(DWORD, XINPUT_STATE*))*slot)(3, &xs); printf("   pad 3 -> %lu\n", r); CHECK(r == ERROR_DEVICE_NOT_CONNECTED || r == ERROR_SUCCESS); }
    }
#endif
    printf("%s (%d failures)\n", fails ? "FAIL" : "PASS", fails); fflush(stdout);
    TerminateProcess(GetCurrentProcess(), fails ? 1 : 0);
    return 0;
}
// The parent reserves the game's address range in a suspended child before Windows can use it for something else.
int main(int c, char** v) {
    if (GetEnvironmentVariableA("HOOKTEST_CHILD", nullptr, 0)) return Run(c, v);
    SetEnvironmentVariableA("HOOKTEST_CHILD", "1");
    for (int i = 0; i < 20; i++) {
        STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi; std::wstring cmd = GetCommandLineW();
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) return 3;
        if (!VirtualAllocEx(pi.hProcess, (void*)0x400000, 0x14AB000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) { TerminateProcess(pi.hProcess, 0); continue; }
        ResumeThread(pi.hThread);
        DWORD r = WAIT_TIMEOUT; if (WaitForSingleObject(pi.hProcess, 45000) == WAIT_TIMEOUT) { TerminateProcess(pi.hProcess, 99); return 99; }
        GetExitCodeProcess(pi.hProcess, &r); return (int)r;
    }
    return 77;
}
