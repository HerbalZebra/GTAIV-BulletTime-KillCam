// GTA IV Bullet Time (.asi) - for Complete Edition + FusionFix (Ultimate ASI Loader)
// Toggles slow motion (Mode 1), or slows time while aiming / shooting (Mode 2). Freestanding build (no CRT).
// Build with src/build.sh.
// Native hashes and memory patterns derived from GTAIV.EFLC.FusionFix source (MIT).

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef int                i32;
typedef unsigned long      DWORD;
typedef int                BOOL;
typedef void*              HANDLE;
typedef void*              HMODULE;
typedef void*              HWND;
typedef short              SHORT;

#define WINAPI __stdcall
#define IMP extern "C" __declspec(dllimport)

IMP HMODULE WINAPI GetModuleHandleA(const char*);
IMP DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
IMP HMODULE WINAPI LoadLibraryA(const char*);
IMP void*   WINAPI GetProcAddress(HMODULE, const char*);
IMP HANDLE  WINAPI CreateThread(void*, DWORD, DWORD (WINAPI*)(void*), void*, DWORD, DWORD*);
IMP BOOL    WINAPI CloseHandle(HANDLE);
IMP void    WINAPI Sleep(DWORD);
IMP DWORD   WINAPI GetTickCount(void);
IMP BOOL    WINAPI QueryPerformanceCounter(long long*);
IMP BOOL    WINAPI QueryPerformanceFrequency(long long*);
IMP DWORD   WINAPI GetPrivateProfileStringA(const char*, const char*, const char*, char*, DWORD, const char*);
IMP DWORD   WINAPI GetCurrentProcessId(void);
IMP BOOL    WINAPI DisableThreadLibraryCalls(HMODULE);

IMP BOOL    WINAPI VirtualProtect(void*, DWORD, DWORD, DWORD*);
struct MBI { void* BaseAddress; void* AllocationBase; DWORD AllocationProtect; unsigned RegionSize; DWORD State; DWORD Protect; DWORD Type; };
IMP unsigned WINAPI VirtualQuery(const void*, MBI*, unsigned);
IMP HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMP BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
IMP SHORT   WINAPI GetAsyncKeyState(int);
IMP HWND    WINAPI GetForegroundWindow(void);
IMP DWORD   WINAPI GetWindowThreadProcessId(HWND, DWORD*);

extern "C" int _fltused = 0;
extern "C" void* memset(void* d, int c, unsigned n) { u8* p = (u8*)d; while (n--) *p++ = (u8)c; return d; }
extern "C" void* memcpy(void* d, const void* s, unsigned n) { u8* a = (u8*)d; const u8* b = (const u8*)s; while (n--) *a++ = *b++; return d; }

// ---------------------------------------------------------------- utils
static int slen(const char* s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char* d, const char* s) { while ((*d++ = *s++)); }
static void scat(char* d, const char* s) { scpy(d + slen(d), s); }
static char up(char c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }
static bool sieq(const char* a, const char* b) { while (*a && *b) { if (up(*a) != up(*b)) return false; a++; b++; } return *a == *b; }

static bool Readable(const void* p, unsigned len)
{
    const u8* a = (const u8*)p; const u8* end = a + len;
    while (a < end) {
        MBI m; if (!VirtualQuery(a, &m, sizeof(m))) return false;
        if (m.State != 0x1000 /*MEM_COMMIT*/) return false;
        if (m.Protect & 0x101 /*NOACCESS|GUARD*/ ) return false;
        if (!(m.Protect & 0xEE)) return false;   // any readable protection
        a = (const u8*)m.BaseAddress + m.RegionSize;
    }
    return true;
}

static char g_ini[520], g_log[520];
static HANDLE g_logFile = (HANDLE)-1;

static void Log(const char* s)
{
    if (g_logFile == (HANDLE)-1) return;
    DWORD w; WriteFile(g_logFile, s, slen(s), &w, 0); WriteFile(g_logFile, "\r\n", 2, &w, 0);
}
static void utoa_hex(u32 v, char* out) { const char* h = "0123456789ABCDEF"; out[0]='0'; out[1]='x'; for (int i = 0; i < 8; i++) out[2+i] = h[(v >> (28 - 4*i)) & 15]; out[10] = 0; }
static void LogHex(const char* label, u32 v) { char b[128]; char h[16]; scpy(b, label); utoa_hex(v, h); scat(b, h); Log(b); }

static float parse_float(const char* s, float def)
{
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return def;
    float sign = 1.f; if (*s == '-') { sign = -1.f; s++; }
    float v = 0.f; bool any = false;
    while (*s >= '0' && *s <= '9') { v = v * 10.f + (*s - '0'); s++; any = true; }
    if (*s == '.') { s++; float f = 0.1f; while (*s >= '0' && *s <= '9') { v += (*s - '0') * f; f *= 0.1f; s++; any = true; } }
    return any ? sign * v : def;
}
static int parse_int(const char* s, int def)
{
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return def;
    int v = 0; bool neg = false; if (*s == '-') { neg = true; s++; }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2; bool any = false;
        for (;; s++) { char c = up(*s); int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1; if (d < 0) break; v = v * 16 + d; any = true; }
        return any ? v : def;
    }
    bool any = false; while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; any = true; }
    return any ? (neg ? -v : v) : def;
}

static void trim_comment(char* s)
{
    for (char* p = s; *p; p++) if (*p == ';' || (*p == '/' && p[1] == '/')) { *p = 0; break; }
    int n = slen(s); while (n > 0 && (s[n-1] == ' ' || s[n-1] == '\t')) s[--n] = 0;
    char* b = s; while (*b == ' ' || *b == '\t') b++; if (b != s) scpy(s, b);
}
static void ini_str(const char* key, const char* def, char* out, int cap)
{
    GetPrivateProfileStringA("MAIN", key, def, out, cap, g_ini);
    trim_comment(out);
}
static float ini_float(const char* key, float def) { char b[64]; ini_str(key, "", b, 64); return parse_float(b, def); }
static int   ini_int(const char* key, int def)    { char b[64]; ini_str(key, "", b, 64); return parse_int(b, def); }

static int parse_key(const char* s)
{
    if (!*s || sieq(s, "NONE") || sieq(s, "0")) return 0;
    if (s[1] == 0) { char c = up(s[0]); if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c; }
    if (up(s[0]) == 'F' && s[1] >= '1' && s[1] <= '9') { int n = parse_int(s + 1, 0); if (n >= 1 && n <= 24) return 0x6F + n; }
    struct { const char* n; int vk; } map[] = {
        {"CAPSLOCK",0x14},{"CAPS",0x14},{"TAB",0x09},{"SHIFT",0x10},{"LSHIFT",0xA0},{"RSHIFT",0xA1},
        {"CTRL",0x11},{"LCTRL",0xA2},{"RCTRL",0xA3},{"ALT",0x12},{"LALT",0xA4},{"RALT",0xA5},
        {"SPACE",0x20},{"MOUSE1",0x01},{"LMB",0x01},{"MOUSE2",0x02},{"RMB",0x02},{"MOUSE3",0x04},{"MMB",0x04},
        {"MOUSE4",0x05},{"MOUSE5",0x06},{"XBUTTON1",0x05},{"XBUTTON2",0x06},
        {"NUMPAD0",0x60},{"NUMPAD1",0x61},{"NUMPAD2",0x62},{"NUMPAD3",0x63},{"NUMPAD4",0x64},{"NUMPAD5",0x65},
        {"NUMPAD6",0x66},{"NUMPAD7",0x67},{"NUMPAD8",0x68},{"NUMPAD9",0x69},
        {"INSERT",0x2D},{"DELETE",0x2E},{"HOME",0x24},{"END",0x23},{"PAGEUP",0x21},{"PAGEDOWN",0x22},
    };
    for (unsigned i = 0; i < sizeof(map)/sizeof(map[0]); i++) if (sieq(s, map[i].n)) return map[i].vk;
    return parse_int(s, 0);
}

// ---------------------------------------------------------------- config
static struct {
    bool  startEnabled = true;
    int   toggleKey = 0x14;   // Caps Lock
    int   holdKey = 0;        // optional: manual slow-mo while held
    float scale = 0.30f;
    bool  onAim = true;
    bool  onShoot = true;
    bool  onlyWithGun = true;
    bool  allowInVehicle = true;
    float rampIn = 0.15f;
    float rampOut = 0.30f;
    float linger = 0.35f;
    bool  showMessages = true;
    bool  controller = true;
    int   mode = 1;           // 1 = pure toggle, 2 = auto while aiming/shooting (when armed)
    u16   padMask = 0x0080;   // R3
} cfg;

static void LoadConfig()
{
    char b[64];
    cfg.startEnabled  = ini_int("EnabledOnStart", 0) != 0;
    ini_str("ToggleKey", "CAPSLOCK", b, 64); cfg.toggleKey = parse_key(b);
    ini_str("HoldKey", "NONE", b, 64);       cfg.holdKey = parse_key(b);
    cfg.scale = ini_float("SlowMoScale", 0.30f);
    if (cfg.scale < 0.05f) cfg.scale = 0.05f; if (cfg.scale > 1.0f) cfg.scale = 1.0f;
    cfg.onAim         = ini_int("SlowWhenAiming", 1) != 0;
    cfg.onShoot       = ini_int("SlowWhenShooting", 1) != 0;
    cfg.onlyWithGun   = ini_int("OnlyWithGuns", 1) != 0;
    cfg.allowInVehicle= ini_int("AllowInVehicles", 1) != 0;
    cfg.rampIn  = ini_float("RampInSeconds", 0.15f);
    cfg.rampOut = ini_float("RampOutSeconds", 0.30f);
    cfg.linger  = ini_float("LingerSeconds", 0.35f);
    cfg.showMessages = ini_int("ShowMessages", 1) != 0;
    cfg.controller   = ini_int("ControllerSupport", 1) != 0;
    cfg.mode         = ini_int("Mode", 1) == 2 ? 2 : 1;
    ini_str("ControllerToggle", "R3", b, 64);
    if (sieq(b, "L3")) cfg.padMask = 0x0040; else if (sieq(b, "L3+R3")) cfg.padMask = 0x00C0;
    else if (sieq(b, "BACK")) cfg.padMask = 0x0020; else if (sieq(b, "NONE")) cfg.padMask = 0; else cfg.padMask = 0x0080;
}

// ---------------------------------------------------------------- pattern scan
static u8* g_textBeg; static u8* g_textEnd; static u8* g_dataBeg; static u8* g_dataEnd;

static void InitTextRange()
{
    u8* base = (u8*)GetModuleHandleA(0);
    u32 pe = *(u32*)(base + 0x3C);
    u16 nsec = *(u16*)(base + pe + 6);
    u16 optsz = *(u16*)(base + pe + 20);
    u8* sec = base + pe + 24 + optsz;
    for (int i = 0; i < nsec; i++, sec += 40) {
        if (sec[0]=='.' && sec[1]=='t' && sec[2]=='e' && sec[3]=='x' && sec[4]=='t') {
            g_textBeg = base + *(u32*)(sec + 12);
            g_textEnd = g_textBeg + *(u32*)(sec + 8);
        }
        if (sec[0]=='.' && sec[1]=='d' && sec[2]=='a' && sec[3]=='t' && sec[4]=='a') {
            g_dataBeg = base + *(u32*)(sec + 12);
            g_dataEnd = g_dataBeg + *(u32*)(sec + 8);
        }
    }
    if (!g_textBeg) { g_textBeg = base + 0x1000; g_textEnd = base + 0xA00000; }
}

// parse "8B 1D ? ? ? ?" into bytes/mask
static int ParsePat(const char* p, u8* bytes, u8* mask)
{
    int n = 0;
    while (*p) {
        if (*p == ' ') { p++; continue; }
        if (*p == '?') { bytes[n] = 0; mask[n] = 0; n++; p++; if (*p == '?') p++; continue; }
        auto hv = [](char c) { c = up(c); return (c >= '0' && c <= '9') ? c - '0' : c - 'A' + 10; };
        bytes[n] = (u8)(hv(p[0]) * 16 + hv(p[1])); mask[n] = 1; n++; p += 2;
    }
    return n;
}
// returns the idx-th match (0-based), or null
static u8* FindPattern(const char* pat, int idx = 0)
{
    u8 bytes[128], mask[128];
    int n = ParsePat(pat, bytes, mask);
    int found = 0;
    for (u8* p = g_textBeg; p + n <= g_textEnd; p++) {
        int i = 0;
        for (; i < n; i++) if (mask[i] && p[i] != bytes[i]) break;
        if (i == n) { if (found == idx) return p; found++; }
    }
    return 0;
}

// ---------------------------------------------------------------- natives
struct Vec4 { float x, y, z, w; };
struct NativeCtx {
    void* ret; u32 argc; void* args; u32 dataCount; void* orig[4]; Vec4 tmp[4];
    u32 stack[16];
    NativeCtx() { ret = stack; args = stack; argc = 0; dataCount = 0; for (int i = 0; i < 16; i++) stack[i] = 0; }
    void PushU(u32 v) { stack[argc++] = v; }
    void PushF(float f) { union { float f; u32 u; } c; c.f = f; stack[argc++] = c.u; }
    void PushP(const void* p) { stack[argc++] = (u32)p; }
};
typedef void (__cdecl *NativeFn)(NativeCtx*);

static u32**  g_ppNatives;     // &ms_pNatives
static u32*   g_pTableSize;    // &ms_dwNativeTableSize
static u8*    g_userPause;
static u8*    g_scriptPause;

static u32* FindNativeSlot(u32 hash)   // returns pointer to [hash, fn] pair
{
    u32* tbl = *g_ppNatives; u32 size = *g_pTableSize;
    if (!tbl || !size || !hash || size > 0x10000 || !Readable(tbl, size * 8)) return 0;
    u32 idx = hash % size, tmp = hash;
    u32 h = tbl[2 * idx];
    if (h != hash) {
        int guard = 0;
        while (h && guard++ < 100000) {
            tmp = (tmp >> 1) + 1;
            idx = (tmp + idx) % size;
            h = tbl[2 * idx];
            if (h == hash) break;
        }
    }
    if (h != hash) return 0;
    return &tbl[2 * idx];
}
typedef void* (__stdcall *GetNativeAddr_t)(u32);
static GetNativeAddr_t g_getNativeAddress;
static NativeFn GetNative(u32 hash)
{
    if (g_getNativeAddress) { NativeFn f = (NativeFn)g_getNativeAddress(hash); if (f) return f; }
    if (!g_ppNatives || !g_pTableSize) return 0;
    u32* s = FindNativeSlot(hash); return s ? (NativeFn)s[1] : 0;
}

enum : u32 {
    H_WAIT = 0x266716AC,
    H_SET_TIME_SCALE = 0x24D467CC,
    H_GET_PLAYER_ID = 0x62E319C6,
    H_CONVERT_INT_TO_PLAYERINDEX = 0x5996315E,
    H_GET_PLAYER_CHAR = 0x511454A9,
    H_IS_PLAYER_PLAYING = 0x8274BA4,
    H_IS_PLAYER_CONTROL_ON = 0x30CD2F1F,
    H_IS_CHAR_SHOOTING = 0x324D1594,
    H_IS_CHAR_IN_ANY_CAR = 0x71184DA3,
    H_GET_CURRENT_CHAR_WEAPON = 0x5AB8289F,
    H_IS_PLAYER_TARGETTING_ANYTHING = 0x665F6BB7,
    H_IS_PAUSE_MENU_ACTIVE = 0x6C4568A7,
    H_IS_SCREEN_FADED_OUT = 0x59EE3A11,
    H_IS_MINIGAME_IN_PROGRESS = 0x68F06A02,
    H_PRINT_STRING_WITH_LITERAL_STRING_NOW = 0xCA539D6,
};

static struct {
    NativeFn setTimeScale, getPlayerId, convertPlayer, getPlayerChar, isPlayerPlaying, isControlOn,
             isCharShooting, isCharInCar, getCurWeapon, isTargetting, isPauseMenu, isFadedOut, isMinigame, printNow;
} N;

static u32 Call0(NativeFn f) { if (!f) return 0; NativeCtx c; f(&c); return c.stack[0]; }
static u32 Call1(NativeFn f, u32 a) { if (!f) return 0; NativeCtx c; c.PushU(a); f(&c); return c.stack[0]; }

// ---------------------------------------------------------------- XInput (optional)
struct XINPUT_GAMEPAD { u16 wButtons; u8 bLeftTrigger; u8 bRightTrigger; short sThumbLX, sThumbLY, sThumbRX, sThumbRY; };
struct XINPUT_STATE { DWORD dwPacketNumber; XINPUT_GAMEPAD Gamepad; };
typedef DWORD (WINAPI *XInputGetState_t)(DWORD, XINPUT_STATE*);
static XInputGetState_t pXInputGetState;

// ---------------------------------------------------------------- bullet time logic
static NativeFn g_origWait;
static bool g_canPrint = false;
static bool  g_armed;
static float g_cur = 1.0f;      // currently applied scale
static bool  g_weOwnScale = false;
static long long g_qpf, g_lastQpc;
static float g_lingerLeft = 0.f;
static bool  g_prevToggle = false, g_prevPadToggle = false;
static volatile long g_inTick = 0;

static bool KeyDown(int vk) { return vk && (GetAsyncKeyState(vk) & 0x8000); }
static bool GameFocused()
{
    HWND w = GetForegroundWindow(); if (!w) return false;
    DWORD pid = 0; GetWindowThreadProcessId(w, &pid); return pid == GetCurrentProcessId();
}

static void ShowMsg(const char* text)
{
    if (!cfg.showMessages || !N.printNow || !g_canPrint) return;
    NativeCtx c; c.PushP("STRING"); c.PushP(text); c.PushU(1500); c.PushU(1);
    N.printNow(&c);
}

static void ApplyScale(float s)
{
    if (!N.setTimeScale) return;
    NativeCtx c; c.PushF(s); N.setTimeScale(&c);
}


static void Tick()
{
    long long now; QueryPerformanceCounter(&now);
    float dt = (float)(now - g_lastQpc) / (float)g_qpf;
    if (dt < 0.008f) return;                 // WAIT is called by many scripts per frame; run ~120Hz max
    g_lastQpc = now;
    if (dt > 0.25f) dt = 0.25f;

    if (g_userPause && *g_userPause) return;
    if (g_scriptPause && *g_scriptPause) return;

    bool focused = GameFocused();

    // --- toggle (keyboard / pad L3+R3)
    bool t = focused && KeyDown(cfg.toggleKey);
    XINPUT_STATE xs; bool pad = false;
    if (cfg.controller && pXInputGetState) { memset(&xs, 0, sizeof(xs)); pad = pXInputGetState(0, &xs) == 0; }
    bool pt = pad && focused && cfg.padMask && (xs.Gamepad.wButtons & cfg.padMask) == cfg.padMask;
    if ((t && !g_prevToggle) || (pt && !g_prevPadToggle)) {
        g_armed = !g_armed;
        ShowMsg(g_armed ? "Bullet time ~g~ON" : "Bullet time ~r~OFF");
        Log(g_armed ? "toggled ON" : "toggled OFF");
    }
    g_prevToggle = t; g_prevPadToggle = pt;

    // --- decide whether slow-mo is wanted
    bool want = false;
    if (focused && KeyDown(cfg.holdKey)) want = true;

    if (cfg.mode == 1 && g_armed && !want) {
        bool blocked = (N.isPauseMenu && Call0(N.isPauseMenu)) || (N.isFadedOut && Call0(N.isFadedOut)) ||
                       (N.isMinigame && Call0(N.isMinigame));
        if (!blocked && N.getPlayerId && N.convertPlayer) {
            u32 player = Call1(N.convertPlayer, Call0(N.getPlayerId));
            blocked = (N.isPlayerPlaying && !Call1(N.isPlayerPlaying, player)) ||   // dead / busted
                      (N.isControlOn && !Call1(N.isControlOn, player));             // cutscenes
        }
        want = !blocked;   // stays on until toggled off; pauses itself during cutscenes, fades, minigames
    }

    if (cfg.mode == 2 && g_armed && !want) {
        bool blocked = (N.isPauseMenu && Call0(N.isPauseMenu)) || (N.isFadedOut && Call0(N.isFadedOut)) ||
                       (N.isMinigame && Call0(N.isMinigame));
        if (!blocked && N.getPlayerId && N.convertPlayer && N.getPlayerChar) {
            u32 pid = Call0(N.getPlayerId);
            u32 player = Call1(N.convertPlayer, pid);
            bool ok = (!N.isPlayerPlaying || Call1(N.isPlayerPlaying, player)) &&
                      (!N.isControlOn || Call1(N.isControlOn, player));
            if (ok) {
                u32 ped = 0;
                { NativeCtx c; c.PushU(player); c.PushP(&ped); N.getPlayerChar(&c); }
                if (ped) {
                    bool inCar = N.isCharInCar && Call1(N.isCharInCar, ped);
                    u32 weapon = 0;
                    if (N.getCurWeapon) { NativeCtx c; c.PushU(ped); c.PushP(&weapon); N.getCurWeapon(&c); }
                    bool gunOK = !cfg.onlyWithGun || weapon >= 4;   // 0-3 = fists / melee
                    if (inCar) gunOK = true;                          // drive-by uses the car weapon slot
                    if (gunOK && (cfg.allowInVehicle || !inCar)) {
                        bool aiming = false, shooting = false;
                        if (cfg.onAim) {
                            if (focused && KeyDown(0x02)) aiming = true;                       // right mouse
                            if (pad && xs.Gamepad.bLeftTrigger > 40) aiming = true;           // LT
                            if (N.isTargetting && Call1(N.isTargetting, player)) aiming = true;
                        }
                        if (cfg.onShoot) {
                            if (N.isCharShooting && Call1(N.isCharShooting, ped)) shooting = true;
                            if (!inCar && focused && KeyDown(0x01) && aiming) shooting = true;
                        }
                        want = aiming || shooting;
                    }
                }
            }
        }
    }

    if (cfg.mode == 1) g_lingerLeft = 0.f;
    else if (want) g_lingerLeft = cfg.linger;
    else if (g_lingerLeft > 0.f) { g_lingerLeft -= dt; if (g_lingerLeft > 0.f) want = true; }

    // --- ramp
    float target = want ? cfg.scale : 1.0f;
    if (!want && !g_weOwnScale) return;      // never fight a mission's own slow-mo
    float ramp = want ? cfg.rampIn : cfg.rampOut;
    float step = ramp > 0.001f ? (1.0f - cfg.scale) * dt / ramp : 1.0f;
    if (g_cur < target) { g_cur += step; if (g_cur > target) g_cur = target; }
    else if (g_cur > target) { g_cur -= step; if (g_cur < target) g_cur = target; }

    ApplyScale(g_cur);
    g_weOwnScale = !(g_cur >= 1.0f && !want);
}

static volatile DWORD g_lastHookTick = 0;
static volatile long g_hookSeen = 0;
static void __cdecl WaitHook(NativeCtx* ctx)
{
    g_origWait(ctx);
    g_lastHookTick = GetTickCount();
    if (!g_hookSeen) g_hookSeen = 1;
    if (__atomic_exchange_n(&g_inTick, 1, __ATOMIC_SEQ_CST) == 0) { g_canPrint = true; Tick(); __atomic_store_n(&g_inTick, 0, __ATOMIC_SEQ_CST); }
}

// fallback driver: used whenever the script hook isn't firing (e.g. scripts cached the handler)
static DWORD WINAPI FallbackThread(void*)
{
    bool announced = false;
    for (;;) {
        Sleep(8);
        if (GetTickCount() - g_lastHookTick < 500) continue;
        if (!announced) { Log(g_hookSeen ? "script hook idle, timer driving" : "script hook not firing yet, timer driving"); announced = true; }
        if (__atomic_exchange_n(&g_inTick, 1, __ATOMIC_SEQ_CST) == 0) { g_canPrint = false; Tick(); __atomic_store_n(&g_inTick, 0, __ATOMIC_SEQ_CST); }
    }
}

// ---------------------------------------------------------------- init thread
static u8* FindFirst(const char* a, const char* b, int idx = 0) { u8* p = FindPattern(a, idx); return p ? p : (b ? FindPattern(b, idx) : 0); }

static DWORD WINAPI InitThread(void*)
{
    // wait for the executable to be unpacked/decrypted, then locate script engine globals
    u8* pSize = 0; u8* pTbl = 0;
    for (int tries = 0; tries < 600 && !(pSize && pTbl); tries++) {
        Sleep(500);
        if (!pSize) pSize = FindFirst("8B 35 ? ? ? ? 85 F6 75 06 33 C0 5E C2 04 00 53 57 8B 7C 24 10", "8B 3D ? ? ? ? 85 FF 75 04 33 C0 5F C3");
        if (!pTbl)  pTbl  = FindFirst("8B 1D ? ? ? ? 8B CF 8B 04 D3 3B C7 74 19 8D 64 24 00 85 C0", "8B 1D ? ? ? ? 8B CE 8B 04 D3 3B C6 74 17 85 C0");
    }
    if (!pSize || !pTbl) { Log("ERROR: script engine patterns not found - unsupported game version"); return 0; }
    g_pTableSize = *(u32**)(pSize + 2);
    g_ppNatives  = *(u32***)(pTbl + 2);
    LogHex("native table size var: ", (u32)g_pTableSize);
    LogHex("native table ptr var:  ", (u32)g_ppNatives);

    u8* p = FindPattern("0F B6 0D ? ? ? ? 0F B6 C0 0B C1");
    if (p) { g_userPause = *(u8**)(p + 3); g_scriptPause = *(u8**)(p + 15); }
    else if ((p = FindPattern("0F B6 0D ? ? ? ? 0F B6 15 ? ? ? ? 33 C0 0B C1"))) { g_userPause = *(u8**)(p + 3); g_scriptPause = *(u8**)(p + 10); }
    LogHex("user pause flag: ", (u32)g_userPause);

    // Complete Edition: the game's own lookup function is authoritative (FusionFix uses the 2nd match)
    u8* gnaCand[2] = { FindPattern("56 8B 35 ? ? ? ? 85 F6 75 06", 1), FindPattern("56 8B 35 ? ? ? ? 85 F6 75 06", 0) };
    LogHex("lookup fn #2: ", (u32)gnaCand[0]);
    LogHex("lookup fn #1: ", (u32)gnaCand[1]);
    u8* gna = 0;

    // wait for natives to be registered (try each lookup function, then the raw table)
    NativeFn waitFn = 0;
    for (int tries = 0; tries < 2400 && !waitFn; tries++) {
        for (int c = 0; c < 2 && !waitFn; c++) {
            if (!gnaCand[c]) continue;
            g_getNativeAddress = (GetNativeAddr_t)gnaCand[c];
            waitFn = (NativeFn)g_getNativeAddress(H_WAIT);
            if (waitFn) gna = gnaCand[c];
        }
        if (!waitFn) { g_getNativeAddress = 0; waitFn = GetNative(H_WAIT); }
        if (!waitFn) {
            if (tries % 40 == 0) { LogHex("waiting for natives... table size = ", g_pTableSize ? *g_pTableSize : 0); }
            Sleep(250);
        }
    }
    if (gna) { g_getNativeAddress = (GetNativeAddr_t)gna; LogHex("using lookup fn: ", (u32)gna); }
    else Log("using raw table lookup");
    if (!waitFn) { Log("ERROR: WAIT native not found"); return 0; }
    LogHex("WAIT handler: ", (u32)waitFn);

    // locate the table slot(s) holding WAIT's handler so we can redirect it
    u32* slots[8]; int nslots = 0;
    if (gna) {
        // every imm32 in the lookup function that points at a global -> candidate table pointer/size
        for (int i = 0; i < 120 && !nslots; i++) {
            u32 a = *(u32*)(gna + i);
            if (a < (u32)g_dataBeg || a + 8 > (u32)g_dataEnd) continue;
            u32* cand[2] = { (u32*)a, (u32*)(a - 4) };
            for (int c = 0; c < 2 && !nslots; c++) {
                u32* tbl = *(u32**)cand[c];
                u32 size = (c == 0) ? *(u32*)(a + 4) : *(u32*)a;
                if ((u32)tbl < 0x10000 || size == 0 || size > 0x10000 || !Readable(tbl, size * 8)) continue;
                for (u32 k = 0; k < size && nslots < 8; k++) if (tbl[2*k+1] == (u32)waitFn) slots[nslots++] = &tbl[2*k+1];
                if (nslots) { LogHex("native table: ", (u32)tbl); LogHex("native table size: ", size); }
            }
        }
    }
    if (!nslots) { u32* s = FindNativeSlot(H_WAIT); if (s && s[1] == (u32)waitFn) slots[nslots++] = &s[1]; }
    if (!nslots) {
        // brute force: scan the whole .data section for the handler pointer next to a plausible hash
        for (u32* p = (u32*)g_dataBeg; p + 1 < (u32*)g_dataEnd && nslots < 8; p++) if (p[1] == (u32)waitFn && p[0] == H_WAIT) slots[nslots++] = &p[1];
    }
    if (!nslots) Log("warning: could not locate WAIT slot - using timer only");

    N.setTimeScale   = GetNative(H_SET_TIME_SCALE);
    N.getPlayerId    = GetNative(H_GET_PLAYER_ID);
    N.convertPlayer  = GetNative(H_CONVERT_INT_TO_PLAYERINDEX);
    N.getPlayerChar  = GetNative(H_GET_PLAYER_CHAR);
    N.isPlayerPlaying= GetNative(H_IS_PLAYER_PLAYING);
    N.isControlOn    = GetNative(H_IS_PLAYER_CONTROL_ON);
    N.isCharShooting = GetNative(H_IS_CHAR_SHOOTING);
    N.isCharInCar    = GetNative(H_IS_CHAR_IN_ANY_CAR);
    N.getCurWeapon   = GetNative(H_GET_CURRENT_CHAR_WEAPON);
    N.isTargetting   = GetNative(H_IS_PLAYER_TARGETTING_ANYTHING);
    N.isPauseMenu    = GetNative(H_IS_PAUSE_MENU_ACTIVE);
    N.isFadedOut     = GetNative(H_IS_SCREEN_FADED_OUT);
    N.isMinigame     = GetNative(H_IS_MINIGAME_IN_PROGRESS);
    N.printNow       = GetNative(H_PRINT_STRING_WITH_LITERAL_STRING_NOW);
    LogHex("SET_TIME_SCALE: ", (u32)N.setTimeScale);
    LogHex("GET_PLAYER_CHAR: ", (u32)N.getPlayerChar);
    if (!N.setTimeScale) { Log("ERROR: SET_TIME_SCALE native not found"); return 0; }

    HMODULE x = LoadLibraryA("xinput1_4.dll"); if (!x) x = LoadLibraryA("xinput1_3.dll"); if (!x) x = LoadLibraryA("xinput9_1_0.dll");
    if (x) pXInputGetState = (XInputGetState_t)GetProcAddress(x, "XInputGetState");

    QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_lastQpc);
    g_armed = cfg.startEnabled;

    g_origWait = waitFn;
    for (int i = 0; i < nslots; i++) {
        DWORD old; VirtualProtect(slots[i], 4, 0x04 /*PAGE_READWRITE*/, &old);
        __atomic_store_n(slots[i], (u32)&WaitHook, __ATOMIC_SEQ_CST);
        LogHex("hooked WAIT slot: ", (u32)slots[i]);
    }
    Log("Bullet time ready.");
    Sleep(3000);
    if (!g_hookSeen) Log("note: WAIT hook has not fired in 3s");
    HANDLE ft = CreateThread(0, 0, FallbackThread, 0, 0, 0); if (ft) CloseHandle(ft);
    return 0;
}

extern "C" BOOL WINAPI DllMain(HMODULE hMod, DWORD reason, void*)
{
    if (reason == 1) {
        DisableThreadLibraryCalls(hMod);
        GetModuleFileNameA(hMod, g_ini, 512);
        int n = slen(g_ini); while (n > 0 && g_ini[n-1] != '.') n--;
        g_ini[n] = 0; scpy(g_log, g_ini); scat(g_ini, "ini"); scat(g_log, "log");
        g_logFile = CreateFileA(g_log, 0x40000000 /*GENERIC_WRITE*/, 1, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);
        Log("GTA IV Bullet Time v1.3");
        LoadConfig();
        InitTextRange();
        HANDLE t = CreateThread(0, 0, InitThread, 0, 0, 0);
        if (t) CloseHandle(t);
    }
    return 1;
}
