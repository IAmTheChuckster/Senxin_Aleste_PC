/*
 * apm_x86.dll replacement for Senxin Aleste (Sega ALLS / APM3) on a normal PC.
 *
 * Exports only what senxin_aleste_apm3.exe imports. Online, Aime and ALL.Net
 * services report "not available", the game runs on free play, and input comes
 * from XInput pads, generic USB pads and the keyboard, all set in senxin_shim.ini
 * (written next to the exe on first run).
 *
 * Built without the Windows SDK or a C runtime, so the few Win32 functions used
 * are declared here (see build.ps1).
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef unsigned short wchar;
typedef void *HANDLE;
#define API __declspec(dllimport) __stdcall
#define EXPORT __declspec(dllexport)
#define STD __stdcall

HANDLE API GetModuleHandleW(const wchar *);
u32 API GetModuleFileNameW(HANDLE, wchar *, u32);
int API VirtualProtect(void *, u32, u32, u32 *);
HANDLE API LoadLibraryA(const char *);
__declspec(dllimport) void *__stdcall GetProcAddress(HANDLE, const char *);
int API CreateDirectoryW(const wchar *, void *);
u32 API GetFileAttributesA(const char *);
void API ExitProcess(u32);
int API WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
int API QueryPerformanceCounter(u32 *);
int API QueryPerformanceFrequency(u32 *);
void API Sleep(u32);
u32 API timeBeginPeriod(u32);
u32 API joyGetPosEx(u32, void *);
u32 API GetPrivateProfileStringA(const char *, const char *, const char *, char *, u32, const char *);
u32 API GetModuleFileNameA(HANDLE, char *, u32);
HANDLE API CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
int API ReadFile(HANDLE, void *, u32, u32 *, void *);
int API WriteFile(HANDLE, const void *, u32, u32 *, void *);
int API CloseHandle(HANDLE);
u32 API GetCurrentProcessId(void);
__declspec(dllimport) const char *__stdcall GetCommandLineA(void);
int API CreateProcessA(const char *, char *, void *, void *, int, u32, void *, const char *, void *, void *);
u32 API GetEnvironmentVariableA(const char *, char *, u32);
u32 API GetTickCount(void);
short API GetAsyncKeyState(int);
HANDLE API GetForegroundWindow(void);
u32 API GetWindowThreadProcessId(HANDLE, u32 *);
__declspec(dllimport) int __stdcall AdjustWindowRectEx(void *, u32, int, u32);
long API GetWindowLongA(HANDLE, int);
long API SetWindowLongA(HANDLE, int, long);
long API CallWindowProcA(long, HANDLE, u32, u32, long);
int API SetWindowPos(HANDLE, HANDLE, int, int, int, int, u32);
int API GetMonitorInfoA(HANDLE, void *);
int API SetProcessDPIAware(void);
int __cdecl wsprintfA(char *, const char *, ...);

#define INVALID ((HANDLE)-1)

static wchar g_root_w[600];  /* game folder, with trailing backslash */
static char g_root_a[600];
static wchar g_user_w[600];  /* game folder + userdata */
static int g_debug;

/* clang emits memset calls for zero initialisers; there is no C runtime */
void *memset(void *d, int c, unsigned int n)
{
    volatile u8 *p = d;
    while (n--) *p++ = (u8)c;
    return d;
}

/* ---- small helpers ------------------------------------------------------ */

static void append_a(char *d, const char *s) { while (*d) d++; while ((*d++ = *s++)) {} }
static void append_w(wchar *d, const char *s) { while (*d) d++; while ((*d++ = (u8)*s++)) {} }
static int equal_a(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }

static void log_line(const char *text)
{
    char path[640] = {0}, line[600];
    HANDLE f;
    u32 n;
    if (!g_debug) return;
    append_a(path, g_root_a);
    append_a(path, "senxin_shim.log");
    f = CreateFileA(path, 4 /* append */, 3, 0, 4 /* OPEN_ALWAYS */, 0x80, 0);
    if (f == INVALID) return;
    n = wsprintfA(line, "%u %s\r\n", GetTickCount(), text);
    WriteFile(f, line, n, &n, 0);
    CloseHandle(f);
}

/* log each API the first time the game calls it */
#define TRACE() do { static int seen; if (!seen) { seen = 1; log_line(__func__); } } while (0)

/* ---- keep every file the game writes inside the game folder ------------- */

static int STD hooked_SHGetSpecialFolderPathW(HANDLE owner, wchar *out, int csidl, int create)
{
    int i = 0;
    (void)owner; (void)csidl; (void)create;
    CreateDirectoryW(g_user_w, 0);
    do out[i] = g_user_w[i]; while (g_user_w[i++]);
    log_line("SHGetSpecialFolderPathW redirected to userdata");
    return 1;
}

static void *hook_exe_import(const char *dll_func, void *replacement)
{
    u8 *base = (u8 *)GetModuleHandleW(0);
    u8 *nt = base + *(u32 *)(base + 0x3C);
    u32 *desc = (u32 *)(base + *(u32 *)(nt + 24 + 96 + 8));
    for (; desc[3]; desc += 5) {
        u32 *names = (u32 *)(base + (desc[0] ? desc[0] : desc[4]));
        void **iat = (void **)(base + desc[4]);
        for (; *names; names++, iat++) {
            u32 old;
            void *was;
            if (*names & 0x80000000UL) continue;
            if (!equal_a((char *)base + *names + 2, dll_func)) continue;
            was = *iat;
            VirtualProtect(iat, 4, 0x04, &old);
            *iat = replacement;
            VirtualProtect(iat, 4, old, &old);
            return was;
        }
    }
    return 0;
}

static void load_settings(void);
enum { MODE_WINDOW, MODE_BORDERLESS, MODE_EXCLUSIVE };
static int g_border, g_playzone, g_mode, g_rotation, g_window_scale, g_monitor, g_frame_rate;
static int g_scanlines, g_scan_strength, g_scan_spacing, g_scan_thickness, g_scan_direction;
static int g_free_play = 1, g_force_test, g_credits;
static int g_smoothing;
static int g_gadgets, g_playing;
static int g_staged; /* the stage clock has restarted since this run began */
static void *g_bar, *g_bar_copy; /* the game's enemy health bar, read back */
static int g_fairies; /* bit n: stage n+1's fairy has been picked up this run */
static u32 g_now; /* bit n = APM input n held this frame */
static void *(__stdcall *real_create9)(unsigned long);
static void *__stdcall hooked_Direct3DCreate9(unsigned long);

/* With no card service the game writes "Aime play is not available" across the
   bottom of the screen. Empty that one line in the loaded image; the exe on disk
   is left alone. Skipped if the text is not where this version of the game has
   it. */
static void hide_aime_notice(void)
{
    u8 *text = (u8 *)GetModuleHandleW(0) + 0x26748c;
    u32 old;
    if (text[0] != 0xE3 || text[1] != 0x81 || text[2] != 0x9F) return; /* UTF-8 "ta" */
    VirtualProtect(text, 1, 0x04, &old);
    text[0] = 0;
    VirtualProtect(text, 1, old, &old);
}

/* The fairy's own collision code (game 1.02.00) marks it as picked up with one
   instruction, mov dword ptr [esi+29Ch], 3. That becomes a call to a stub that
   does the same and leaves a note for the next frame. */
#define FAIRY_PICKUP_RVA 0x7D3F6
#define STAGE_RVA        0xAC32DC /* 1 to 5 */
volatile u8 g_fairy_hit __asm__("g_fairy_hit");

__attribute__((naked, used)) static void fairy_stub(void)
{
    __asm__("movl $3, 0x29c(%esi)\n\t"
            "movb $1, g_fairy_hit\n\t"
            "ret");
}

static void hook_fairy_pickup(void)
{
    static const u8 expected[10] = {0xC7, 0x86, 0x9C, 0x02, 0, 0, 3, 0, 0, 0};
    u8 *code = (u8 *)GetModuleHandleW(0) + FAIRY_PICKUP_RVA;
    u32 old, offset;
    int i;
    for (i = 0; i < 10; i++) if (code[i] != expected[i]) return; /* another version */
    VirtualProtect(code, 10, 0x40, &old);
    offset = (u32)fairy_stub - (u32)(code + 5);
    code[0] = 0xE8; /* call */
    for (i = 0; i < 4; i++) code[1 + i] = (u8)(offset >> 8 * i);
    for (i = 5; i < 10; i++) code[i] = 0x90; /* nop */
    VirtualProtect(code, 10, old, &old);
}

static void hook_panel_bar(void);

int STD DllMain(HANDLE self, u32 reason, void *reserved)
{
    char env[8];
    int i, cut = 0;
    (void)self; (void)reserved;
    if (reason != 1) return 1;
    GetModuleFileNameW(0, g_root_w, 500);
    for (i = 0; g_root_w[i]; i++) if (g_root_w[i] == '\\') cut = i + 1;
    g_root_w[cut] = 0;
    GetModuleFileNameA(0, g_root_a, 500);
    for (i = 0, cut = 0; g_root_a[i]; i++) if (g_root_a[i] == '\\') cut = i + 1;
    g_root_a[cut] = 0;
    for (i = 0; (g_user_w[i] = g_root_w[i]); i++) {}
    append_w(g_user_w, "userdata");
    g_debug = GetEnvironmentVariableA("SENXIN_DEBUG", env, sizeof env) != 0;
    hook_exe_import("SHGetSpecialFolderPathW", (void *)hooked_SHGetSpecialFolderPathW);
    hide_aime_notice();
    hook_fairy_pickup();
    hook_panel_bar();
    load_settings();
    SetProcessDPIAware(); /* real pixel sizes on scaled desktops */
    real_create9 = (void *(STD *)(u32))hook_exe_import("Direct3DCreate9", (void *)hooked_Direct3DCreate9);
    log_line("shim loaded");
    return 1;
}

/* ---- settings ----------------------------------------------------------- */

#define IDS 16

/* arcade controls the shim drives, and the APM input id of each (found by
   pressing them one at a time in the running game). Cabinet buttons 1-8 are
   ids 7-14; the game's Key Config decides what each one does */
enum { UP, DOWN, LEFT, RIGHT, B1, B2, B3, B4, B5, B6, B7, B8, START, SERVICE, TEST, COIN, MENU, ACTIONS };

static const struct {
    const char *name, *pad, *joy, *key;
    int id;
} g_action[ACTIONS] = {
    {"Up",      0,       0,    "26", 2},
    {"Down",    0,       0,    "28", 3},
    {"Left",    0,       0,    "25", 4},
    {"Right",   0,       0,    "27", 5},
    {"Button1", "X", "1", "5A", 7},
    {"Button2", "Y", "2", "58", 8},
    {"Button3", "RB", "3", "43", 9},
    {"Button4", "LB", "5", "41", 10},
    {"Button5", "A", "4", "56", 11},
    {"Button6", "B", "6", "53", 12},
    {"Button7", "RT", "7", "44", 13},
    {"Button8", "BACK", "8", "46", 14},
    {"Start",   "START", "10", "31", 6},
    {"Service", "RS", "0", "70", 1},
    {"Test",    "LS", "0", "71", 0},
    {"Coin",    "LT", "9", "35", -1}, /* not an input of the cabinet's: adds a credit */
    {"ConsoleMode", 0,    "0", "72", -1}, /* nor this: opens the game's main menu */
};

static const char DEFAULT_INI[] =
"; senxin_shim settings. Delete this file to restore defaults.\r\n"
"\r\n"
"[Video]\r\n"
"; 1 = window, 0 = fullscreen\r\n"
"Windowed=0\r\n"
"\r\n"
"; with Windowed=1: 1 = window with a title bar and border, 0 = the picture alone\r\n"
"Border=0\r\n"
"\r\n"
"; with Windowed=0: 1 = exclusive fullscreen (60 Hz), 0 = borderless window over the monitor with the\r\n"
"; picture at its own shape (black bars if the monitor's shape differs)\r\n"
"Exclusive=1\r\n"
"\r\n"
"; 1 = show only the playzone (the upright middle of the picture, without the side panels), zoomed to\r\n"
"; fill the screen at its own shape. For a monitor turned on its side, set TateMode too. The wide\r\n"
"; Aime and start screens are shrunk to fit whole\r\n"
"PlayzoneOnly=1\r\n"
"\r\n"
"; TateMode: 1 = turn the picture for a monitor turned on its side (270 degrees),\r\n"
"; 0 = not turned\r\n"
"TateMode=1\r\n"
"\r\n"
"; 1 = show the gadgets in the black bars round the playzone during a game: the joystick\r\n"
"; and buttons, gauges, change item clock, fairies, leader figure and logo. 0 = none of them.\r\n"
"; They need the bars of PlayzoneOnly: above and below in TateMode, else at the sides\r\n"
"Gadgets=1\r\n"
"\r\n"
"; window size multiplier for windowed mode (1 = 1920x1080; decimals are fine). A window too big for\r\n"
"; the monitor is shrunk to fit\r\n"
"WindowScale=1\r\n"
"\r\n"
"; which monitor to use, fullscreen or windowed: 1 = primary, 2 = the next one, ...\r\n"
"; (numbered in Direct3D adapter order; the monitors found are listed in senxin_shim.log)\r\n"
"Monitor=2\r\n"
"\r\n"
"; frame limiter, windowed and fullscreen, 0 = off. The game is made for 60\r\n"
"FrameRate=60\r\n"
"\r\n"
"; 1 = smooth the stretched picture, 0 = plain sharp pixels\r\n"
"Smoothing=0\r\n"
"\r\n"
"; scanlines: dark lines drawn over the playzone just before it is shown\r\n"
"Scanlines=1\r\n"
"\r\n"
"; how dark the lines are, 0-100\r\n"
"ScanlineStrength=50\r\n"
"\r\n"
"; one line every this many pixels of the game's own 1920x1080 frame; decimals are fine. The result\r\n"
"; is rounded to whole screen pixels so the lines are even. The game also has its own scanlines\r\n"
"; (DISP_SCANLINE in config.txt): turn those off when using these\r\n"
"ScanlineSpacing=2.5\r\n"
"\r\n"
"; how many of those pixels are dark in each line: more than 0 and less than the spacing\r\n"
"ScanlineThickness=1.2\r\n"
"\r\n"
"; 0 = lines run along the rows of the screen, 1 = along its columns\r\n"
"ScanlineDirection=0\r\n"
"\r\n"
"[Pad]\r\n"
"; XInput (Xbox-style) pad, the first one connected.\r\n"
"; Values: A B X Y LB RB LT RT BACK START LS RS (empty = unused)\r\n"
"; d-pad and left stick always move\r\n"
"; Button1-8 are the cabinet's buttons. As the game comes: 1 = shot, 2 = power up,\r\n"
"; 3 = rapid shot, 5 = blow. Its Key Config screen can move these to any button\r\n"
"Button1=X\r\n"
"Button2=Y\r\n"
"Button3=RB\r\n"
"Button4=LB\r\n"
"Button5=A\r\n"
"Button6=B\r\n"
"Button7=RT\r\n"
"Button8=BACK\r\n"
"\r\n"
"Start=START\r\n"
"Coin=LT\r\n"
"; ConsoleMode = open the main menu from the title screens (empty = no button)\r\n"
"ConsoleMode=\r\n"
"\r\n"
"Service=RS\r\n"
"Test=LS\r\n"
"\r\n"
"; left stick dead zone, 0-32767\r\n"
"DeadZone=12000\r\n"
"\r\n"
"[Joystick]\r\n"
"; generic USB pads (WinMM). Button numbers start at 1, 0 = unused.\r\n"
"; Set Enabled=0 if an Xbox pad gets double input.\r\n"
"Enabled=0\r\n"
"\r\n"
"Button1=1\r\n"
"Button2=2\r\n"
"Button3=3\r\n"
"Button4=5\r\n"
"Button5=4\r\n"
"Button6=6\r\n"
"Button7=7\r\n"
"Button8=8\r\n"
"Start=10\r\n"
"Coin=9\r\n"
"ConsoleMode=0\r\n"
"Service=0\r\n"
"Test=0\r\n"
"\r\n"
"[Keyboard]\r\n"
"; virtual-key codes in hex. Default: arrows, Z X C A V S D F = Button1-8,\r\n"
"; 1 = start, 5 = coin, F1 = service, F2 = test\r\n"
"Up=26\r\n"
"Down=28\r\n"
"Left=25\r\n"
"Right=27\r\n"
"\r\n"
"Button1=5A\r\n"
"Button2=58\r\n"
"Button3=43\r\n"
"Button4=41\r\n"
"Button5=56\r\n"
"Button6=53\r\n"
"Button7=44\r\n"
"Button8=46\r\n"
"\r\n"
"; Quit = exit the game at once (default Esc)\r\n"
"Quit=1B\r\n"
"\r\n"
"Start=31\r\n"
"Coin=35\r\n"
"; F3 = open the main menu from the title screens\r\n"
"ConsoleMode=72\r\n"
"\r\n"
"Service=70\r\n"
"Test=71\r\n"
"\r\n"
"[Game]\r\n"
"; 1 = free play (just press Start), 0 = insert coins first\r\n"
"FreePlay=0\r\n"
"\r\n"
"[Debug]\r\n"
"; 1 = write senxin_shim.log (monitors, display setup, frame rate). Off by default.\r\n"
"Log=0\r\n"
"\r\n"
"; 1 = open the test menu at start\r\n"
"ForceTest=0\r\n";

static char g_ini[640];
static u32 g_pad_mask[ACTIONS];
static int g_joy_button[ACTIONS], g_vk[ACTIONS];
static int g_quit_vk, g_dead, g_joy;

static int number(const char *s, int base)
{
    int v = 0;
    for (; *s; s++) {
        int d = *s >= '0' && *s <= '9' ? *s - '0'
              : (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 'a' + 10 : 99;
        if (d >= base) break;
        v = v * base + d;
    }
    return v;
}

static void ini_get(const char *section, const char *key, const char *fallback, char *out)
{
    GetPrivateProfileStringA(section, key, fallback ? fallback : "", out, 32, g_ini);
}

static int ini_int(const char *section, const char *key, const char *fallback, int base)
{
    char v[32];
    ini_get(section, key, fallback, v);
    return number(v, base);
}

/* "3.375" -> 3375 */
static int ini_milli(const char *section, const char *key, const char *fallback)
{
    char v[32];
    const char *s = v;
    int value, unit = 100;
    ini_get(section, key, fallback, v);
    value = number(s, 10) * 1000;
    while (*s >= '0' && *s <= '9') s++;
    if (*s == '.')
        for (s++; *s >= '0' && *s <= '9' && unit; s++, unit /= 10) value += (*s - '0') * unit;
    return value;
}

static void write_default_ini(void)
{
    HANDLE f = CreateFileA(g_ini, 0x40000000UL, 0, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
    u32 n;
    if (f == INVALID) return;
    WriteFile(f, DEFAULT_INI, sizeof DEFAULT_INI - 1, &n, 0);
    CloseHandle(f);
}

/* An ini from an earlier version of the shim: write the current one and put the
   values that were set back into it, so new settings arrive with their notes. */
static void upgrade_ini(void)
{
    static struct { char section[12], key[20], value[32]; } kept[80];
    char section[12] = {0};
    const char *line = DEFAULT_INI;
    int count = 0, i;
    while (*line) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        if (*line == '[') {
            for (i = 0; i < 11 && line[1 + i] != ']'; i++) section[i] = line[1 + i];
            section[i] = 0;
        } else if (*line != ';' && *line != '\r' && count < 80) {
            char key[20] = {0};
            for (i = 0; i < 19 && line[i] != '=' && line + i < end; i++) key[i] = line[i];
            ini_get(section, key, "\1", kept[count].value);
            if (kept[count].value[0] != '\1') {
                kept[count].section[0] = kept[count].key[0] = 0;
                append_a(kept[count].section, section);
                append_a(kept[count].key, key);
                count++;
            }
        }
        line = *end ? end + 1 : end;
    }
    write_default_ini();
    for (i = 0; i < count; i++)
        WritePrivateProfileStringA(kept[i].section, kept[i].key, kept[i].value, g_ini);
}

/* XInput button name -> bit; triggers are bits 16 and 17 */
static u32 pad_bit(const char *name)
{
    static const struct { const char *n; u32 bit; } map[] = {
        {"START", 0x10}, {"BACK", 0x20}, {"LS", 0x40}, {"RS", 0x80}, {"LB", 0x100}, {"RB", 0x200},
        {"A", 0x1000}, {"B", 0x2000}, {"X", 0x4000}, {"Y", 0x8000}, {"LT", 0x10000}, {"RT", 0x20000},
    };
    char up[8];
    int i;
    for (i = 0; i < 7 && name[i] && name[i] != ' ' && name[i] != ';'; i++)
        up[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i];
    up[i] = 0;
    for (i = 0; i < (int)(sizeof map / sizeof *map); i++)
        if (equal_a(up, map[i].n)) return map[i].bit;
    return 0;
}

static void load_settings(void)
{
    int i;
    char v[32];
    append_a(g_ini, g_root_a);
    append_a(g_ini, "senxin_shim.ini");
    if (GetFileAttributesA(g_ini) == 0xFFFFFFFFUL) write_default_ini();
    ini_get("Video", "Gadgets", "", v); /* the newest setting */
    if (!v[0]) {
        /* what TateMode and Gadgets replace */
        static const char *const old[8] = {"Inputs", "Carriers", "PowerUp", "EnemyHealth",
                                           "Ships", "Fairies", "Leader", "Logo"};
        char rotation[32], was[32];
        int k, listed = 0, on = 0;
        ini_get("Video", "Rotation", "", rotation);
        for (k = 0; k < 8; k++) {
            ini_get("Gadgets", old[k], "", was);
            if (was[0]) listed = 1, on |= was[0] != '0';
        }
        upgrade_ini();
        if (rotation[0])
            WritePrivateProfileStringA("Video", "TateMode", rotation[0] == '0' ? "0" : "1", g_ini);
        if (listed)
            WritePrivateProfileStringA("Video", "Gadgets", on ? "1" : "0", g_ini);
    }

    g_mode = ini_int("Video", "Windowed", "1", 10) ? MODE_WINDOW
           : ini_int("Video", "Exclusive", "1", 10) ? MODE_EXCLUSIVE : MODE_BORDERLESS;
    g_rotation = ini_int("Video", "TateMode", "0", 10) ? 270 : 0;
    g_border = ini_int("Video", "Border", "0", 10) != 0;
    g_playzone = ini_int("Video", "PlayzoneOnly", "0", 10) != 0;
    g_window_scale = ini_milli("Video", "WindowScale", "1");
    if (g_window_scale <= 0 || g_window_scale > 8000) g_window_scale = 1000;
    g_monitor = ini_int("Video", "Monitor", "1", 10);
    g_frame_rate = ini_int("Video", "FrameRate", "60", 10);
    g_smoothing = ini_int("Video", "Smoothing", "0", 10) != 0;
    g_scanlines = ini_int("Video", "Scanlines", "0", 10);
    g_scan_strength = ini_int("Video", "ScanlineStrength", "50", 10);
    if (g_scan_strength > 100) g_scan_strength = 100;
    g_scan_spacing = ini_milli("Video", "ScanlineSpacing", "3.375");
    g_scan_thickness = ini_milli("Video", "ScanlineThickness", "1.5");
    g_scan_direction = ini_int("Video", "ScanlineDirection", "0", 10);

    for (i = 0; i < ACTIONS; i++) {
        ini_get("Pad", g_action[i].name, g_action[i].pad, v);
        g_pad_mask[i] = pad_bit(v);
        g_joy_button[i] = ini_int("Joystick", g_action[i].name, g_action[i].joy, 10);
        g_vk[i] = ini_int("Keyboard", g_action[i].name, g_action[i].key, 16);
    }
    /* directions on pads are fixed */
    g_pad_mask[UP] = 1, g_pad_mask[DOWN] = 2, g_pad_mask[LEFT] = 4, g_pad_mask[RIGHT] = 8;
    g_quit_vk = ini_int("Keyboard", "Quit", "1B", 16);
    g_dead = ini_int("Pad", "DeadZone", "12000", 10);
    g_joy = ini_int("Joystick", "Enabled", "1", 10);
    g_gadgets = ini_int("Video", "Gadgets", "1", 10) != 0;
    g_free_play = ini_int("Game", "FreePlay", "1", 10) != 0;
    g_force_test = ini_int("Debug", "ForceTest", "0", 10) != 0;
    if (ini_int("Debug", "Log", "0", 10)) g_debug = 1;
}

/* ---- video: window, borderless or exclusive fullscreen ------------------ */

typedef struct {
    u32 width, height, format, count, ms_type, ms_quality, swap;
    HANDLE window;
    int windowed, depth;
    u32 depth_format, flags, refresh, interval;
} Present;
typedef struct { int left, top, right, bottom; } Rect;
typedef struct { u32 size; Rect screen, work; u32 flags; } MonitorInfo;

/* Direct3D 9 is used through its method tables; no SDK headers */
#define M0(o, i)                   ((long (STD *)(void *))(*(void ***)(o))[i])(o)
#define M1(o, i, a)                ((long (STD *)(void *, u32))(*(void ***)(o))[i])(o, (u32)(a))
#define M2(o, i, a, b)             ((long (STD *)(void *, u32, u32))(*(void ***)(o))[i])(o, (u32)(a), (u32)(b))
#define M3(o, i, a, b, c)          ((long (STD *)(void *, u32, u32, u32))(*(void ***)(o))[i])(o, (u32)(a), (u32)(b), (u32)(c))
#define M4(o, i, a, b, c, d)       ((long (STD *)(void *, u32, u32, u32, u32))(*(void ***)(o))[i])(o, (u32)(a), (u32)(b), (u32)(c), (u32)(d))
#define M5(o, i, a, b, c, d, e)    ((long (STD *)(void *, u32, u32, u32, u32, u32))(*(void ***)(o))[i])(o, (u32)(a), (u32)(b), (u32)(c), (u32)(d), (u32)(e))
#define M6(o, i, a, b, c, d, e, f) ((long (STD *)(void *, u32, u32, u32, u32, u32, u32))(*(void ***)(o))[i])(o, (u32)(a), (u32)(b), (u32)(c), (u32)(d), (u32)(e), (u32)(f))
#define RELEASE(p) do { if (p) M0(p, 2); p = 0; } while (0)

int _fltused = 1; /* float code without the C runtime */

static long (STD *real_create_device)(void *, u32, u32, HANDLE, u32, Present *, void **);
static long (STD *real_reset)(void *, Present *);
static long (STD *real_present)(void *, const Rect *, const Rect *, HANDLE, const void *);

static HANDLE g_window;
static u32 g_width, g_height;   /* the game's own frame */
static int g_out_w, g_out_h;    /* what reaches the screen */
static Rect g_screen, g_work;   /* the chosen monitor */
static void *g_copy, *g_copy_surface, *g_chain, *g_state;

/* Frame limiter: the game advances one step per frame, so more than 60 frames a
   second makes it run fast. Only the low half of the performance counter is
   used; differences stay right when it wraps. */
static void pace(void)
{
    static u32 next, frames, since;
    u32 freq[2], now[2], period;
    QueryPerformanceFrequency(freq);
    QueryPerformanceCounter(now);
    if (g_frame_rate > 0) {
        period = freq[0] / (u32)g_frame_rate;
        /* first frame, or far behind after a stall: start counting from here */
        if (!next || (long)(now[0] - next) > (long)(period * 4)) next = now[0];
        while ((long)(next - now[0]) > 0) {
            if (next - now[0] > freq[0] / 500) Sleep(1);
            QueryPerformanceCounter(now);
        }
        next += period;
    }
    if (g_debug) { /* log the measured rate every 5 seconds */
        frames++;
        if (!since) since = now[0], frames = 0;
        else if (now[0] - since >= freq[0] * 5) {
            char text[64];
            u32 tenths = frames * 100 / ((now[0] - since) / (freq[0] / 10));
            wsprintfA(text, "frame rate %u.%u", tenths / 10, tenths % 10);
            log_line(text);
            since = now[0], frames = 0;
        }
    }
}

/* ---- the last step before the screen: turn, fit and scanlines ----------- */

typedef struct { float x, y, z, rhw; u32 color; float u, v; } Vertex;
static Vertex g_lines[2400 * 6];

static void quad(Vertex *v, float l, float t, float r, float b, u32 color, const float *uv)
{
    static const int order[6] = {0, 1, 2, 2, 1, 3}; /* TL TR BL, BL TR BR */
    int i;
    for (i = 0; i < 6; i++) {
        int c = order[i];
        v[i].x = (c & 1 ? r : l) - 0.5f;
        v[i].y = (c & 2 ? b : t) - 0.5f;
        v[i].z = 0, v[i].rhw = 1, v[i].color = color;
        v[i].u = uv ? uv[c * 2] : 0;
        v[i].v = uv ? uv[c * 2 + 1] : 0;
    }
}

static int scanline_quads(float width, float height, float scale)
{
    float spacing = g_scan_spacing / 1000.0f * scale, dark = g_scan_thickness / 1000.0f * scale;
    float length = g_scan_direction ? width : height;
    u32 color = (u32)(g_scan_strength * 255 / 100) << 24;
    int n = 0;
    float at;
    /* whole screen pixels only: a fraction makes some lines wider than others */
    spacing = (float)(int)(spacing + 0.5f);
    dark = (float)(int)(dark + 0.5f);
    if (spacing < 2) spacing = 2;
    if (dark < 1 && g_scan_thickness > 0) dark = 1;
    if (dark > spacing - 1) dark = spacing - 1;
    if (spacing < 1 || dark <= 0) return 0;
    for (at = spacing - dark; at < length && n < 2400; at += spacing, n++) {
        if (g_scan_direction) quad(g_lines + n * 6, at, 0, at + dark, height, color, 0);
        else quad(g_lines + n * 6, 0, at, width, at + dark, color, 0);
    }
    return n;
}

/* the playzone is this much of the middle of the game's 1920x1080 frame */
#define PLAYZONE_W 672
#define PLAYZONE_H 864
static int g_wide; /* this screen spills out of the playzone: show all of it */
static u32 shown_width(void)  { return g_playzone && !g_wide ? PLAYZONE_W : g_width; }
static u32 shown_height(void) { return g_playzone && !g_wide ? PLAYZONE_H : g_height; }

static void *g_probe, *g_probe_copy; /* a few pixels read back each frame */
#define PROBES 6

/* The game keeps the strips beside the playzone black, except on the cabinet's
   own dialogs (Aime, "starting the game"), which are far wider. Read a few
   pixels there; all of them lit means such a screen is up. */
static void look_for_wide_screen(void *device, void *back)
{
    static int count;
    struct { int pitch; u32 *bits; } locked;
    int i, lit = 0, wide;
    if (!g_probe)
        ((long (STD *)(void *, u32, u32, u32, u32, u32, u32, void **, HANDLE *))
            (*(void ***)device)[28 /* CreateRenderTarget */])
            (device, PROBES, 1, 22, 0, 0, 0, &g_probe, 0);
    if (!g_probe_copy)
        ((long (STD *)(void *, u32, u32, u32, u32, void **, HANDLE *))
            (*(void ***)device)[36 /* CreateOffscreenPlainSurface */])
            (device, PROBES, 1, 22, 2 /* system memory */, &g_probe_copy, 0);
    if (!g_probe || !g_probe_copy) return;
    for (i = 0; i < PROBES; i++) {
        /* 18 pixels outside either side, at three heights */
        int x = i & 1 ? (int)(g_width + PLAYZONE_W) / 2 + 17 : (int)(g_width - PLAYZONE_W) / 2 - 19;
        int y = (int)g_height * (2 + i / 2 * 3) / 12;
        Rect from = {x, y, x + 1, y + 1}, to = {i, 0, i + 1, 1};
        M5(device, 34 /* StretchRect */, back, &from, g_probe, &to, 1 /* point */);
    }
    if (M2(device, 32 /* GetRenderTargetData */, g_probe, g_probe_copy) < 0) return;
    if (M3(g_probe_copy, 13 /* LockRect */, &locked, 0, 0x10) < 0) return;
    for (i = 0; i < PROBES; i++) {
        u32 c = locked.bits[i];
        if ((c & 255) + (c >> 8 & 255) + (c >> 16 & 255) > 45) lit++;
    }
    M0(g_probe_copy, 14 /* UnlockRect */);
    wide = lit == PROBES;
    /* two frames in a row before changing, so a flash does not resize anything */
    if (wide == g_wide) count = 0;
    else if (++count >= 2) {
        g_wide = wide, count = 0;
        log_line(wide ? "wide screen: showing all of it" : "back to the playzone");
    }
}


static void release_output(void)
{
    RELEASE(g_probe);
    RELEASE(g_probe_copy);
    RELEASE(g_bar);
    RELEASE(g_bar_copy);
    RELEASE(g_copy_surface);
    RELEASE(g_copy);
    RELEASE(g_chain);
    RELEASE(g_state);
}

/* a window that needs turning, black bars or scanlines at its own size gets its
   own swap chain; exclusive fullscreen only ever draws on the back buffer */
static int own_chain(void)
{
    return g_mode != MODE_EXCLUSIVE &&
           (g_mode == MODE_BORDERLESS || g_playzone || g_rotation || g_scanlines);
}

/* the frame is redrawn from a copy of itself; exclusive fullscreen does that on
   its own back buffer */
static int needs_copy(void)
{
    return own_chain() || (g_mode == MODE_EXCLUSIVE && (g_playzone || g_rotation));
}

static void create_output(void *device)
{
    Present pp = {0};
    if (!g_state) M2(device, 59 /* CreateStateBlock */, 1, &g_state);
    if (own_chain() && !g_chain) {
        pp.width = g_out_w, pp.height = g_out_h, pp.format = 22, pp.count = 1;
        pp.swap = 1 /* discard */, pp.window = g_window, pp.windowed = 1;
        pp.interval = 0x80000000UL;
        M2(device, 13 /* CreateAdditionalSwapChain */, &pp, &g_chain);
    }
    if (needs_copy() && !g_copy) {
        ((long (STD *)(void *, u32, u32, u32, u32, u32, u32, void **, HANDLE *))
            (*(void ***)device)[23 /* CreateTexture, as a render target */])
            (device, g_width, g_height, 1, 1, 22, 0, &g_copy, 0);
        if (g_copy) M2(g_copy, 18 /* GetSurfaceLevel */, 0, &g_copy_surface);
    }
}

/* ---- gadgets: the tutorial's joystick and buttons, under the playzone ----- */

static void *g_art[6], *g_art_device;
static u32 g_tint = 0xFFFFFFFFUL; /* sprites are multiplied by this */

/* the sprite sheets are the player's own game files, read when first needed */
static int load_art(void *device)
{
    typedef long (STD *Create)(void *, const char *, u32, u32, u32, u32, u32, u32,
                               u32, u32, u32, void *, void *, void **);
    static Create create;
    static int looked;
    int i;
    if (!looked) {
        HANDLE d3dx = LoadLibraryA("d3dx9_43.dll");
        if (d3dx) create = (Create)(int)GetProcAddress(d3dx, "D3DXCreateTextureFromFileExA");
        looked = 1;
    }
    if (g_art_device != device) g_art[0] = g_art[1] = g_art[2] = g_art[3] = g_art[4] = g_art[5] = 0, g_art_device = device;
    for (i = 0; i < 6 && create; i++) {
        static const char *const sheet[6] = {"boot_0.png", "boot_1.png", "enemy_0.png", "modeselect_1.png",
                                            "fighter_0.png", "modeselect_0.png"};
        static int failed[6];
        char path[700];
        path[0] = 0;
        append_a(path, g_root_a);
        append_a(path, "windata\\resource\\graphic\\");
        append_a(path, sheet[i]);
        if (g_art[i] || failed[i]) continue;
        /* own size, one level, A8R8G8B8, managed (survives Reset), no filtering */
        if (create(device, path, (u32)-2, (u32)-2, 1, 0, 21, 1, 1, 1, 0, 0, 0, &g_art[i]) < 0) {
            g_art[i] = 0, failed[i] = 1;
            log_line("gadgets: could not load a sprite sheet");
        }
    }
    return g_art[0] && g_art[1] && g_art[2];
}

typedef struct { u16 sheet, x, y, w, h; } Sprite;

/* joystick frames, [up, level, down][left, middle, right] */
static const Sprite g_stick[3][3] = {
    {{1, 621, 493, 45, 53}, {0, 2006, 1974, 40, 56}, {1, 1981, 329, 46, 53}},
    {{1, 570, 491, 48, 51}, {0, 2006, 1914, 40, 54}, {1, 311, 443, 48, 51}},
    {{1, 517, 492, 49, 43}, {1, 474, 493, 40, 46}, {1, 246, 472, 49, 43}},
};
/* red, green, blue, yellow (the ships' colours): released, then pressed */
static const Sprite g_button[4][2] = {
    {{0, 1857, 1711, 24, 15}, {0, 1985, 1694, 24, 13}},
    {{0, 1161, 1867, 24, 15}, {0, 2009, 1870, 24, 13}},
    {{0, 221, 1755, 24, 15}, {0, 221, 1774, 24, 13}},
    {{0, 937, 1831, 24, 15}, {0, 1161, 1850, 24, 13}},
};

/* Draws a sprite as the player sees it: x and y are on the screen as viewed,
   which is turned by the same quarter turns as the picture. */
/* Upright, the bars are at the sides. The gadgets are then laid out as they are
   on a turned monitor, on a narrower screen of their own, and moved into place:
   g_ox, g_oy move what is drawn; g_side is the right edge for the figure and the middle of
   the left bar for the logo (0 when turned) and g_side_h the screen's height, for the figure and the logo. */
static int g_ox, g_oy, g_side, g_side_h, g_spread; /* g_spread: drawing the upright side bars */

static void sprite(void *device, const Sprite *s, int x, int y, float zoom,
                   int turn, int width, int height)
{
    static const int order[6] = {0, 1, 2, 2, 1, 3}; /* TL TR BL, BL TR BR */
    Vertex v[6];
    int i;
    for (i = 0; i < 6; i++) {
        int c = order[i];
        int px = g_ox + x + (c & 1 ? (int)(s->w * zoom) : 0), py = g_oy + y + (c & 2 ? (int)(s->h * zoom) : 0);
        int sx = turn == 0 ? px : turn == 1 ? py : turn == 2 ? width - px : width - py;
        int sy = turn == 0 ? py : turn == 1 ? height - px : turn == 2 ? height - py : px;
        v[i].x = sx - 0.5f, v[i].y = sy - 0.5f;
        v[i].z = 0, v[i].rhw = 1, v[i].color = g_tint;
        v[i].u = (s->x + (c & 1 ? s->w : 0)) / 2048.0f;
        v[i].v = (s->y + (c & 2 ? s->h : 0)) / 2048.0f;
    }
    M2(device, 65 /* SetTexture */, 0, g_art[s->sheet]);
    M4(device, 83 /* DrawPrimitiveUP */, 4, 2, v, sizeof(Vertex));
}

/* picture_height is that of the game picture as viewed, centred on the screen */
static void draw_gadgets(void *device, int turn, int width, int height, int picture_height)
{
    /* input ids of cabinet buttons 1, 2, 3 and 5: shot, power up, rapid, blow */
    static const int ids[4] = {7, 8, 9, 11};
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int top = (tall + picture_height) / 2, bar = tall - top;
    int zoom = bar / 58, left, up, dx, dy, i, x, y;
    const Sprite *stick;
    if (zoom > wide / 172) zoom = wide / 172;
    if (zoom < 1 || !load_art(device)) return;
    /* turned: the joystick at the left with the buttons next to it, leaving the
       right to the logo; upright: spread across the side bar */
    left = g_spread ? (wide - 171 * zoom) / 2 : 12 * zoom;
    up = top + bar - (g_spread ? 57 : 61) * zoom; /* low, to leave the logo its room */

    M3(device, 67 /* SetTextureStageState */, 0, 5 /* ALPHAARG1 = texture */, 2);
    M2(device, 57 /* SetRenderState */, 27 /* alpha blending */, 1);
    M3(device, 69 /* SetSamplerState */, 0, 5 /* magnify */, 1 /* point */);
    M3(device, 69, 0, 6 /* shrink */, 1);

    dx = (g_now >> 5 & 1) - (int)(g_now >> 4 & 1); /* right - left */
    dy = (g_now >> 3 & 1) - (int)(g_now >> 2 & 1); /* down - up */
    stick = &g_stick[dy + 1][dx + 1];
    /* every frame stands on the same base, which sits at its foot */
    x = dx < 0 ? 40 - stick->w : 0;
    y = (g_spread ? 54 : 56) - stick->h;
    sprite(device, stick, left + x * zoom, up + y * zoom, zoom, turn, width, height);
    for (i = 0; i < 4; i++) {
        const Sprite *b = &g_button[i][g_now >> ids[i] & 1];
        sprite(device, b, left + ((g_spread ? 57 : 41) + 30 * i) * zoom, up + (56 - b->h) * zoom,
               zoom, turn, width, height);
    }

    M2(device, 57, 27, 0);
    M3(device, 67, 0, 5, 0);
}

/* ---- gadgets: how full the two item carriers are ------------------------- */

/* Two gauges in the game (1.02.00): the character change item and the bomb
   item are dropped, and the gauge emptied, when one reaches CARRIER_FULL. */
#define CHANGE_CARRIER_RVA 0xC3621C
#define BOMB_CARRIER_RVA   0xC361D8
#define CARRIER_FULL       18000

/* The stage's clock (game 1.02.00), against which its timeline brings everything
   in. STAGE_FULL is the time of each stage's boss WARNING in that timeline. */
#define CLOCK_RVA          0xAC32D4
static const int STAGE_FULL[5] = {5753, 7180, 11977, 15300, 21300};

static int ship_rows(int turn, int width, int height, int picture_height,
                     int *zoom, int *left, int *top);

HANDLE API CreateCompatibleDC(HANDLE);
HANDLE API CreateDIBSection(HANDLE, const void *, u32, void **, HANDLE, u32);
HANDLE API CreateFontA(int, int, int, int, int, u32, u32, u32, u32, u32, u32, u32, u32, const char *);
HANDLE API SelectObject(HANDLE, HANDLE);
int API SetTextColor(HANDLE, u32);
int API SetBkMode(HANDLE, int);
int API TextOutA(HANDLE, int, int, const char *, int);
int API GetTextExtentPoint32A(HANDLE, const char *, int, int *);
int API DeleteObject(HANDLE);
int API DeleteDC(HANDLE);

#define FONT_W 1024 /* 16 columns by 6 rows of the printable characters */
#define FONT_H 512
static void *g_font, *g_font_device;
static int g_font_size, g_advance[96];

/* a sheet of letters drawn by Windows, white with the shape in the alpha */
static int load_font(void *device, int size)
{
    u32 header[10] = {40, FONT_W, (u32)-FONT_H, 0x00200001};
    struct { int pitch; u8 *bits; } locked;
    void *pixels = 0;
    HANDLE dc, bitmap, font, old_bitmap, old_font;
    int i, x, y;
    if (g_font_device != device) g_font = 0, g_font_device = device, g_font_size = 0;
    if (g_font && g_font_size == size) return 1;
    if (size > 60) return 0;
    RELEASE(g_font);
    dc = CreateCompatibleDC(0);
    bitmap = CreateDIBSection(dc, header, 0, &pixels, 0, 0);
    font = CreateFontA(-size, 0, 0, 0, 700 /* bold */, 0, 0, 0, 1, 0, 0, 4 /* antialiased */, 0, "Calibri");
    if (dc && bitmap && font && pixels) {
        old_bitmap = SelectObject(dc, bitmap);
        old_font = SelectObject(dc, font);
        SetTextColor(dc, 0xFFFFFF);
        SetBkMode(dc, 1 /* transparent */);
        for (i = 0; i < 95; i++) {
            char c = (char)(32 + i);
            int extent[2] = {0, 0};
            GetTextExtentPoint32A(dc, &c, 1, extent);
            g_advance[i] = extent[0];
            TextOutA(dc, (i % 16) * 64, (i / 16) * 80, &c, 1);
        }
        ((long (STD *)(void *, u32, u32, u32, u32, u32, u32, void **, HANDLE *))
            (*(void ***)device)[23 /* CreateTexture, managed */])
            (device, FONT_W, FONT_H, 1, 0, 21, 1, &g_font, 0);
        if (g_font && M4(g_font, 19 /* LockRect */, 0, &locked, 0, 0) >= 0) {
            for (y = 0; y < FONT_H; y++) {
                const u32 *from = (const u32 *)pixels + y * FONT_W;
                u32 *to = (u32 *)(locked.bits + y * locked.pitch);
                for (x = 0; x < FONT_W; x++) to[x] = (from[x] & 0xFF) << 24 | 0xFFFFFF;
            }
            M1(g_font, 20 /* UnlockRect */, 0);
        }
        SelectObject(dc, old_font);
        SelectObject(dc, old_bitmap);
    }
    if (font) DeleteObject(font);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    g_font_size = size;
    return g_font != 0;
}

/* a rectangle as the player sees it, shaded from its left colour to its right */
static void turned_quad(void *device, int x0, int y0, int x1, int y1, u32 left, u32 right,
                        const int *texel, int turn, int width, int height)
{
    static const int order[6] = {0, 1, 2, 2, 1, 3}; /* TL TR BL, BL TR BR */
    Vertex v[6];
    int i;
    for (i = 0; i < 6; i++) {
        int c = order[i];
        int px = g_ox + (c & 1 ? x1 : x0), py = g_oy + (c & 2 ? y1 : y0);
        int sx = turn == 0 ? px : turn == 1 ? py : turn == 2 ? width - px : width - py;
        int sy = turn == 0 ? py : turn == 1 ? height - px : turn == 2 ? height - py : px;
        v[i].x = sx - 0.5f, v[i].y = sy - 0.5f;
        v[i].z = 0, v[i].rhw = 1, v[i].color = c & 1 ? right : left;
        v[i].u = texel ? (texel[0] + (c & 1 ? x1 - x0 : 0)) / (float)FONT_W : 0;
        v[i].v = texel ? (texel[1] + (c & 2 ? y1 - y0 : 0)) / (float)FONT_H : 0;
    }
    M4(device, 83 /* DrawPrimitiveUP */, 4, 2, v, sizeof(Vertex));
}

static int text_width(const char *s)
{
    int w = 0;
    while (*s) w += g_advance[*s++ - 32];
    return w;
}

static void text(void *device, const char *s, int x, int y, u32 colour, int turn, int width, int height)
{
    M2(device, 65 /* SetTexture */, 0, g_font);
    M3(device, 67, 0, 2 /* COLORARG1 = vertex colour; the sheet gives the shape */, 0);
    M3(device, 67, 0, 5 /* ALPHAARG1 = texture */, 2);
    for (; *s; s++) { /* a line is taller than the letter size: keep the tails */
        int i = *s - 32, texel[2];
        texel[0] = (i % 16) * 64, texel[1] = (i / 16) * 80;
        turned_quad(device, x, y, x + g_advance[i], y + g_font_size * 5 / 4, colour, colour,
                    texel, turn, width, height);
        x += g_advance[i];
    }
}

static void flat(void *device, int x0, int y0, int x1, int y1, u32 left, u32 right,
                 int turn, int width, int height)
{
    M2(device, 65, 0, 0);
    M3(device, 67, 0, 2 /* COLORARG1 = vertex colour */, 0);
    M3(device, 67, 0, 5 /* ALPHAARG1 = vertex colour */, 0);
    turned_quad(device, x0, y0, x1, y1, left, right, 0, turn, width, height);
}

/* red at empty, through yellow, to green at full; t is in thousandths */
static u32 gauge_colour(int t)
{
    int red = t < 500 ? 230 : 230 * (1000 - t) / 500;
    int green = t < 500 ? 30 + 180 * t / 500 : 210;
    return 0xFF000000UL | (u32)red << 16 | (u32)green << 8 | 30;
}

/* The player's numbers in the running game (1.02.00), or 0 between games. */
#define PLAYER_RVA    0x526F38
#define ENERGY        0x1FC    /* the power up gauge, 0 to 10000 */
#define BLOW_WAIT     0x900    /* frames until blow can be used again */
#define BLOW_FULL     300      /* what using it sets that to */
#define SHIP_REFILL   0x264    /* four of them, TYPE-A first; 100000 is full */

static const u8 *player(void)
{
    const u8 *p = *(const u8 *const volatile *)((const u8 *)GetModuleHandleW(0) + PLAYER_RVA);
    return p ? *(const u8 *const volatile *)(p + 0x50) : 0;
}

/* The game shows the health of the big enemy being fought in a bar down the
   right edge of the playzone. It is read from the frame: orange is what is left,
   dark red what is gone. */
#define HP_X     1293
#define HP_TOP   114
#define HP_ROWS  795
static int g_hp = -1;     /* thousandths, or -1 with nothing to show */
static u32 g_hp_seen;

static int near(u32 pixel, int r, int g, int b)
{
    int dr = (int)(pixel >> 16 & 255) - r, dg = (int)(pixel >> 8 & 255) - g,
        db = (int)(pixel & 255) - b;
    return dr > -14 && dr < 14 && dg > -14 && dg < 14 && db > -14 && db < 14;
}

static void read_enemy_health(void *device, void *back)
{
    static int recent[10], count;
    struct { int pitch; u8 *bits; } locked;
    Rect from = {HP_X, HP_TOP, HP_X + 1, HP_TOP + HP_ROWS};
    int y, top = -1, gap = 0, empty = 0, value = -1, i;
    if (g_width != 1920 || g_height != 1080) return;
    if (!g_bar)
        ((long (STD *)(void *, u32, u32, u32, u32, u32, u32, void **, HANDLE *))
            (*(void ***)device)[28 /* CreateRenderTarget */])
            (device, 1, HP_ROWS, 22, 0, 0, 0, &g_bar, 0);
    if (!g_bar_copy)
        ((long (STD *)(void *, u32, u32, u32, u32, void **, HANDLE *))
            (*(void ***)device)[36 /* CreateOffscreenPlainSurface */])
            (device, 1, HP_ROWS, 22, 2 /* system memory */, &g_bar_copy, 0);
    if (!g_bar || !g_bar_copy) return;
    M5(device, 34 /* StretchRect */, back, &from, g_bar, 0, 1 /* point */);
    if (M2(device, 32 /* GetRenderTargetData */, g_bar, g_bar_copy) < 0) return;
    if (M3(g_bar_copy, 13 /* LockRect */, &locked, 0, 0x10) < 0) return;
    /* Up from the foot to the top of the orange. The lines between a boss's
       parts are a few pixels; shots crossing the bar are less than 54. The
       empty part above is see-through, so it is not looked at. */
    for (y = HP_ROWS - 1; y >= 0 && gap <= 54; y--) {
        if (near(*(const u32 *)(locked.bits + y * locked.pitch), 255, 163, 0)) top = y, gap = 0;
        else gap++;
    }
    for (y = HP_ROWS - 60; y < HP_ROWS; y++)
        empty += near(*(const u32 *)(locked.bits + y * locked.pitch), 75, 13, 17);
    M0(g_bar_copy, 14 /* UnlockRect */);
    if (top >= 0) value = (HP_ROWS - top) * 1000 / HP_ROWS;
    else if (empty > 54) value = 0;
    /* a shake or a flash moves or tints the bar: keep the last reading then,
       and drop it once the bar has been away for longer than those last */
    if (value < 0) {
        if (GetTickCount() - g_hp_seen > 3000) g_hp = -1, count = 0;
        return;
    }
    /* the highest of the last few, so a shot across the bar does not show */
    if (g_hp < 0) count = 0;
    recent[count++ % 10] = value;
    for (i = 0; i < 10 && i < count; i++) if (recent[i] > value) value = recent[i];
    g_hp = value;
    g_hp_seen = GetTickCount();
}

/* at the top left of the black bar above the picture */
static void draw_carriers(void *device, int turn, int width, int height, int picture_height)
{
    static const char *const label[6] = {"CHARACTER CHANGE", "BOMB", "POWER UP", "BLOW SYSTEM",
                                         "ENEMY HEALTH", "STAGE PROGRESS"};
    static const u32 rva[2] = {CHANGE_CARRIER_RVA, BOMB_CARRIER_RVA};
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int top = (tall - picture_height) / 2, size = wide / 34;
    int margin, bar_x, bar_w, bar_h, line, i, row = 0;
    int first = 0, last = 0;
    const u8 *game = (const u8 *)GetModuleHandleW(0), *me = player();
    if (size < 10 || top < size * 31 / 4 || !load_font(device, size)) return;
    margin = g_spread ? size / 2 : size / 5;
    bar_x = margin + text_width(label[0]) + size / 2, bar_w = wide * 21 / 100;
    bar_h = size * 9 / 10;
    line = size > 24 ? 2 : 1;
    /* turned: the six rows use the whole bar, level with the ship panels */
    if (turn & 1) {
        first = 5 + bar_h / 2;
        last = top - 5 - bar_h / 2;
    }

    M2(device, 57 /* SetRenderState */, 27 /* alpha blending */, 1);
    M3(device, 69 /* SetSamplerState */, 0, 5 /* magnify */, 1 /* point */);
    M3(device, 69, 0, 6 /* shrink */, 1);
    for (i = 0; i < 6; i++) {
        int value, full, y, by, t, fill, half = bar_w / 2;
        char number[16];
        if (i < 2) {
            value = *(const volatile int *)(game + rva[i]), full = CARRIER_FULL;
        } else if (i == 2) {
            value = me ? *(const volatile int *)(me + ENERGY) : 0, full = 10000;
        } else if (i == 3) { /* full when it can be used; empty until stage 1 is running */
            value = me && g_staged ? BLOW_FULL - *(const volatile int *)(me + BLOW_WAIT) : 0, full = BLOW_FULL;
        } else if (i == 4) {
            value = g_hp < 0 ? 0 : g_hp, full = 1000;
        } else {
            int stage = *(const volatile int *)(game + STAGE_RVA);
            value = 0, full = 1;
            if (stage >= 1 && stage <= 5) {
                full = STAGE_FULL[stage - 1];
                value = *(const volatile int *)(game + CLOCK_RVA);
                /* before the stage restarts it, the clock holds an old reading */
                if (value < 10) g_staged = 1;
                value = !g_staged || value < 0 ? 0 : value > full ? full : value;
            }
        }
        y = last ? first + row++ * (last - first) / 5 - size * 63 / 100
                 : margin / 2 + row++ * size * 5 / 4;
        by = y + size * 63 / 100 - bar_h / 2; /* level with the capitals */
        if (value < 0 || value > full) continue;
        t = value * 1000 / full;
        fill = bar_w * t / 1000;
        flat(device, bar_x - line, by - line, bar_x + bar_w + line, by + bar_h + line,
             0xFFA02828UL, 0xFFA02828UL, turn, width, height);
        flat(device, bar_x, by, bar_x + bar_w, by + bar_h, 0xFF000000UL, 0xFF000000UL,
             turn, width, height);
        if (fill)
            flat(device, bar_x, by, bar_x + (fill < half ? fill : half), by + bar_h,
                 gauge_colour(0), gauge_colour(t < 500 ? t : 500), turn, width, height);
        if (fill > half)
            flat(device, bar_x + half, by, bar_x + fill, by + bar_h,
                 gauge_colour(500), gauge_colour(t), turn, width, height);
        /* a ruler over the empty and filled parts alike: a line at each quarter,
           small marks every 2.5% along the foot and a longer one halfway between */
        for (t = 1; t < 40; t++) {
            int x = bar_x + bar_w * t / 40;
            int mark = t % 10 == 0 ? bar_h : t % 5 == 0 ? bar_h * 2 / 5 : bar_h / 5;
            flat(device, x, by + bar_h - mark, x + (t % 10 == 0 ? line : 1), by + bar_h,
                 0x80FFFFFFUL, 0x80FFFFFFUL, turn, width, height);
        }
        t = value * 1000 / full;
        wsprintfA(number, "%d.%d%%", t / 10, t % 10);
        /* right justified, up against the bars */
        text(device, label[i], margin + text_width(label[0]) - text_width(label[i]), y, 0xFFFFFFFFUL, turn, width, height);
        /* in the middle of the bar, with a shadow so it reads over any part of the fill */
        if (i == 4 && g_hp < 0) continue; /* no big enemy */
        t = bar_x + (bar_w - text_width(number)) / 2;
        text(device, number, t + line, y + line, 0xFF000000UL, turn, width, height);
        text(device, number, t, y, 0xFFFFFFFFUL, turn, width, height);
    }
    M2(device, 57, 27, 0);
}

/* ---- gadgets: the five hidden fairies, under the gauges ------------------ */

/* one a stage, in stage order */
static const Sprite g_fairy[5] = {
    {2, 1465, 273, 26, 30}, {2, 201, 277, 26, 30}, {2, 1193, 277, 26, 30},
    {2, 369, 289, 26, 30}, {2, 1141, 289, 26, 30},
};

static void draw_fairies(void *device, int turn, int width, int height, int picture_height)
{
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int size = wide / 34;
    int under = size / 4 + 6 * size * 5 / 4; /* below the six gauges */
    int foot = (tall + picture_height) / 2, i;
    /* turned, in step with the joystick and buttons: their pixels per art pixel */
    int step = (tall - foot) / 58 < wide / 172 ? (tall - foot) / 58 : wide / 172;
    float zoom = g_spread ? (float)(5 * wide / 1080) : step * 2 / 3.0f;
    if (zoom < 1 || !load_art(device)) return;
    M3(device, 67 /* SetTextureStageState */, 0, 4 /* ALPHAOP = */, 4 /* modulate */);
    M3(device, 67, 0, 5 /* ALPHAARG1 = texture */, 2);
    M3(device, 67, 0, 6 /* ALPHAARG2 = vertex colour */, 0);
    M2(device, 57 /* SetRenderState */, 27 /* alpha blending */, 1);
    M3(device, 69 /* SetSamplerState */, 0, 5 /* magnify */, 1 /* point */);
    M3(device, 69, 0, 6 /* shrink */, 1);
    for (i = 0; i < 5; i++) {
        g_tint = g_fairies >> i & 1 ? 0xFFFFFFFFUL : 0x50FFFFFFUL;
        if (g_spread) { /* three, then two between them, across a bar half the unit wide */
            int big = (int)zoom, gap = (wide / 2 - 3 * 26 * big) / 4, across = 26 * big + gap;
            sprite(device, &g_fairy[i], gap + i % 3 * across + i / 3 * (across / 2),
                   under + i / 3 * 31 * big, zoom, turn, width, height);
        } else {
            sprite(device, &g_fairy[i], (64 + 19 * i) * step, foot + 6 * step, zoom, turn, width, height);
        }
    }
    g_tint = 0xFFFFFFFFUL;
    M2(device, 57, 27, 0);
    M3(device, 67, 0, 4, 2 /* back to the first argument alone */);
    M3(device, 67, 0, 5, 0);
}

/* a pickup noted by the stub belongs to the stage being played */
static void collect_fairy(void)
{
    int stage;
    char line[64];
    if (!g_fairy_hit) return;
    g_fairy_hit = 0;
    stage = *(const volatile int *)((const u8 *)GetModuleHandleW(0) + STAGE_RVA);
    if (!g_playing || stage < 1 || stage > 5) return;
    g_fairies |= 1 << (stage - 1);
    wsprintfA(line, "fairy picked up in stage %d", stage);
    log_line(line);
}

/* ---- gadgets: the four ships' status, above the picture ------------------ */

/* Drawn from the game's own sprite sheets and player data, by the rule the
   game's panel uses: below full a ship shows its refill bar; full, it is
   ACTIVE if it is the one being flown and READY otherwise. */
#define SHIP_CURRENT  0x1E8    /* in the player data: 0 to 3, TYPE-A first */
#define SHIP_FULL     100000
#define LEADER_RVA    0xACB034 /* 0 to 3 */

#define FIGURE_W 156  /* the widest figure, on a picture 1080 across */

/* the game's logo, large, at the right of the black bar under the picture and
   above the buttons */
static void draw_logo(void *device, int turn, int width, int height, int picture_height)
{
    static const Sprite logo = {3, 619, 76, 190, 96};
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int top = (tall + picture_height) / 2, bar = tall - top;
    int stick = bar / 58, room;
    float zoom = wide / 540.0f;
    if (stick > wide / 186) stick = wide / 186;
    room = bar - 16 * stick - 4; /* down to the buttons' tops */
    if (zoom > room / (float)logo.h) zoom = room / (float)logo.h;
    if (g_side) zoom = wide / 432.0f;
    if (zoom < 0.25f || !load_art(device) || !g_art[3]) return;
    M3(device, 67 /* SetTextureStageState */, 0, 5 /* ALPHAARG1 = texture */, 2);
    M2(device, 57 /* SetRenderState */, 27 /* alpha blending */, 1);
    M3(device, 69 /* SetSamplerState */, 0, 5 /* magnify */, 1 /* point */);
    M3(device, 69, 0, 6 /* shrink */, 1);
    sprite(device, &logo,
           g_side ? g_side - (int)(logo.w * zoom) / 2 : wide - (int)(logo.w * zoom) - 2,
           g_side ? wide / 45 : top + (bar - (int)(logo.h * zoom)) / 2, /* middle of the bar */
           zoom, turn, width, height);
    M2(device, 57, 27, 0);
    M3(device, 67, 0, 5, 0);
}

/* where the rows go, as the player sees it, and the screen pixels per art pixel */
static int ship_rows(int turn, int width, int height, int picture_height,
                     int *zoom, int *left, int *top)
{
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int bar = (tall - picture_height) / 2;
    int z = (picture_height * 3 + 432) / 864; /* as large as in the game, to the nearest whole pixel */
    if (z > bar / 48) z = bar / 48;
    if (z < 1) return 0;
    *zoom = z;
    *left = wide - (FIGURE_W * wide / 1080 + 4) - 78 * z;
    *top = (bar - 45 * z) / 2;
    return 1;
}


/* the standing figure of whoever is being flown, in the top right corner, cut
   off where it would reach the picture. In the order of the ships, TYPE-A first. */
/* ---- gadgets: the change item's A, B, C and D ---------------------------- */

/* The game keeps its objects in one list. A change item is an "ITEM" of type
   10 holding the ship it would bring in and the frames until it moves on. */
#define TASK_END_RVA  0x5272C4
#define TASK_ITEM     0x4954454DUL
#define ITEM_TYPE     0x1E8
#define ITEM_CHANGE   10
#define ITEM_LETTER   0x2B0    /* 0 to 3, A first */
#define ITEM_LEFT     0x1BC    /* frames to the next letter */
#define ITEM_WAIT     180

static int change_item(int *letter, int *left)
{
    /* the tasks are one chain in order of priority: this marks the end of the
       items', and they are walked backwards from it */
    const u8 *end = (const u8 *)GetModuleHandleW(0) + TASK_END_RVA;
    const u8 *task = *(const u8 *const volatile *)(end + 0x0C);
    int n;
    for (n = 0; task && n < 4000; n++, task = *(const u8 *const volatile *)(task + 0x0C)) {
        const u8 *item;
        if (*(const volatile u32 *)(task + 8) != TASK_ITEM) break;
        item = *(const u8 *const volatile *)(task + 0x50);
        if (!item || *(const volatile int *)(item + ITEM_TYPE) != ITEM_CHANGE) continue;
        *letter = *(const volatile int *)(item + ITEM_LETTER);
        *left = *(const volatile int *)(item + ITEM_LEFT);
        if (*letter >= 0 && *letter < 4 && *left >= 0 && *left <= ITEM_WAIT) return 1;
    }
    return 0;
}

/* a ring as the player sees it, clockwise from the top, filled to t thousandths */
static void ring(void *device, int cx, int cy, int inner, int outer, int t, u32 full, u32 empty,
                 int turn, int width, int height)
{
    Vertex v[122];
    float x = 0, y = -1; /* a sixtieth of a turn at a time */
    int i, j;
    for (i = 0; i <= 60; i++) {
        float nx = x * 0.9945219f - y * 0.1045285f, ny = x * 0.1045285f + y * 0.9945219f;
        for (j = 0; j < 2; j++) {
            int r = j ? inner : outer;
            float px = g_ox + cx + x * r, py = g_oy + cy + y * r;
            Vertex *to = &v[2 * i + j];
            to->x = (turn == 0 ? px : turn == 1 ? py : turn == 2 ? width - px : width - py) - 0.5f;
            to->y = (turn == 0 ? py : turn == 1 ? height - px : turn == 2 ? height - py : px) - 0.5f;
            to->z = 0, to->rhw = 1, to->u = 0, to->v = 0;
            to->color = i * 1000 < t * 60 ? full : empty;
        }
        x = nx, y = ny;
    }
    M2(device, 65, 0, 0);
    M3(device, 67, 0, 2 /* COLORARG1 = vertex colour */, 0);
    M3(device, 67, 0, 5 /* ALPHAARG1 = vertex colour */, 0);
    M2(device, 57, 9 /* shading */, 1 /* flat: the fill ends sharply */);
    M4(device, 83 /* DrawPrimitiveUP */, 5 /* triangle strip */, 120, v, sizeof(Vertex));
    M2(device, 57, 9, 2);
}

/* a minute's marks round a clock face, long every fifth; lit to t thousandths */
static void marks(void *device, int cx, int cy, int radius, int t, u32 lit, u32 dim,
                  int turn, int width, int height)
{
    static const int order[6] = {0, 1, 2, 2, 1, 3};
    float x = 0, y = -1;
    int i, j;
    M2(device, 65, 0, 0);
    M3(device, 67, 0, 2 /* COLORARG1 = vertex colour */, 0);
    M3(device, 67, 0, 5 /* ALPHAARG1 = vertex colour */, 0);
    for (i = 0; i < 60; i++) {
        float nx = x * 0.9945219f - y * 0.1045285f, ny = x * 0.1045285f + y * 0.9945219f;
        int fifth = i % 5 == 0;
        float from = (float)(radius - (fifth ? radius / 5 : radius / 10));
        float half = radius * (fifth ? 0.018f : 0.008f);
        Vertex v[6];
        if (half < 0.5f) half = 0.5f;
        for (j = 0; j < 6; j++) {
            int c = order[j];
            float r = c & 2 ? (float)radius : from, side = c & 1 ? half : -half;
            float px = g_ox + cx + x * r - y * side, py = g_oy + cy + y * r + x * side;
            v[j].x = (turn == 0 ? px : turn == 1 ? py : turn == 2 ? width - px : width - py) - 0.5f;
            v[j].y = (turn == 0 ? py : turn == 1 ? height - px : turn == 2 ? height - py : px) - 0.5f;
            v[j].z = 0, v[j].rhw = 1, v[j].u = 0, v[j].v = 0;
            v[j].color = i * 1000 < t * 60 ? lit : dim;
        }
        M4(device, 83 /* DrawPrimitiveUP */, 4, 2, v, sizeof(Vertex));
        x = nx, y = ny;
    }
}

/* The four letters round a clock, where the gauges leave room above the
   picture, all dimmed. With a change item out, its letter is lit and the clock
   counts down to the next one. */
static int g_clock_a; /* the right edge of the change item's A box */
static int g_panel_x; /* upright: where the right side bar starts */
static int g_clock_at; /* upright: where the clock's middle goes on the screen */

static void draw_items(void *device, int turn, int width, int height, int picture_height)
{
    static const Sprite icon[4] = { /* A at the top, then clockwise */
        {4, 626, 930, 32, 32}, {4, 662, 930, 32, 32}, {4, 730, 930, 32, 32}, {4, 822, 930, 32, 32},
    };
    static const signed char at[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int bar = (tall - picture_height) / 2;
    int zoom, left, top, n, cx, cy, size, k, outer, rim, letter = -1, wait = 0, t, ms;
    char number[16];
    if (!ship_rows(turn, width, height, picture_height, &zoom, &left, &top) ||
        !load_art(device) || !g_art[4] || !load_font(device, wide / 34)) return;
    k = bar / 88 < 1 ? 1 : bar / 88;
    size = 32 * k;
    cx = left + 39 * zoom, cy = bar / 2;
    if (g_clock_at) cx = g_clock_at - g_ox; /* the middle of the right side bar */
    else cx -= 44 * wide / 1080; /* turned: to make room for the leader's name */
    outer = (bar - 8) / 2 - size / 4; /* the boxes lie over its edge */
    rim = outer / 40 < 1 ? 1 : outer / 40;
    if (outer < 16) return;
    g_clock_a = cx + size / 2; /* the A box, at the top */
    if (!change_item(&letter, &wait)) letter = -1, wait = 0;
    t = wait * 1000 / ITEM_WAIT;

    M2(device, 57 /* SetRenderState */, 27 /* alpha blending */, 1);
    ring(device, cx, cy, 0, outer, 0, 0, 0xFF15151CUL, turn, width, height); /* the face */
    ring(device, cx, cy, outer - rim, outer, 1000, 0xFFB0B0B8UL, 0xFFB0B0B8UL, turn, width, height);
    marks(device, cx, cy, outer - 2 * rim, t, gauge_colour(t), 0xFF55555FUL, turn, width, height);
    M3(device, 67 /* SetTextureStageState */, 0, 4 /* ALPHAOP = */, 4 /* modulate */);
    M3(device, 67, 0, 5 /* ALPHAARG1 = texture */, 2);
    M3(device, 67, 0, 6 /* ALPHAARG2 = vertex colour */, 0);
    M3(device, 67, 0, 2 /* COLORARG1 = texture */, 2);
    M3(device, 69 /* SetSamplerState */, 0, 5 /* magnify */, 1 /* point */);
    M3(device, 69, 0, 6 /* shrink */, 1);
    M3(device, 67, 0, 1 /* COLOROP = */, 4 /* modulate, to darken */);
    M3(device, 67, 0, 3 /* COLORARG2 = vertex colour */, 0);
    for (n = 0; n < 4; n++) {
        g_tint = letter == n ? 0xFFFFFFFFUL : 0xFF505050UL; /* solid: the clock is behind */
        /* left and right on the rim; top and bottom against the bar's edges */
        sprite(device, &icon[n], cx + at[n][0] * outer - size / 2,
               cy + at[n][1] * ((bar - 8) / 2 - size / 2) - size / 2, (float)k, turn, width, height);
    }
    g_tint = 0xFFFFFFFFUL;
    M3(device, 67, 0, 1, 2 /* back to the first argument alone */);
    M3(device, 67, 0, 4, 2);
    ms = wait * 1000 / 60; /* seconds and milliseconds to the next letter */
    wsprintfA(number, "%d.%03d", ms / 1000, ms % 1000);
    text(device, number, cx - text_width(number) / 2, cy - g_font_size * 63 / 100,
         0xFFFFFFFFUL, turn, width, height);
    M2(device, 57, 27, 0);
    M3(device, 67, 0, 5, 0);
}

static void draw_leader(void *device, int turn, int width, int height, int picture_height)
{
    static const Sprite figure[4] = {
        {3, 1099, 15, 144, 268}, {3, 1480, 22, 139, 245},
        {3, 1910, 5, 109, 242}, {3, 459, 28, 156, 259},
    };
    /* the name as the leader select writes it, in the same order */
    static const Sprite name[4] = {
        {5, 1917, 1006, 114, 38}, {3, 233, 38, 126, 48},
        {5, 1917, 1049, 122, 53}, {5, 1894, 1209, 121, 45},
    };
    int wide = turn & 1 ? height : width, tall = turn & 1 ? width : height;
    int bar = (tall - picture_height) / 2, x, y;
    int picked = *(const volatile int *)((const u8 *)GetModuleHandleW(0) + LEADER_RVA);
    const u8 *me = player();
    int flying = me ? *(const volatile int *)(me + SHIP_CURRENT) : -1;
    static int last_picked = -1, last_flying = -1, leader;
    float zoom = wide / 1080.0f;
    Sprite shown;
    /* whichever changed last: the leader just picked, then every switch of ship.
       The game sets the ship to TYPE-A before the stage, which is not a switch */
    if (picked != last_picked) leader = picked;
    if (flying != last_flying && flying >= 0 && last_flying >= 0) leader = flying;
    last_picked = picked, last_flying = flying;
    if (bar < 48 || leader < 0 || leader > 3 || !load_art(device) || !g_art[3]) return;
    shown = figure[leader];
    if (g_side) {
        int above = bar; /* the foot of the change item's letters */
        int room = g_side_h - above;
        zoom = wide / 360.0f;
        if (zoom > room / (float)shown.h) zoom = room / (float)shown.h;
        if (zoom < 0.25f) return;
        x = g_side - (int)(shown.w * zoom); /* against the right edge */
        y = g_side_h - (int)(shown.h * zoom);
    } else {
        if (shown.h > (int)(bar / zoom)) shown.h = (u16)(bar / zoom);
        x = wide - (int)(shown.w * zoom);
        y = bar - (int)(shown.h * zoom); /* standing on the picture's edge */
    }
    M3(device, 67 /* SetTextureStageState */, 0, 5 /* ALPHAARG1 = texture */, 2);
    M2(device, 57 /* SetRenderState */, 27 /* alpha blending */, 1);
    M3(device, 69 /* SetSamplerState */, 0, 5 /* magnify */, 1 /* point */);
    M3(device, 69, 0, 6 /* shrink */, 1);
    sprite(device, &shown, x, y, zoom, turn, width, height);
    if (g_art[name[leader].sheet]) { /* over the figure's edge */
        float size = (g_side ? 3.33f * wide / 1920 : 1.7f * wide / 1080);
        if (g_side) /* under the change item's clock, above the figure */
            sprite(device, &name[leader], g_panel_x + 14 * wide / 1080, bar, size, turn, width, height);
        else
            sprite(device, &name[leader], g_clock_a + 34 * wide / 1080, /* just past the A box */
                   2 * wide / 1080, size, turn, width, height); /* at the top of the bar */
    }
    M2(device, 57, 27, 0);
    M3(device, 67, 0, 5, 0);
}

/* centres the ship panels at the top of the right bar */
static void ships_side(int unit, int vh, int vph, int side_x, int side)
{
    int zoom, left, top;
    if (ship_rows(0, unit, vh, vph, &zoom, &left, &top))
        g_ox = side_x + (side - 78 * zoom) / 2 - left;
}

/* While a ship refills, the game draws its percentage itself, on the ship's own
   panel: the call that draws the panel's bar (game 1.02.00) goes through a stub
   that draws it as before and then adds the number with the game's digits. So
   the number moves, fades and disappears with the panel. */
#define PANEL_DX      -75   /* from the bar sprite's anchor to the panel's middle */
#define PANEL_DY      137
#define PANEL_BAR_RVA   0x3EF8B
#define GAME_SPRITE_RVA 0x1E950
#define SPRITE_TABLE_RVA 0x2C6990 /* 2Ch each: texture, u, v, width, height, ... */
#define TEXTURES_RVA     0x526710 /* 128 of them */
#define LOAD_TEXTURE_RVA 0x1FF80  /* slot in ecx, path in edx, one value pushed */
#define FONT_PATH_RVA    0x266818 /* the score's font, resource/graphic/font8x8.png */
#define DIGITS_SLOT      100      /* ours: the game uses 3 to 12 */

/* the game's sprite call: x in xmm3, the layer in ecx, eight values pushed:
   id, y, priority, x scale, y scale, angle, alpha, flip */
static void game_sprite(void *layer, u32 x, const u32 *args)
{
    void *draw = (u8 *)GetModuleHandleW(0) + GAME_SPRITE_RVA;
    __asm__ volatile(
        "movd %%eax, %%xmm3\n\t"
        "pushl 28(%%esi)\n\t" "pushl 24(%%esi)\n\t" "pushl 20(%%esi)\n\t" "pushl 16(%%esi)\n\t"
        "pushl 12(%%esi)\n\t" "pushl 8(%%esi)\n\t" "pushl 4(%%esi)\n\t" "pushl (%%esi)\n\t"
        "calll *%%edi\n\t"
        "addl $32, %%esp"
        : "+a"(x), "+c"(layer)
        : "S"(args), "D"(draw)
        : "edx", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "memory", "cc");
}

static u32 float_bits(float f) { union { float f; u32 u; } v; v.f = f; return v.u; }
static float bits_float(u32 u) { union { float f; u32 u; } v; v.u = u; return v.f; }

/* A second copy of the score's font, loaded by the game itself, with its
   coloured faces turned off-white and its dark edges kept. */
static int load_digits(void)
{
    static const void *done;
    static int failed;
    u8 *exe = (u8 *)GetModuleHandleW(0);
    void **slot = (void **)(exe + TEXTURES_RVA) + DIGITS_SLOT;
    struct { int pitch; u8 *bits; } locked;
    u8 *object, *wrapper;
    void *texture;
    int x, y;
    if (failed) return 0;
    if (!*slot) {
        void *load = exe + LOAD_TEXTURE_RVA;
        u32 one = DIGITS_SLOT;
        u8 *path = exe + FONT_PATH_RVA;
        __asm__ volatile("pushl $1\n\t" "calll *%%eax\n\t" "addl $4, %%esp"
                         : "+a"(load), "+c"(one), "+d"(path)
                         :: "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
                            "memory", "cc");
        done = 0;
    }
    object = *slot;
    if (!object) return !(failed = 1);
    if (object == done) return 1;
    wrapper = *(u8 **)(object + 0x8C);
    texture = wrapper ? *(void **)(wrapper + 0xC) : 0;
    if (!texture || M4(texture, 19 /* LockRect */, 0, &locked, 0, 0) < 0) {
        log_line("panel digits: the font could not be recoloured");
        return !(failed = 1);
    }
    for (y = 0; y < 128; y++) {
        u32 *line = (u32 *)(locked.bits + y * locked.pitch);
        for (x = 0; x < 128; x++) {
            u32 p = line[x];
            if (p >> 24 && ((p & 255) > 120 || (p >> 8 & 255) > 120 || (p >> 16 & 255) > 120))
                line[x] = (p & 0xFF000000UL) | 0x00F0ECDCUL;
        }
    }
    M1(texture, 20 /* UnlockRect */, 0);
    done = object;
    return 1;
}

/* Sprites of our own for 0 to 9 and the point. The game finds a sprite at
   table + number * 2Ch, so ours get the numbers that land on them. */
static int digit_sprites(void)
{
    static u8 room[12 * 0x2C];
    static int first;
    int table = (int)GetModuleHandleW(0) + SPRITE_TABLE_RVA, pad, i;
    if (first) return first;
    pad = (0x2C - ((int)room - table) % 0x2C) % 0x2C;
    for (i = 0; i < 11; i++) {
        int *entry = (int *)(room + pad + i * 0x2C);
        entry[0] = DIGITS_SLOT;
        entry[1] = i == 10 ? 32 : i < 4 ? 48 + 8 * i : 8 * (i - 4); /* u */
        entry[2] = i == 10 || i < 4 ? 8 : 16;                        /* v */
        entry[3] = 8, entry[4] = 8;
    }
    first = ((int)(room + pad) - table) / 0x2C;
    for (i = 0; i < 11; i++) *(int *)(room + pad + i * 0x2C + 0x14) = first + i;
    return first;
}

static void STD panel_bar(const u32 *bar, void *layer, u32 x, int ship)
{
    const u8 *me = player();
    u32 args[8];
    int refill, t, i, n = 0, glyph[6];
    float at;
    game_sprite(layer, x, bar);
    if (!g_gadgets || !me) return;
    refill = *(const volatile int *)(me + SHIP_REFILL + 4 * ship);
    if (refill < 0 || refill >= SHIP_FULL || !load_digits()) return; /* ready, or in use */
    t = refill / 100; /* tenths of a percent, written from the right */
    glyph[n++] = t % 10;
    glyph[n++] = 10; /* the point */
    t /= 10;
    do glyph[n++] = t % 10, t /= 10; while (t && n < 5);
    /* 8 by 8 at its own size: a digit takes 7, the point 4; centred on the panel */
    at = bits_float(x) + PANEL_DX - (7 * (n - 1) + 4) / 2;
    for (i = 0; i < 8; i++) args[i] = bar[i];
    args[1] = float_bits(bits_float(bar[1]) + PANEL_DY);
    args[3] = args[4] = float_bits(1.0f);
    args[5] = 0;
    for (i = n - 1; i >= 0; i--) {
        float wide = glyph[i] == 10 ? 4 : 7;
        args[0] = digit_sprites() + glyph[i];
        /* a sprite is placed by its middle; the point sits left in its cell */
        game_sprite(layer, float_bits(at + (glyph[i] == 10 ? 4 : 4)), args);
        at += wide;
    }
}

__attribute__((used)) static void (STD *panel_bar_at)(const u32 *, void *, u32, int) __asm__("g_panel_bar") = panel_bar;

__attribute__((naked, used)) static void panel_stub(void)
{
    /* called in place of the sprite call: ebx is which ship */
    __asm__("movd %xmm3, %eax\n\t"
            "leal 4(%esp), %edx\n\t"
            "pushl %ebx\n\t"
            "pushl %eax\n\t"
            "pushl %ecx\n\t"
            "pushl %edx\n\t"
            "calll *g_panel_bar\n\t"
            "retl");
}

static void hook_panel_bar(void)
{
    u8 *exe = (u8 *)GetModuleHandleW(0), *code = exe + PANEL_BAR_RVA;
    u32 old;
    if (code[0] != 0xE8 || /* another version */
        *(volatile u32 *)(code + 1) != (u32)(GAME_SPRITE_RVA - (PANEL_BAR_RVA + 5))) return;
    if (!VirtualProtect(code, 5, 0x40, &old)) return;
    *(volatile u32 *)(code + 1) = (u32)(int)panel_stub - (u32)(int)(code + 5);
    VirtualProtect(code, 5, old, &old);
}

/* returns 1 when the frame has been shown from our own swap chain */
static int finish_frame(void *device)
{
    void *back = 0, *target = 0, *old_target = 0, *old_depth = 0;
    int chain, redraw, lines, shown = 0;
    collect_fairy();
    if (!g_scanlines && !needs_copy()) return 0;
    create_output(device);
    chain = g_chain && g_copy_surface;
    redraw = g_copy_surface && (chain || g_mode == MODE_EXCLUSIVE);
    if (!g_state) return 0;
    ((long (STD *)(void *, u32, u32, u32, void **))(*(void ***)device)[18 /* GetBackBuffer */])(device, 0, 0, 0, &back);
    if (!back) return 0;
    if (redraw) M5(device, 34 /* StretchRect */, back, 0, g_copy_surface, 0, 0);
    if (!g_playing) g_hp = -1;
    else if (redraw && g_gadgets) read_enemy_health(device, back);
    if (redraw && g_playzone) look_for_wide_screen(device, back);
    if (chain) M3(g_chain, 5 /* GetBackBuffer */, 0, 0, &target);
    M0(g_state, 4 /* Capture */);
    M2(device, 38 /* GetRenderTarget */, 0, &old_target);
    M1(device, 40 /* GetDepthStencilSurface */, &old_depth);
    M2(device, 37 /* SetRenderTarget */, 0, chain ? target : back);
    M1(device, 39 /* SetDepthStencilSurface */, 0);
    if (M0(device, 41 /* BeginScene */) >= 0) {
        static const u32 states[][2] = {
            {7, 0}, {15, 0}, {19, 5}, {20, 6}, {22, 1}, {27, 0}, {28, 0}, {52, 0},
            {137, 0}, {168, 15}, {171, 1}, {174, 0}, {194, 0},
        };
        static const u32 stages[][3] = {{0, 1, 2}, {0, 4, 2}, {0, 5, 0}, {1, 1, 1}, {1, 4, 1}};
        static const u32 sampler[][2] = {{1, 3}, {2, 3}, {5, 2}, {6, 2}, {7, 0}};
        float width = chain ? (float)g_out_w : (float)(int)g_width;
        float height = chain ? (float)g_out_h : (float)(int)g_height;
        float scale = 1;
        /* upright playzone: each side bar's width and the right one's left edge,
           and the size of the screen the gadgets are laid out on */
        int side = 0, side_x = 0, unit = 0, tall_v = 0, vph = 0;
        u32 i;
        for (i = 0; i < sizeof states / sizeof *states; i++)
            M2(device, 57 /* SetRenderState */, states[i][0], states[i][1]);
        for (i = 0; i < sizeof stages / sizeof *stages; i++)
            M3(device, 67 /* SetTextureStageState */, stages[i][0], stages[i][1], stages[i][2]);
        for (i = 0; i < sizeof sampler / sizeof *sampler; i++)
            M3(device, 69 /* SetSamplerState */, 0, sampler[i][0], sampler[i][1]);
        M1(device, 92 /* SetVertexShader */, 0);
        M1(device, 107 /* SetPixelShader */, 0);
        M1(device, 89 /* SetFVF */, 0x144);
        if (redraw) {
            /* texture corners for TL TR BL BR, per quarter turn counter-clockwise */
            static const float corners[4][8] = {
                {0,0, 1,0, 0,1, 1,1}, {1,0, 1,1, 0,0, 0,1},
                {1,1, 0,1, 1,0, 0,0}, {0,1, 0,0, 1,1, 1,0},
            };
            int turn = g_rotation / 90 & 3;
            float pw = (float)(int)(turn & 1 ? shown_height() : shown_width());
            float ph = (float)(int)(turn & 1 ? shown_width() : shown_height());
            /* the part of the frame that is shown, as texture coordinates */
            float uw = (float)(int)shown_width() / (float)(int)g_width;
            float vh = (float)(int)shown_height() / (float)(int)g_height;
            float uv[8];
            float l, t;
            Vertex picture[6];
            scale = width / pw < height / ph ? width / pw : height / ph;
            l = (width - pw * scale) / 2, t = (height - ph * scale) / 2;
            M6(device, 43 /* Clear */, 0, 0, 1, 0, 0, 0);
            M2(device, 65 /* SetTexture */, 0, g_copy);
            M3(device, 67, 0, 2 /* COLORARG1 = texture */, 2);
            for (i = 0; i < 8; i += 2) {
                uv[i] = (1 - uw) / 2 + corners[turn][i] * uw;
                uv[i + 1] = (1 - vh) / 2 + corners[turn][i + 1] * vh;
            }
            quad(picture, l, t, l + pw * scale, t + ph * scale, 0xFFFFFFFFUL, uv);
            if (g_playzone && !turn && !g_wide && l >= 48) {
                side = (int)l, side_x = (int)width - side;
                unit = 2 * side < (int)height ? 2 * side : (int)height;
                vph = unit * PLAYZONE_H / PLAYZONE_W;
                tall_v = unit * 16 / 9;
            }
            M4(device, 83 /* DrawPrimitiveUP */, 4, 2, picture, sizeof(Vertex));
            if (g_gadgets && g_playing && !g_wide) {
                int tall = (int)(shown_height() * scale);
                if (side) {
                    g_side_h = (int)height;
                    g_side = (int)width; /* the figure stands against this */
                    g_panel_x = side_x;
                    draw_leader(device, 0, unit, tall_v, vph);
                    g_side = side / 2; /* the logo heads the left bar */
                    draw_logo(device, 0, unit, tall_v, vph);
                    g_side = 0;
                    ships_side(unit, tall_v, vph, side_x, side);
                    g_ox = 0;
                    g_oy = 350 * unit / 1080; /* under the logo and the gauges */
                    g_spread = 1;
                    draw_fairies(device, 0, unit, tall_v, vph);
                    g_spread = 0;
                    g_oy = (int)height - tall_v - 40 * unit / 1080; /* the joystick near the foot of the left bar */
                    g_spread = 1;
                    draw_gadgets(device, 0, side, tall_v, vph);
                    g_spread = 0;
                    g_oy = 0;
                } else {
                    draw_leader(device, turn, (int)width, (int)height, tall);
                    draw_fairies(device, turn, (int)width, (int)height, tall);
                    draw_gadgets(device, turn, (int)width, (int)height, tall);
                    draw_logo(device, turn, (int)width, (int)height, tall);
                }
            }
        }
        if (g_scanlines) {
            lines = scanline_quads(width, height, scale);
            M2(device, 65, 0, 0);
            M3(device, 67, 0, 2 /* COLORARG1 = vertex colour */, 0);
            M2(device, 57, 27 /* alpha blending */, 1);
            if (lines) {
                /* over the playzone only, which is centred however the frame is shown */
                int w = (int)((redraw && g_playzone ? shown_width() : PLAYZONE_W) * scale);
                int h = (int)((redraw && g_playzone ? shown_height() : PLAYZONE_H) * scale);
                int quarter = redraw && (g_rotation / 90 & 1);
                Rect zone;
                zone.left = ((int)width - (quarter ? h : w)) / 2;
                zone.top = ((int)height - (quarter ? w : h)) / 2;
                zone.right = zone.left + (quarter ? h : w);
                zone.bottom = zone.top + (quarter ? w : h);
                M1(device, 75 /* SetScissorRect */, &zone);
                M2(device, 57, 174 /* scissor test */, 1);
                M4(device, 83, 4, lines * 2, g_lines, sizeof(Vertex));
                M2(device, 57, 174, 0);
            }
        }
        if (g_gadgets && g_playing && !g_wide && redraw) { /* after the scanlines: text stays clear */
            int tall = (int)(shown_height() * scale);
            if (side) {
                g_oy = 294 * unit / 1080; /* under the logo */
                g_spread = 1;
                draw_carriers(device, 0, unit, tall_v, vph);
                g_spread = 0;
                g_oy = 0;
                ships_side(unit, tall_v, vph, side_x, side);
                g_clock_at = side_x + side / 2;
                draw_items(device, 0, unit, tall_v, vph);
                g_clock_at = 0;
                g_ox = 0;
            } else {
                draw_carriers(device, g_rotation / 90 & 3, (int)width, (int)height, tall);
                draw_items(device, g_rotation / 90 & 3, (int)width, (int)height, tall);
            }
        }
        M0(device, 42 /* EndScene */);
    }
    M2(device, 37, 0, old_target);
    M1(device, 39, old_depth);
    M0(g_state, 5 /* Apply */);
    RELEASE(old_target);
    RELEASE(old_depth);
    if (chain && target)
        shown = M5(g_chain, 3 /* Present */, 0, 0, 0, 0, 0) >= 0;
    RELEASE(target);
    RELEASE(back);
    return shown;
}

static long STD hooked_present(void *device, const Rect *source, const Rect *dest,
                               HANDLE window, const void *dirty)
{
    pace();
    if (finish_frame(device)) return M0(device, 3 /* TestCooperativeLevel */);
    return real_present(device, source, dest, window, dirty);
}

/* ---- creating the display ----------------------------------------------- */

static long (STD *real_set_sampler)(void *, u32, u32, u32);

/* Every stretch the game and the shim make is set up through here: without
   Smoothing, each asks for plain pixels. */
static long STD hooked_set_sampler(void *device, u32 sampler, u32 type, u32 value)
{
    if (!g_smoothing && (type == 5 /* magnify */ || type == 6 /* shrink */) && value > 1)
        value = 1; /* point */
    return real_set_sampler(device, sampler, type, value);
}

static void set_slot(void **slot, void *value)
{
    u32 old;
    VirtualProtect(slot, 4, 0x04, &old);
    *slot = value;
    VirtualProtect(slot, 4, old, &old);
}

static void log_present(const char *what, const Present *p, long result)
{
    char text[160];
    wsprintfA(text, "%s %ux%u format %u windowed %d refresh %u interval %x -> %x", what,
              p->width, p->height, p->format, p->windowed, p->refresh, p->interval, result);
    log_line(text);
}

/* the game's picture keeps its own size; only how it reaches the screen changes */
static void apply_video(Present *p)
{
    p->windowed = g_mode != MODE_EXCLUSIVE;
    if (p->windowed) {
        p->refresh = 0;
        if (p->interval != 0x80000000UL && p->interval > 1) p->interval = 1;
    } else {
        p->refresh = 60; /* the game runs one step per frame at 60 Hz */
        p->interval = 1;
        if (!p->format) p->format = 22; /* D3DFMT_X8R8G8B8 */
    }
}

/* The game rebuilds its display at the window's size whenever that changes,
   which crashes it (at 1x1 when minimised). Keep size messages from it: Direct3D
   stretches the picture to whatever size the window is. */
static long g_game_proc;

static long STD window_proc(HANDLE window, u32 message, u32 wparam, long lparam)
{
    if (message == 0x0005 /* WM_SIZE */) return 0;
    if (message == 0x0010 /* WM_CLOSE */) ExitProcess(0);
    return CallWindowProcA(g_game_proc, window, message, wparam, lparam);
}

/* Monitors are numbered in Direct3D adapter order, 1 = primary. */
static u32 pick_monitor(void *d3d)
{
    u32 count = M0(d3d, 4 /* GetAdapterCount */);
    u32 chosen = g_monitor >= 1 && (u32)g_monitor <= count ? (u32)g_monitor - 1 : 0;
    u32 i;
    for (i = 0; i < count; i++) {
        MonitorInfo info = {sizeof info};
        HANDLE monitor = (HANDLE)M1(d3d, 15 /* GetAdapterMonitor */, i);
        char text[128];
        if (!GetMonitorInfoA(monitor, &info)) continue;
        if (i == chosen) g_screen = info.screen, g_work = info.work;
        wsprintfA(text, "monitor %u: %dx%d at %d,%d%s", i + 1,
                  info.screen.right - info.screen.left, info.screen.bottom - info.screen.top,
                  info.screen.left, info.screen.top, i == chosen ? " (used)" : "");
        log_line(text);
    }
    return chosen;
}

static void place_window(void)
{
    Rect r = {0, 0, 0, 0}, frame = {0, 0, 0, 0};
    int w, h, max_w, max_h, edge_w, edge_h, x, y;
    int turned = g_rotation == 90 || g_rotation == 270;
    char text[96];
    if (!g_window) return;
    if (!g_game_proc) g_game_proc = SetWindowLongA(g_window, -4, (long)window_proc);
    g_out_w = g_width, g_out_h = g_height;
    if (g_mode == MODE_EXCLUSIVE || !g_width) return;
    if (g_mode == MODE_BORDERLESS) {
        g_out_w = g_screen.right - g_screen.left;
        g_out_h = g_screen.bottom - g_screen.top;
        SetWindowLongA(g_window, -16, (long)0x90000000UL /* popup, visible */);
        SetWindowPos(g_window, (HANDLE)0 /* top */, g_screen.left, g_screen.top,
                     g_out_w, g_out_h, 0x0060);
    } else {
        w = (int)(turned ? shown_height() : shown_width()) * g_window_scale / 1000;
        h = (int)(turned ? shown_width() : shown_height()) * g_window_scale / 1000;
        /* a window has no black bars of its own: make room for the gadgets, as
           much on each side as a turned 16:9 monitor leaves */
        if (g_gadgets && g_playzone) {
            if (turned) w = w * 138 / 100;
            else w = h * 16 / 9;
        }
        if (g_border) /* title bar with minimise and close; the game's own has none */
            SetWindowLongA(g_window, -16, 0x14CA0000L);
        AdjustWindowRectEx(&frame, GetWindowLongA(g_window, -16), 0, GetWindowLongA(g_window, -20));
        edge_w = frame.right - frame.left, edge_h = frame.bottom - frame.top;
        /* shrink, keeping the shape, if it would not fit on the monitor */
        max_w = g_work.right - g_work.left - edge_w;
        max_h = g_work.bottom - g_work.top - edge_h;
        if (w > max_w) h = h * max_w / w, w = max_w;
        if (h > max_h) w = w * max_h / h, h = max_h;
        if (w < 160 || h < 160) w = 320, h = 320;
        g_out_w = w, g_out_h = h;
        r.right = w + edge_w, r.bottom = h + edge_h;
        x = g_work.left + (g_work.right - g_work.left - r.right) / 2;
        y = g_work.top + (g_work.bottom - g_work.top - r.bottom) / 2;
        SetWindowPos(g_window, (HANDLE)-2 /* not topmost */, x, y, r.right, r.bottom, 0x0060);
    }
    wsprintfA(text, "picture on screen %dx%d, rotation %d", g_out_w, g_out_h, g_rotation);
    log_line(text);
}

static long STD hooked_reset(void *device, Present *p)
{
    long hr;
    release_output(); /* these would make Reset fail */
    apply_video(p);
    p->width = g_width, p->height = g_height;
    hr = real_reset(device, p);
    log_present("Reset", p, hr);
    return hr;
}

static long STD hooked_create_device(void *d3d, u32 adapter, u32 type, HANDLE focus,
                                     u32 flags, Present *p, void **out)
{
    Present game = *p;
    long hr;
    g_window = p->window ? p->window : focus;
    apply_video(p);
    adapter = pick_monitor(d3d);
    if (g_window) /* move only: fullscreen then opens on that monitor */
        SetWindowPos(g_window, 0, g_screen.left, g_screen.top, 0, 0, 0x0015);
    {
        /* Going to or from the test menu, the copy being left may still hold
           the screen for a moment: try again for up to 10 seconds. */
        Present wanted = *p;
        int tries;
        for (tries = 0;; tries++) {
            *p = wanted;
            hr = real_create_device(d3d, adapter, type, focus, flags, p, out);
            if (((u32)hr != 0x88760868UL /* device lost */ &&
                 (u32)hr != 0x8876086aUL /* not available */) || tries == 100) break;
            Sleep(100);
        }
    }
    log_present("CreateDevice", p, hr);
    if (hr < 0) { /* e.g. the display has no such mode: start as the game asked */
        *p = game;
        g_mode = MODE_WINDOW;
        hr = real_create_device(d3d, adapter, type, focus, flags, p, out);
        log_present("CreateDevice (unchanged)", p, hr);
    }
    if (hr >= 0) {
        void **table = *(void ***)*out;
        g_width = p->width, g_height = p->height;
        if (table[16] != (void *)hooked_reset) {
            real_reset = (void *)table[16];
            set_slot(&table[16], (void *)hooked_reset);
        }
        if (table[17] != (void *)hooked_present) {
            real_present = (void *)table[17];
            set_slot(&table[17], (void *)hooked_present);
        }
        if (table[69] != (void *)hooked_set_sampler) {
            real_set_sampler = (void *)table[69];
            set_slot(&table[69], (void *)hooked_set_sampler);
        }
        timeBeginPeriod(1);
        place_window();
    }
    return hr;
}

static void *STD hooked_Direct3DCreate9(u32 version)
{
    void *d3d = real_create9(version);
    if (d3d) {
        void **table = *(void ***)d3d;
        if (table[16] != (void *)hooked_create_device) {
            real_create_device = (void *)table[16];
            set_slot(&table[16], (void *)hooked_create_device);
        }
    }
    return d3d;
}

/* ---- input -------------------------------------------------------------- */

typedef struct { u16 buttons; u8 lt, rt; short lx, ly, rx, ry; } Pad;
typedef struct { u32 packet; Pad pad; } PadState;
typedef struct { u32 size, flags, x, y, z, r, u, v, buttons, number, pov, r1, r2; } JoyInfo;
static u32 (STD *g_xinput)(u32, PadState *);

static u8 (STD *g_coin_hook)(int); /* the game's: plays the coin sound */

static int key_down(int vk) { return vk && (GetAsyncKeyState(vk) & 0x8000); }

static int focused(void)
{
    u32 pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

/* bit n = action n held on the first XInput pad */
static u32 read_xinput(int *present)
{
    PadState st;
    u32 b, out = 0, user;
    int i;
    *present = 0;
    if (!g_xinput) return 0;
    for (user = 0; user < 4 && !*present; user++)
        *present = g_xinput(user, &st) == 0;
    if (!*present) return 0;
    b = st.pad.buttons;
    if (st.pad.ly > g_dead) b |= 1;
    if (st.pad.ly < -g_dead) b |= 2;
    if (st.pad.lx < -g_dead) b |= 4;
    if (st.pad.lx > g_dead) b |= 8;
    if (st.pad.lt > 64) b |= 0x10000;
    if (st.pad.rt > 64) b |= 0x20000;
    for (i = 0; i < ACTIONS; i++)
        if (g_pad_mask[i] & b) out |= 1u << i;
    return out;
}

static u32 read_joystick(void)
{
    JoyInfo j = {sizeof j, 0xFF /* JOY_RETURNALL */};
    u32 out = 0;
    int i;
    if (joyGetPosEx(0, &j)) return 0;
    if (j.y < 0x4000) out |= 1u << UP;
    if (j.y > 0xC000) out |= 1u << DOWN;
    if (j.x < 0x4000) out |= 1u << LEFT;
    if (j.x > 0xC000) out |= 1u << RIGHT;
    if (j.pov != 0xFFFF && j.pov < 36000) {
        if (j.pov >= 31500 || j.pov <= 4500) out |= 1u << UP;
        if (j.pov >= 4500 && j.pov <= 13500) out |= 1u << RIGHT;
        if (j.pov >= 13500 && j.pov <= 22500) out |= 1u << DOWN;
        if (j.pov >= 22500 && j.pov <= 31500) out |= 1u << LEFT;
    }
    for (i = B1; i < ACTIONS; i++)
        if (g_joy_button[i] > 0 && g_joy_button[i] <= 32 && (j.buttons >> (g_joy_button[i] - 1) & 1))
            out |= 1u << i;
    return out;
}

/* debug only: senxin_inject.txt holds a list of APM input ids to hold down */
static u32 injected(void)
{
    char path[640] = {0}, buf[64] = {0};
    const char *s = buf;
    u32 got = 0, mask = 0;
    HANDLE f;
    if (!g_debug) return 0;
    append_a(path, g_root_a);
    append_a(path, "senxin_inject.txt");
    f = CreateFileA(path, 0x80000000UL, 3, 0, 3, 0x80, 0);
    if (f == INVALID) return 0;
    ReadFile(f, buf, sizeof buf - 1, &got, 0);
    CloseHandle(f);
    while (*s) {
        if (*s >= '0' && *s <= '9') {
            int id = number(s, 10);
            if (id < IDS) mask |= 1u << id;
            while (*s >= '0' && *s <= '9') s++;
        } else s++;
    }
    return mask;
}

/* The arcade game carries a home version's main menu that it never opens. Its
   main task runs on a step number: on the title and demo screens, move it to
   the menu's step. */
#define MAIN_TASK_RVA 0xBF0EC4
#define STEP_ATTRACT  0x6E    /* the title and demo steps run from here */
#define STEP_STARTING 0xFA    /* to below here */
#define STEP_MENU     0x834

/* The menu's Credit screen plays a track that is in none of the three music
   banks, and the game reads the missing bank's name and crashes. This takes
   the place of its bank lookup and falls back to the first bank. */
#define TRACK_BANK_RVA   0x1E50
#define BANK_NAMES_RVA   0x1D17E0 /* "bgm1", "bgm2", "bgm3" */

static const char *STD track_bank(u32 n)
{
    const char *const *bank = (const char *const *)((u8 *)GetModuleHandleW(0) + BANK_NAMES_RVA);
    if ((n >= 8 && n <= 15) || (n >= 0x26 && n <= 0x33)) return bank[1];
    if ((n >= 0x10 && n <= 0x17) || (n >= 0x34 && n <= 0x41)) return bank[2];
    return bank[0];
}

static void fix_credit_crash(void)
{
    static const u8 expected[8] = {0x56, 0x8B, 0x74, 0x24, 0x08, 0x57, 0x33, 0xFF};
    u8 *at = (u8 *)GetModuleHandleW(0) + TRACK_BANK_RVA;
    u32 old;
    int i;
    for (i = 0; i < 8; i++)
        if (at[i] != expected[i]) return; /* done already, or another version */
    if (!VirtualProtect(at, 5, 0x40 /* execute, read and write */, &old)) return;
    *(volatile u32 *)(at + 1) = (u32)(int)track_bank - (u32)(int)(at + 5);
    at[0] = 0xE9; /* jmp */
    VirtualProtect(at, 5, old, &old);
}

static void open_menu(void)
{
    u8 *task = *(u8 *volatile *)((u8 *)GetModuleHandleW(0) + MAIN_TASK_RVA);
    volatile int *step;
    if (!task) return;
    step = (volatile int *)(task + 0x28);
    if (*step < STEP_ATTRACT || *step >= STEP_STARTING) return;
    fix_credit_crash();
    *step = STEP_MENU;
    log_line("main menu");
}

static void poll_input(void)
{
    static int loaded;
    u32 held = 0, now = 0;
    int i, pad_present = 0;
    if (!loaded) {
        HANDLE x = LoadLibraryA("xinput1_3.dll");
        if (!x) x = LoadLibraryA("xinput9_1_0.dll");
        if (x) g_xinput = (void *)GetProcAddress(x, "XInputGetState");
        loaded = 1;
    }
    if (focused()) {
        if (key_down(g_quit_vk)) ExitProcess(0);
        held = read_xinput(&pad_present);
        /* WinMM also lists XInput pads, so only use it when there is none */
        if (g_joy && !pad_present) held |= read_joystick();
        for (i = 0; i < ACTIONS; i++) {
            if (key_down(g_vk[i])) held |= 1u << i;
            if ((held >> i & 1) && g_action[i].id >= 0) now |= 1u << g_action[i].id;
        }
    }
    {
        static int coin_was;
        int coin = held >> COIN & 1;
        if (coin && !coin_was && !g_free_play && g_credits < 99) {
            g_credits++;
            log_line("coin");
            if (g_coin_hook) g_coin_hook(1);
        }
        coin_was = coin;
    }
    {
        static int menu_was;
        int menu = (held >> MENU & 1) || (injected() >> (IDS - 1) & 1);
        if (menu && !menu_was) open_menu();
        menu_was = menu;
    }
    g_now = now | injected();
}

EXPORT u8 STD Input_isOn(int id) { TRACE(); return id >= 0 && id < IDS && (g_now >> id & 1); }

/* ---- core --------------------------------------------------------------- */

static int g_exit;

EXPORT u8 STD Core_isExitNeeded(void) { return (u8)g_exit; }
/* On a cabinet the system restarts the game between its normal and test
   modes; do the same: Test goes to the game's test menu, leaving it comes back. */
static void relaunch(const char *mode)
{
    static struct { u32 cb; u8 rest[64]; } startup = {68, {0}};
    char exe[600] = {0}, cmd[640] = {0};
    void *process[4];
    GetModuleFileNameA(0, exe, 599);
    wsprintfA(cmd, "\"%s\" %s", exe, mode);
    if (CreateProcessA(exe, cmd, 0, 0, 0, 0, 0, g_root_a, &startup, process)) {
        CloseHandle(process[0]);
        CloseHandle(process[1]);
    }
}

static int has_argument(const char *name)
{
    const char *c = GetCommandLineA();
    for (; *c; c++) {
        int i = 0;
        while (name[i] && c[i] == name[i]) i++;
        if (!name[i] && c[-1] == ' ' && (!c[i] || c[i] == ' ')) return 1;
    }
    return 0;
}

static int in_test_mode(void) { return has_argument("-t"); }

EXPORT void STD Core_exitGame(u32 reboot)
{
    log_line(reboot ? "Core_exitGame(reboot)" : "Core_exitGame");
    if (!g_exit) {
        if (in_test_mode()) relaunch(g_force_test ? "-a -notest" : "-a");
        else if (reboot) relaunch("-t");
    }
    g_exit = 1;
}
EXPORT void STD Core_execute(void)
{
    static int started;
    TRACE();
    if (!started) {
        started = 1;
        /* -notest marks the game coming back from the test menu */
        if (g_force_test && !in_test_mode() && !has_argument("-notest")) {
            relaunch("-t");
            ExitProcess(0);
        }
    }
    poll_input();
}

EXPORT u8 STD Error_isOccurred(void) { return 0; }

/* ---- system ------------------------------------------------------------- */

EXPORT const wchar *STD System_getAppRootPath(void) { TRACE(); return g_root_w; }

static wchar g_blank[64];

EXPORT const wchar *STD System_getGameId(void)
{
    static const wchar id[] = L"SDXX";
    TRACE();
    return id;
}

/* two 17-character strings; the game reads the second one and refuses to start
   unless it is 11 characters long. A dummy value: nothing goes online. */
EXPORT const wchar *STD System_getKeychipId(void)
{
    static const wchar id[34] = {
        'A','0','0','E','-','0','0','A','0','0','0','0','0','0','0', 0, 0,
        'A','0','0','E','0','0','A','0','0','0','0',
    };
    TRACE();
    return id;
}

EXPORT const u32 *STD System_getGameVersion(void)
{
    static const u32 version[2] = {1, 2};
    TRACE();
    return version;
}

/* ---- operator settings -------------------------------------------------- */

EXPORT void STD ApmSystemSetting_getFixedTitle(u8 *out) { TRACE(); *out = 1; }
EXPORT void STD ApmSystemSetting_getAdvertizeSound(u8 *out) { TRACE(); *out = 1; }
EXPORT void STD ApmSystemSetting_getTimeToClosingTime(int *out) { TRACE(); *out = -1; }

/* ---- credits ------------------------------------------------------------ */

EXPORT u8 STD Credit_isFreePlay(void) { TRACE(); return (u8)g_free_play; }
EXPORT u8 STD Credit_isZero(void) { return !g_free_play && !g_credits; }
EXPORT u32 STD Credit_getCredit(void) { return g_credits; }
EXPORT u8 STD Credit_isGameCostEnough(int cost) { TRACE(); return g_free_play || g_credits >= cost; }
EXPORT void STD Credit_setCoinInHook(void *hook) { TRACE(); g_coin_hook = (u8 (STD *)(int))hook; }

EXPORT const char *STD Credit_toString(void)
{
    static char text[32];
    TRACE();
    if (g_free_play) return "FREE PLAY";
    wsprintfA(text, "%d", g_credits); /* the game writes "CREDIT(S)" itself */
    return text;
}

static int pay(void)
{
    if (g_free_play) return 1;
    if (!g_credits) return 0;
    g_credits--;
    return 1;
}

/* ---- play sessions ------------------------------------------------------ */

EXPORT u8 STD Sequence_beginPlay(u32 a, u32 b, u32 c, u32 d, u32 e)
{
    (void)a; (void)b; (void)c; (void)d; (void)e;
    TRACE();
    g_playing = pay();
    if (g_playing) g_fairies = 0, g_staged = 0; /* a new run */
    return (u8)g_playing;
}

EXPORT u8 STD Sequence_continuePlay(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g)
{
    (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g;
    TRACE();
    if (!pay()) return 0;
    g_playing = 1;
    g_staged = 0;
    return 1;
}

EXPORT u8 STD Sequence_endPlay(u32 a, u32 b, u32 c, u32 d)
{
    (void)a; (void)b; (void)c; (void)d;
    TRACE();
    g_playing = 0;
    return 1;
}

EXPORT void STD Sequence_clearBackup(void) { TRACE(); }

EXPORT const u32 *STD Sequence_getBookkeeping(void)
{
    static const u32 bookkeeping[64];
    TRACE();
    return bookkeeping;
}

/* ---- ALL.Net: offline --------------------------------------------------- */

EXPORT u8 STD AllnetAuth_isGood(void) { TRACE(); return 0; }
EXPORT u32 STD AllnetAuth_getLocationId(void) { TRACE(); return 0; }
EXPORT const wchar *STD AllnetAuth_getLocationName(void) { TRACE(); return g_blank; }
EXPORT const wchar *STD AllnetAuth_getAbaasGsServerName(void) { TRACE(); return g_blank; }

/* ---- Aime card reader: none --------------------------------------------- */

EXPORT u8 STD Aime_isDBAlive(void) { return 0; }
EXPORT u8 STD Aime_isBusy(void) { return 0; }
EXPORT u8 STD Aime_hasResult(void) { return 0; }
EXPORT u8 STD Aime_hasConfirm(void) { return 0; }
EXPORT u8 STD Aime_hasError(void) { return 0; }
EXPORT u32 STD Aime_getConfirm(void) { return 0; }
EXPORT u32 STD Aime_getErrorCategory(void) { return 0; }
EXPORT void STD Aime_getAimeId(u32 *out) { *out = 0; }
EXPORT void STD Aime_getAccessCode(u8 *out) { *out = 0; }
EXPORT u8 STD Aime_start(void) { TRACE(); return 0; }
EXPORT void STD Aime_cancel(void) {}
EXPORT void STD Aime_acceptConfirm(void) {}
EXPORT void STD Aime_setLedSuccess(void) {}
EXPORT void STD Aime_setLedError(void) {}
