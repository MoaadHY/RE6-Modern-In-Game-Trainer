#include "game.h"
#include "config.h"
#include "signatures.h"
#include "overlay.h"
#include "MinHook.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace game {
static uintptr_t Singleton(sig::Id id) { return sig::At(id) ? ReadOr<uintptr_t>(sig::At(id), 0) : 0; }
static int ModeId() { uintptr_t g = Singleton(sig::sGameMan); return g ? ReadOr<int>(g + 0xAC, -1) : -1; }

// ---------------------------------------------------------------- online guard
static std::atomic<const char*> g_reason{"waiting for the game"};
const char* GuardReason() { return g_reason; }

Guard CheckGuard() {
    if (!sig::At(sig::sGameMan) || !sig::At(sig::sPlayer)) { g_reason = "network state could not be located, cheats stay off"; return Guard::Unknown; }
    uintptr_t g = 0;
    if (!Read(sig::At(sig::sGameMan), g) || !g) { g_reason = "game is still starting"; return Guard::Unknown; }
    int mode, split, screen, coop, type[8];
    if (!Read(g + 0xAC, mode) || !Read(g + 0x868, split) || !Read(g + 0x86C, screen) || !Read(g + 0x878, coop) || !Read(g + 0x5B0, type)) {
        g_reason = "network state could not be read, cheats are off"; return Guard::Unknown;
    }
    if (coop) { g_reason = "co-op session active"; return Guard::Online; }
    for (int t : type) if (t == 2) { g_reason = "remote player present"; return Guard::Online; }
    if (mode != 0 && mode != 0x1E && mode != 0x50) { g_reason = "this mode is not a solo mode"; return Guard::Online; }
    if (split || screen == 1 || screen == 4) { g_reason = "split-screen, solo play only"; return Guard::Online; }
    g_reason = "no network session"; return Guard::Offline;
}
bool WritesAllowed() { return CheckGuard() == Guard::Offline; }

// ---------------------------------------------------------------- reads
int Mode() { int m = ModeId(); return m == 0 ? 0 : m == 0x1E || m == 0x50 ? 1 : -1; }

// Every object's fifth virtual function is "mov eax, class / ret"; read the class pointer instead of calling it.
static uintptr_t ClassOf(uintptr_t obj) {
    uintptr_t vt = ReadOr<uintptr_t>(obj, 0), fn = vt ? ReadOr<uintptr_t>(vt + 0x10, 0) : 0;
    if (!fn || ReadOr<uint8_t>(fn, 0) != 0xB8 || ReadOr<uint8_t>(fn + 5, 0) != 0xC3) return 0;
    return ReadOr<uintptr_t>(fn + 1, 0);
}
static bool ClassName(uintptr_t cls, char (&out)[48]) {
    uintptr_t p = cls ? ReadOr<uintptr_t>(cls + 4, 0) : 0;
    if (!p) return false;
    for (int i = 0; i < 47; i++) { if (!Read(p + i, out[i])) return false; if (!out[i]) return true; }
    out[47] = 0; return true;
}
bool IsClass(uintptr_t obj, const char* want) {
    char n[48]; uintptr_t c = ClassOf(obj);
    for (int i = 0; i < 12 && c; i++, c = ReadOr<uintptr_t>(c + 0x10, 0)) if (ClassName(c, n) && !strcmp(n, want)) return true;
    return false;
}
// The class of a given function table never changes, so it is looked up once. Lossy cache: a race only costs a second lookup.
static bool IsEnemy(uintptr_t obj) {
    static std::atomic<uintptr_t> cache[256];
    uintptr_t vt = ReadOr<uintptr_t>(obj, 0);
    if (!vt) return false;
    auto& c = cache[(vt >> 2) * 2654435761u >> 24];
    uintptr_t v = c;
    if ((v & ~(uintptr_t)3) == vt && (v & 2)) return v & 1;
    bool e = IsClass(obj, "uEnemy");
    c = vt | 2 | (e ? 1 : 0);
    return e;
}
static bool Alive(uintptr_t obj) { uint32_t s; return obj && Read(obj + 0x10, s) && ((s & 7) == 1 || (s & 7) == 2); }

static uintptr_t PlayerAt(int i) {
    uintptr_t s = Singleton(sig::sPlayer), p = s && i >= 0 && i < 8 ? ReadOr<uintptr_t>(s + 0x24 + i * 4, 0) : 0;
    return Alive(p) && ReadOr<uint8_t>(p + 0x4E88, 0xFF) == i ? p : 0;
}
static int LocalIndex() { uintptr_t g = Singleton(sig::sGameMan); return g ? ReadOr<int>(g + 0x5A4, -1) : -1; }
uintptr_t LocalPlayer() {
    uintptr_t p = PlayerAt(LocalIndex());
    return p && ReadOr<int>(p + 0x4E90, -1) == 0 ? p : 0;
}
uintptr_t PartnerPlayer() {
    int i = LocalIndex();
    if (ModeId() != 0 || i < 0 || i > 1) return 0;
    uintptr_t p = PlayerAt(i ^ 1);
    return p && ReadOr<int>(p + 0x4E90, -1) == 1 ? p : 0;
}
std::string CharacterName(uintptr_t p) {
    char n[48];
    if (!p || !ClassName(ClassOf(p), n)) return "-";
    for (const char* k : {"Leon", "Helena", "Chris", "Piers", "Jake", "Sherry", "Agent", "Ada", "Carla", "Hunk"}) if (strstr(n, k)) return k;
    return n[0] == 'u' ? n + 1 : n;
}
static bool Down(uintptr_t p) { return ReadOr<short>(p + 0xF10, 0) <= 1 || (ReadOr<uint32_t>(p + 0x2A08, ~0u) >> 14 & 3) || (ReadOr<uint32_t>(p + 0x4E68, ~0u) >> 1 & 1); }

static uintptr_t ItemAtSlot(uintptr_t p, int slot) {
    if (slot < 0) return 0;
    for (int i = 0; i < 24; i++) {
        uintptr_t it = p + 0x46E0 + i * 0x1C;
        if (ReadOr<uint8_t>(it + 5, 0xFF) == slot) return ReadOr<uint8_t>(it + 4, 0) ? it : 0;
    }
    return 0;
}
enum class Kind { Gun, Throw, Tablet, Other };
static Kind KindOf(int id) {
    if ((id >= 0x113 && id <= 0x116) || id == 0x120) return Kind::Throw;
    if ((id >= 0x101 && id <= 0x112) || id == 0x117 || id == 0x128) return Kind::Gun;
    return id == 0x11D ? Kind::Tablet : Kind::Other;
}
static int CountIndex(uintptr_t item) {
    int id = ReadOr<uint16_t>(item + 6, 0), mode = ReadOr<uint8_t>(item + 8, 0);
    return (id == 0x103 || id == 0x110 || id == 0x112 || id == 0x117) && mode < 3 ? mode : 0;
}

static uintptr_t SaveSlot() {
    uintptr_t s = Singleton(sig::sInfoMan); uint32_t i = s ? ReadOr<uint32_t>(s + 0x20, ~0u) : ~0u;
    return i < 4 ? s + i * 0xFDD8 : 0;
}

void TakeSnapshot(Snapshot& s) {
    s = {}; s.item = s.count = -1; s.netBusy = s.netCount = -1;
    if ((s.player = LocalPlayer())) {
        s.hp = ReadOr<short>(s.player + 0xF10, 0); s.maxHp = ReadOr<short>(s.player + 0xF12, 0);
        s.stamina = ReadOr<float>(s.player + 0x3B00, 0); s.maxStamina = ReadOr<float>(s.player + 0x3B04, 0);
        if (uintptr_t it = ItemAtSlot(s.player, ReadOr<int>(s.player + 0x46D8, -1))) {
            int k = CountIndex(it);
            s.item = ReadOr<uint16_t>(it + 6, 0); s.count = ReadOr<short>(it + 0xA + k * 2, 0); s.maxCount = ReadOr<short>(it + 0x10 + k * 2, 0);
        }
    }
    if ((s.partner = PartnerPlayer())) { s.partnerHp = ReadOr<short>(s.partner + 0xF10, 0); s.partnerMaxHp = ReadOr<short>(s.partner + 0xF12, 0); }
    if (uintptr_t g = Singleton(sig::sGameMan); g && Mode() == 1) {
        s.timer = ReadOr<float>(g + 0x486C, 0); s.comboTime = ReadOr<float>(g + 0x4270, 0); s.combo = ReadOr<int>(g + 0x4268, 0);
    }
    if (uintptr_t c = Singleton(sig::sBioCamera)) if (uintptr_t cam = ReadOr<uintptr_t>(c + 0x34, 0)) s.fov = ReadOr<float>(cam + 0x4C, 0);
    if (uintptr_t e = Singleton(sig::sEnemy)) s.enemies = ReadOr<int>(e + 0x30, 0);
    if (uintptr_t n = Singleton(sig::sBioNetwork)) { s.netBusy = ReadOr<uint8_t>(n + 0x303B, 0); s.netCount = ReadOr<int>(n + 0x40, 0); }
    if (uintptr_t sv = SaveSlot()) s.pointsValid = Read(sv + 0x72C, s.points) && s.points >= 0 && s.points <= 9999999;
}

// ---------------------------------------------------------------- enemy health bars
struct View { float m[16], p[16]; float l, t, w, h; };
static bool GetView(View& v) {
    uintptr_t c = Singleton(sig::sBioCamera), r = Singleton(sig::sRender);
    if (!c || !r || !ReadOr<uintptr_t>(c + 0x34, 0)) return false;
    int reg[4]; float rw = (float)ReadOr<int>(r + 0x120, 0), rh = (float)ReadOr<int>(r + 0x124, 0);
    if (rw < 64 || rh < 64 || !Read(c + 0x30 + 0x90, v.m) || !Read(c + 0x30 + 0xD0, v.p) || !Read(c + 0x30 + 0x18, reg)) return false;
    // A region outside the picture is not in pixels; the whole picture is the best answer then.
    const bool ok = reg[2] - reg[0] > 64 && reg[3] - reg[1] > 64 && reg[0] >= 0 && reg[1] >= 0 && reg[2] <= rw + 1 && reg[3] <= rh + 1;
    v.l = ok ? reg[0] / rw : 0; v.t = ok ? reg[1] / rh : 0; v.w = ok ? (reg[2] - reg[0]) / rw : 1; v.h = ok ? (reg[3] - reg[1]) / rh : 1;
    return true;
}
static bool Project(const View& v, const float* w, float& x, float& y, float& depth) {
    float e[3];
    for (int i = 0; i < 3; i++) e[i] = w[0] * v.m[i] + w[1] * v.m[4 + i] + w[2] * v.m[8 + i] + v.m[12 + i];
    depth = -e[2];
    if (!(depth > 10)) return false;
    x = v.l + v.w * (0.5f + 0.5f * e[0] * v.p[0] / depth);
    y = v.t + v.h * (0.5f - 0.5f * e[1] * v.p[5] / depth);
    return std::isfinite(x) && std::isfinite(y) && x > -0.1f && x < 1.1f && y > -0.1f && y < 1.1f;
}
int EnemyBars(Bar* out, int cap, float maxMetres) {
    uintptr_t em = Singleton(sig::sEnemy), arr = em ? ReadOr<uintptr_t>(em + 0x3C, 0) : 0; View v;
    uint32_t n = em ? ReadOr<uint32_t>(em + 0x30, 0) : 0;
    if (!arr || !n || !LocalPlayer() || !GetView(v)) return 0;
    int k = 0;
    for (uint32_t i = 0; i < std::min(n, 256u) && k < cap; i++) {
        uintptr_t o = ReadOr<uintptr_t>(arr + i * 4, 0); float pos[3], mid[3]; short hp[2];
        if (!Alive(o) || !IsEnemy(o) || (ReadOr<uint32_t>(o + 0x2BD0, 1) & 1)) continue;
        if (!Read(o + 0xF10, hp) || hp[0] <= 0 || hp[1] <= 0 || !Read(o + 0x50, pos)) continue;
        // Head height: twice the centre point above the feet, or a standing person when that looks wrong.
        float up = 0;
        if (Read(o + 0x190, mid) && std::fabs(mid[0] - pos[0]) < 300 && std::fabs(mid[2] - pos[2]) < 300) up = (mid[1] - pos[1]) * 1.6f;
        if (!(up > 60 && up < 1500)) up = 185;
        float top[3] = {pos[0], pos[1] + up + 15, pos[2]}; Bar b;
        if (!Project(v, top, b.x, b.y, b.dist)) continue;
        b.dist /= 100;
        if (b.dist > maxMetres) continue;
        b.hp = hp[0]; b.frac = std::clamp((float)hp[0] / hp[1], 0.0f, 1.0f);
        b.width = std::clamp(0.5f * v.w * v.p[0] * 0.9f / b.dist, 0.018f, 0.09f);
        out[k++] = b;
        static int logged; if (logged < 12) { logged++; char c[48] = ""; ClassName(ClassOf(o), c); LOGI("enemy %s hp %d/%d feet %.0f %.0f %.0f centre %.0f %.0f %.0f -> screen %.2f %.2f at %.1f m", c, hp[0], hp[1], pos[0], pos[1], pos[2], mid[0], mid[1], mid[2], b.x, b.y, b.dist); }
    }
    return k;
}

// ---------------------------------------------------------------- hooks
using Fn0 = void(__fastcall*)(uintptr_t, void*);
using Fn1 = int(__fastcall*)(uintptr_t, void*, int);
using FnUse = void(__fastcall*)(uintptr_t, void*, int, int);
using FnSway = void(__fastcall*)(uintptr_t, void*, uintptr_t, float*, float*);
using FnRecoil = void(__fastcall*)(uintptr_t, void*, uintptr_t, int, int, float, float, int);
static bool EventCamera();
static Fn0 oPlayers, oMove, oCamera;
static Fn1 oHit, oEnemyHp, oPoints;
static FnUse oUse;
using FnState = int(__fastcall*)(uintptr_t, void*, uintptr_t, int, int);
static FnState oAmmoState;
static FnSway oSway;
static FnRecoil oRecoil;
static bool g_hooked[sig::Count];
static Fn0 oSkillA, oSkillB;

static bool On(int t) {
    if (!toggles[t].on || !WritesAllowed()) return false;
    static std::atomic<bool> logged[T_COUNT];
    if (!logged[t].exchange(true)) LOGI("first use in game: %s", toggles[t].key);
    return true;
}
// Picks the player's or the partner's toggle for a character; -1 for anyone else.
static int Owner(uintptr_t p, int mine, int partners) { return !p ? -1 : p == LocalPlayer() ? mine : p == PartnerPlayer() ? partners : -1; }
static bool OnFor(uintptr_t p, int mine, int partners) {
    if (!toggles[mine].on && (partners < 0 || !toggles[partners].on)) return false;
    int t = Owner(p, mine, partners);
    return t >= 0 && On(t);
}

// ---- character switch
static std::atomic<bool> g_switch; static std::atomic<bool> g_msgReady; static char g_msg[96];
void RequestSwitch() { g_switch = true; }
static void Say(const char* m) { if (!g_msgReady) { strcpy_s(g_msg, m); g_msgReady = true; } LOGI("switch: %s", m); }
bool TakeMessage(char* out, size_t n) { if (!g_msgReady) return false; strcpy_s(out, n, g_msg); g_msgReady = false; return true; }

static void DoSwitch(uintptr_t self) {
    using namespace sig;
    if (!SwitchOk()) return Say("Character switch is not available");
    if (!WritesAllowed()) return Say("Character switch is blocked: not offline");
    if (ModeId() != 0) return Say("Character switch works in the campaign only");
    const uintptr_t g = Singleton(sGameMan), cam = Singleton(sBioCamera), area = Singleton(sArea), main = Singleton(sMain);
    const int cur = LocalIndex(), next = cur ^ 1;
    const uintptr_t a = LocalPlayer(), b = PartnerPlayer();
    if (!g || !cam || !main || !area || !ReadOr<uintptr_t>(area + 0x382C, 0) || !a) return Say("Not in a chapter");
    if (!b) return Say("No partner here to switch to");
    if (Down(a) || Down(b)) return Say("Cannot switch while someone is down");
    const uintptr_t camA = ReadOr<uintptr_t>(a + 0x3324, 0), camB = ReadOr<uintptr_t>(b + 0x3324, 0);
    if (!camA || !camB || ReadOr<uint8_t>(cam + 0x1230, 1) || ReadOr<uint8_t>(cam + 0x123C, 1) || (ReadOr<uint32_t>(main + 0x10460, ~0u) >> 19 & 1)
        || ReadOr<uintptr_t>(cam + 0x34, 0) != camA) return Say("Cannot switch during a scene");
    int type[2], pad[2], owner = 0; uint32_t human = 0; short hpA, hpB;
    if (!Read(g + 0x5B0 + cur * 4, type[0]) || !Read(g + 0x5B0 + next * 4, type[1]) || !Read(g + 0x5D0 + cur * 4, pad[0]) || !Read(g + 0x5D0 + next * 4, pad[1])
        || !Read(g + 0x5AC, human) || !Read(g + 0x870, owner) || type[0] != 0 || type[1] != 1 || owner != cur || !Read(a + 0xF10, hpA) || !Read(b + 0xF10, hpB))
        return Say("Cannot switch right now");
    LOGI("switch: %s (slot %d, pad %d) -> %s (slot %d, pad %d), human mask %X", CharacterName(a).c_str(), cur, pad[0], CharacterName(b).c_str(), next, pad[1], human);

    Write(g + 0x5B0 + cur * 4, 1); Write(g + 0x5B0 + next * 4, 0);
    Write(g + 0x5D0 + cur * 4, pad[1]); Write(g + 0x5D0 + next * 4, pad[0]);
    const bool ha = human >> cur & 1, hb = human >> next & 1;
    if (ha != hb) Write(g + 0x5AC, human ^ (1u << cur) ^ (1u << next));
    Write(g + 0x5A4, next); Write(g + 0x870, next);
    auto apply = (Fn1)At(ApplyControl);
    apply(self, nullptr, cur); apply(self, nullptr, next);
    Write(a + 0xF10, hpA); Write(b + 0xF10, hpB);      // the game refills whoever becomes the partner
    // The on-screen display exists only for the human-played hero: hand it over.
    int moved = 0;
    for (int off = 0x4994; off <= 0x49D4; off += 4) {
        uintptr_t x = ReadOr<uintptr_t>(a + off, 0), y = ReadOr<uintptr_t>(b + off, 0);
        const int own = off == 0x49AC ? 0x40 : 0x20C;
        if (x && ReadOr<uintptr_t>(x + own, 0) == a) { Write(x + own, b); moved++; }
        if (y && ReadOr<uintptr_t>(y + own, 0) == b) Write(y + own, a);
        Write(a + off, y); Write(b + off, x);
    }
    // A computer-controlled hero who is aiming has "ignore the stick" set (bit 3 left/right, bit 4 up/down).
    uint32_t aim = 0;
    if (Read(b + 0x4E74, aim) && (aim & 0x18)) { Write(b + 0x4E74, aim & ~0x18u); LOGI("switch: released aim lock %X", aim & 0x18); }
    ((Fn0)At(RebuildViews))(cam, nullptr);
    LOGI("switch: done, %d display objects moved, view camera %08X (wanted %08X)", moved, (unsigned)ReadOr<uintptr_t>(cam + 0x34, 0), (unsigned)camB);
    char m[96]; snprintf(m, sizeof m, "Playing as %s", CharacterName(b).c_str());
    Say(m);
}

// ---- once per frame on the game thread, before the characters move
static void KeepUp(uintptr_t p, int god, int stamina, int ammo) {
    if (!p) return;
    if (god >= 0 && On(god) && !Down(p)) {
        short hp[2]; if (Read(p + 0xF10, hp) && hp[1] > 0 && hp[0] < hp[1]) Write(p + 0xF10, hp[1]);
    }
    if (stamina >= 0 && On(stamina)) {
        float s[2]; if (Read(p + 0x3B00, s) && std::isfinite(s[1]) && s[1] > 0 && s[0] < s[1]) Write(p + 0x3B00, s[1]);
    }
    if (ammo >= 0 && On(ammo)) {        // an empty gun would still ask for a reload
        uintptr_t it = ItemAtSlot(p, ReadOr<int>(p + 0x46D8, -1));
        if (it && KindOf(ReadOr<uint16_t>(it + 6, 0)) == Kind::Gun) {
            int k = CountIndex(it); short n, mx;
            if (Read(it + 0xA + k * 2, n) && Read(it + 0x10 + k * 2, mx) && n <= 0 && mx > 0 && mx <= 999) Write(it + 0xA + k * 2, mx);
        }
    }
}
// Never lets a running clock fall below its highest value; lets go when it runs out or the stage ends.
static void Hold(uintptr_t addr, float& kept, bool on) {
    float v;
    if (!on || !Read(addr, v) || !std::isfinite(v) || v <= 0 || v > 6000) { kept = 0; return; }
    if (v >= kept) kept = v; else Write(addr, kept);
}
// Records why a sideways push of the right stick does not turn the camera. Reads only.
static unsigned g_aimCalls; static float g_aimAngle, g_aimForce;
static void StickCheck(uintptr_t p) {
    static int frames, bad, good; static float turned, last; static unsigned calls; static ULONGLONG next;
    uintptr_t mgr = Singleton(sig::sBioCamera), cam = mgr ? ReadOr<uintptr_t>(mgr + 0x34, 0) : 0; float a[3], t[3];
    const int rx = g_padView.rx, ry = g_padView.ry;
    if (!p || !cam || std::abs(rx) < 20000 || std::abs(ry) > 14000 || !Read(cam + 0x50, a) || !Read(cam + 0x70, t)) { frames = 0; return; }
    const float yaw = std::atan2(t[0] - a[0], t[2] - a[2]) * 57.29578f;
    if (!frames++) { turned = 0; calls = g_aimCalls; } else turned += std::fabs(std::remainder(yaw - last, 360.0f));
    last = yaw;
    if (frames < 20) return;
    const bool stuck = turned < 1; const ULONGLONG now = GetTickCount64();
    if ((stuck ? bad < 60 : good < 6) && now >= next) {
        next = now + 500; (stuck ? bad : good)++;
        LOGI("stick %s: rx %d ry %d turned %.2f | aim calls %u angle %.0f force %.2f | F74 %X F68 %X F6C %X F80 %X act %X lock %d | event %d/%d own cam %d open %d main %X | slot %d type %d pad %d",
            stuck ? "IGNORED" : "ok", rx, ry, turned, g_aimCalls - calls, g_aimAngle, g_aimForce, ReadOr<uint32_t>(p + 0x4E74, 0), ReadOr<uint32_t>(p + 0x4E68, 0), ReadOr<uint32_t>(p + 0x4E6C, 0), ReadOr<uint32_t>(p + 0x4E80, 0),
            ReadOr<uint32_t>(p + 0xF58, 0), ReadOr<int>(p + 0x4DE4, 0), ReadOr<uint8_t>(mgr + 0x1230, 0), ReadOr<uint8_t>(mgr + 0x123C, 0), ReadOr<uintptr_t>(p + 0x3324, 0) == cam, (int)EventCamera(),
            ReadOr<uint32_t>(Singleton(sig::sMain) + 0x10460, 0), LocalIndex(), ReadOr<int>(p + 0x4E90, -1), ReadOr<uint8_t>(p + 0x4E94, 0));
    }
    frames = 0;
}
static void __fastcall hkPlayers(uintptr_t self, void*) {
    oPlayers(self, nullptr);
    if (g_switch.exchange(false)) DoSwitch(self);
    static uintptr_t last; uintptr_t p = LocalPlayer();
    if (p != last) { last = p; LOGI("local player: %s, slot %d, mode %d", CharacterName(p).c_str(), LocalIndex(), ModeId()); }
#ifndef SWITCH_ONLY
    StickCheck(p);
    KeepUp(p, T_God, T_Stamina, T_Ammo);
    KeepUp(PartnerPlayer(), T_PartnerGod, -1, T_PartnerAmmo);
    static float time, combo; uintptr_t g = Singleton(sig::sGameMan);
    const bool mercs = g && p && Mode() == 1;
    Hold(g + 0x486C, time, mercs && On(T_MercTimer));
    Hold(g + 0x4270, combo, mercs && ReadOr<int>(g + 0x4268, 0) > 0 && On(T_MercCombo));
#endif
}

static bool EventCamera() { uintptr_t c = Singleton(sig::sBioCamera); return !c || ReadOr<uint8_t>(c + 0x1230, 1); }
static void __fastcall hkMove(uintptr_t self, void*) {
    // Each character moves by its own time step; scaling it for one call changes only that character.
    float scale = 1;
    if (toggles[T_Freeze].on || toggles[T_Speed].on || toggles[T_AimSpeed].on) {
        if (IsEnemy(self)) {
            // Not exactly zero: damage and death are still handled, and nothing divides by it.
            if (toggles[T_Freeze].on && ReadOr<short>(self + 0xF10, 0) > 0 && !EventCamera() && On(T_Freeze)) scale = 0.001f;
        } else if (self == LocalPlayer() && !EventCamera() && !Down(self)) {
            const bool aim = ReadOr<uint32_t>(self + 0x4E68, 0) >> 4 & 1; const int t = aim ? T_AimSpeed : T_Speed;
            if (On(t)) scale = aim ? cfg.aimSpeed : cfg.runSpeed;
        }
    }
    float dt = 0;
    if (scale == 1 || !Read(self + 0x20, dt)) return oMove(self, nullptr);
    Write(self + 0x20, dt * scale);
    oMove(self, nullptr);
    float now; if (Read(self + 0x20, now) && now == dt * scale) Write(self + 0x20, dt);
}

static int __fastcall hkHit(uintptr_t self, void*, int info) {
    if (info && OnFor(self, T_God, T_PartnerGod)) Write<uint16_t>((uintptr_t)info + 4, 0);
    return oHit(self, nullptr, info);
}
static int __fastcall hkEnemyHp(uintptr_t self, void*, int dmg) {
    if ((short)dmg > 0 && toggles[T_OneHit].on && IsEnemy(self) && On(T_OneHit)) dmg = std::max<int>((short)dmg, ReadOr<short>(self + 0xF10, 0));
    return oEnemyHp(self, nullptr, dmg);
}
static void __fastcall hkUse(uintptr_t self, void*, int slot, int count) {
    if (uintptr_t it = ItemAtSlot(self, slot)) {
        const int id = ReadOr<uint16_t>(it + 6, 0); const Kind k = KindOf(id);
        if (k == Kind::Other) { static std::atomic<int> n; if (n++ < 10) LOGI("item %X used, not covered by a cheat", id); }
        else {
            const int mine = k == Kind::Gun ? T_Ammo : k == Kind::Throw ? T_Grenades : T_Tablets;
            const int theirs = k == Kind::Tablet ? -1 : T_PartnerAmmo;
            if (OnFor(self, mine, theirs)) return;
        }
    }
    oUse(self, nullptr, slot, count);
}
// The game's own "this gun has infinite ammo" question (normally answered by a skill). Saying yes also makes its
// display show the infinity sign instead of the spare rounds, and lets a reload work with none left.
static int __fastcall hkAmmoState(uintptr_t self, void*, uintptr_t player, int id, int mode) {
    if (KindOf(id & 0xFFFF) == Kind::Gun && OnFor(player, T_Ammo, T_PartnerAmmo)) return 1;
    return oAmmoState(self, nullptr, player, id, mode);
}
static void __fastcall hkSway(uintptr_t weapon, void*, uintptr_t player, float* x, float* y) {
    oSway(weapon, nullptr, player, x, y);
    if (toggles[T_NoSway].on && player && player == LocalPlayer() && On(T_NoSway)) { if (x) *x = 0; if (y) *y = 0; }
}
static void __fastcall hkRecoil(uintptr_t self, void*, uintptr_t player, int a, int b, float c, float d, int e) {
    if (player && player == LocalPlayer()) { g_aimCalls++; g_aimAngle = c; g_aimForce = d; }
    uint32_t f = 0;
    const bool hide = toggles[T_NoRecoil].on && player && player == LocalPlayer() && On(T_NoRecoil) && Read(player + 0x4E74, f);
    if (hide) { Write(player + 0x4AFC, 0.0f); if (f & 0x40) Write(player + 0x4E74, f & ~0x40u); }
    oRecoil(self, nullptr, player, a, b, c, d, e);
    if (hide && (f & 0x40) && Read(player + 0x4E74, f)) Write(player + 0x4E74, f | 0x40u);
}
static int __fastcall hkPoints(uintptr_t self, void*, int gain) {
    if (gain > 0 && cfg.pointsMult > 1 && WritesAllowed()) {
        int v = (int)std::min((double)gain * cfg.pointsMult, 9999999.0);
        LOGI("skill points earned: %d -> %d", gain, v); gain = v;
    }
    return oPoints(self, nullptr, gain);
}

// The camera is put back to the game's own values before each update, so changes never stack or feed into its smoothing.
struct CamState { uintptr_t cam; float fov, pos[3], outFov, outPos[3]; };
static CamState g_cam;
static void CameraRestore(uintptr_t cam) {
    if (g_cam.cam != cam) return;
    float fov, pos[3];
    if (Read(cam + 0x4C, fov) && fov == g_cam.outFov) Write(cam + 0x4C, g_cam.fov);
    if (Read(cam + 0x50, pos) && !memcmp(pos, g_cam.outPos, sizeof pos)) Write(cam + 0x50, g_cam.pos);
    g_cam.cam = 0;
}
static void CameraApply(uintptr_t cam) {
    CamState s{cam}; float target[3];
    if (!Read(cam + 0x4C, s.fov) || !Read(cam + 0x50, s.pos) || !Read(cam + 0x70, target)) return;
    float d[3], len = 0;
    for (int i = 0; i < 3; i++) { d[i] = target[i] - s.pos[i]; len += d[i] * d[i]; }
    len = std::sqrt(len);
    if (!std::isfinite(len) || !std::isfinite(s.fov) || s.fov < 3 || s.fov > 150) return;
    // Zoomed views (scopes) get a proportionally smaller change.
    s.outFov = std::clamp(s.fov + cfg.fovAdd * std::min(s.fov / 45.0f, 1.0f), 3.0f, 130.0f);
    const float back = s.fov < 25 ? 0 : cfg.camDist;
    for (int i = 0; i < 3; i++) s.outPos[i] = s.pos[i] - (len > 1 ? d[i] / len * back : 0);
    Write(cam + 0x4C, s.outFov); Write(cam + 0x50, s.outPos);
    g_cam = s;
}
static void __fastcall hkCamera(uintptr_t cam, void*) {
    CameraRestore(cam);
    oCamera(cam, nullptr);
    if (!toggles[T_Camera].on) return;
    uintptr_t mgr = Singleton(sig::sBioCamera), p = LocalPlayer();
    if (mgr && p && ReadOr<uintptr_t>(mgr + 0x34, 0) == cam && ReadOr<uintptr_t>(p + 0x3324, 0) == cam && !EventCamera() && On(T_Camera)) CameraApply(cam);
}

// An open skill screen works on its own copy of the points and saves that copy after a purchase, which would undo an
// edit. The game always keeps copy and save equal, so after an edit a difference means the copy is out of date.
static std::atomic<bool> g_pointsEdited;
static void SyncSkillScreen(uintptr_t screen, int copy) {
    if (!g_pointsEdited || !WritesAllowed()) return;
    uintptr_t s = SaveSlot(); int saved, own;
    if (!s || !Read(s + 0x72C, saved) || !Read(screen + copy, own) || own == saved) return;
    Write(screen + copy, saved); Write(screen + copy + 4, saved);      // the value used, and the one on display
    LOGI("skill screen updated: %d -> %d", own, saved);
}
static void __fastcall hkSkillA(uintptr_t self, void*) { SyncSkillScreen(self, 0x588); oSkillA(self, nullptr); }
static void __fastcall hkSkillB(uintptr_t self, void*) { SyncSkillScreen(self, 0x1A8); oSkillB(self, nullptr); }

bool SetSkillPoints(int v) {
    uintptr_t s = SaveSlot(); int old;
    if (!s || !WritesAllowed() || !Read(s + 0x72C, old)) return false;
    v = std::clamp(v, 0, 9999999);
    LOGI("skill points: %d -> %d", old, v);
    if (!Write(s + 0x72C, v)) return false;
    g_pointsEdited = true;
    return true;
}

static bool InputReaches() {     // anything pressed or moved according to the game itself
    const uintptr_t pad = Singleton(sig::sPadInput), key = Singleton(sig::sKeyInput), mouse = Singleton(sig::sMouseInput);
    uint32_t k[8]{}; int m[4]{};
    if (key) Read(key + 0x128, k);
    if (mouse) Read(mouse + 0x3C, m);
    for (uint32_t x : k) if (x) return true;
    if (m[0] || m[1] || m[3]) return true;
    for (int i = 0; pad && i < 16; i++) { const uintptr_t p = pad + 0x3C + i * 0x2D8; if (ReadOr<uint8_t>(p + 4, 0) && ReadOr<uint32_t>(p + 0x15C, 0)) return true; }
    return false;
}
void BlockInput(bool on) {
    static const struct { sig::Id obj; int flag; } sw[] = {{sig::sPadInput, 0x21}, {sig::sKeyInput, 0xA08}, {sig::sMouseInput, 0xA2}};
    static bool off[3], was; static int frames;
    const bool block = on && WritesAllowed();
    int done = 0;
    for (int i = 0; i < 3; i++) {
        const uintptr_t o = Singleton(sw[i].obj); uint8_t v = 0;
        if (!o || !Read(o + sw[i].flag, v)) continue;
        if (block && v == 1) off[i] = Write<uint8_t>(o + sw[i].flag, 0);
        else if (!block && off[i]) { Write<uint8_t>(o + sw[i].flag, 1); off[i] = false; }
        done += off[i];
    }
    if (on != was) { was = on; frames = 0; LOGI("game input %s (%d of 3 switches)", on ? "off, menu open" : "on, menu closed", on ? done : 3 - done); }
    if (on && ++frames >= 30 && frames % 30 == 0) { static int warned; if (warned < 5 && InputReaches()) { warned++; LOGW("input still reaches the game while the menu is open"); } }
}

template <class F> static void Hook(sig::Id id, F detour, F& orig) {
    uintptr_t a = sig::At(id);
    if (!a) { LOGW("hook %s skipped: signature %s", sig::table[id].name, sig::table[id].status); return; }
    MH_STATUS st = MH_CreateHook((void*)a, (void*)detour, (void**)&orig);
    if (st == MH_OK) st = MH_EnableHook((void*)a);
    g_hooked[id] = st == MH_OK;
    if (st == MH_OK) LOGI("hook %s installed", sig::table[id].name);
    else LOGE("hook %s failed: %s", sig::table[id].name, MH_StatusToString(st));
}
bool InstallHooks() {
    Hook(sig::PlayersUpdate, &hkPlayers, oPlayers);
#ifndef SWITCH_ONLY
    Hook(sig::UnitMove, &hkMove, oMove);
    Hook(sig::CameraUpdate, &hkCamera, oCamera);
    Hook(sig::PlayerHit, &hkHit, oHit);
    Hook(sig::EnemyLoseHp, &hkEnemyHp, oEnemyHp);
    Hook(sig::UseItem, &hkUse, oUse);
    Hook(sig::InfiniteAmmoState, &hkAmmoState, oAmmoState);
    Hook(sig::WeaponSway, &hkSway, oSway);
    Hook(sig::RecoilUpdate, &hkRecoil, oRecoil);
    Hook(sig::SkillScreen, &hkSkillA, oSkillA);
    Hook(sig::SkillScreen2, &hkSkillB, oSkillB);
    Hook(sig::AddSkillPoints, &hkPoints, oPoints);
#endif
    return g_hooked[sig::PlayersUpdate];
}
bool HookOk(int t) {
    using namespace sig;
    switch (t) {
    case T_God: case T_PartnerGod: return g_hooked[PlayerHit] && g_hooked[PlayersUpdate];
    case T_Ammo: case T_PartnerAmmo: return g_hooked[UseItem] && g_hooked[PlayersUpdate];
    case T_Grenades: case T_Tablets: return g_hooked[UseItem];
    case T_Stamina: case T_MercTimer: case T_MercCombo: return g_hooked[PlayersUpdate];
    case T_NoRecoil: return g_hooked[RecoilUpdate];
    case T_NoSway: return g_hooked[WeaponSway];
    case T_OneHit: return g_hooked[EnemyLoseHp];
    case T_Speed: case T_AimSpeed: case T_Freeze: return g_hooked[UnitMove] && At(sBioCamera);
    case T_Camera: return g_hooked[CameraUpdate] && At(sBioCamera);
    case T_Bars: return At(sEnemy) && At(sBioCamera) && At(sRender);
    }
    return false;
}
bool PointsHookOk() { return g_hooked[sig::AddSkillPoints]; }
bool SwitchOk() { using namespace sig; return g_hooked[PlayersUpdate] && At(ApplyControl) && At(RebuildViews) && At(sBioCamera) && At(sArea) && At(sMain); }
}
