// Clicking engine, global hooks and settings storage.
#include "app.h"
#include <atomic>
#include <mmsystem.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// ===========================================================================
//  Settings (portable .ini next to the exe, %APPDATA% as a fallback)
// ===========================================================================
static const wchar_t* kSection = L"AutoClick";
static wchar_t        g_ini[MAX_PATH] = { 0 };

static bool Writable(const wchar_t* path) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

static const wchar_t* IniPath() {
    if (g_ini[0]) return g_ini;

    GetModuleFileNameW(nullptr, g_ini, MAX_PATH);
    wchar_t* slash = wcsrchr(g_ini, L'\\');
    if (slash) *(slash + 1) = 0;
    lstrcatW(g_ini, L"autoclick.ini");
    if (Writable(g_ini)) return g_ini;

    wchar_t appdata[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH)) {
        wsprintfW(g_ini, L"%s\\AutoClick", appdata);
        CreateDirectoryW(g_ini, nullptr);
        lstrcatW(g_ini, L"\\autoclick.ini");
    }
    return g_ini;
}

static void PutInt(const wchar_t* key, int value) {
    wchar_t buf[32];
    wsprintfW(buf, L"%d", value);
    WritePrivateProfileStringW(kSection, key, buf, IniPath());
}

static int GetInt(const wchar_t* key, int def) {
    return (int)GetPrivateProfileIntW(kSection, key, def, IniPath());
}

void ConfigDefaults(Config& c) {
    c.tab   = TAB_CLICK;
    c.hours = c.mins = c.secs = 0;
    c.msecs    = 100;
    c.jitter   = 0;
    c.button   = MBTN_LEFT;
    c.kind     = CK_SINGLE;
    c.infinite = true;
    c.repeats  = 100;
    c.posMode  = PM_CURSOR;
    c.fixedX = c.fixedY = 0;
    c.trigger  = TM_TOGGLE;
    c.hotkey.isMouse = false;
    c.hotkey.code    = VK_F6;
    c.topmost   = false;
    c.trayOnMin = true;
    c.expanded  = false;
    c.winX = c.winY = INT_MIN;
    c.macroInfinite      = true;
    c.macroRepeats       = 5;
    c.macroSpeed         = 100;
    c.macroRestoreCursor = true;
}

void ConfigLoad(Config& c) {
    ConfigDefaults(c);
    if (GetPrivateProfileIntW(kSection, L"saved", 0, IniPath()) != 1) return;

    c.hours    = GetInt(L"hours",   c.hours);
    c.mins     = GetInt(L"mins",    c.mins);
    c.secs     = GetInt(L"secs",    c.secs);
    c.msecs    = GetInt(L"msecs",   c.msecs);
    c.jitter   = GetInt(L"jitter",  c.jitter);
    c.button   = GetInt(L"button",  c.button);
    c.kind     = GetInt(L"kind",    c.kind);
    c.infinite = GetInt(L"infinite", c.infinite ? 1 : 0) != 0;
    c.repeats  = GetInt(L"repeats", c.repeats);
    c.posMode  = GetInt(L"posMode", c.posMode);
    c.fixedX   = GetInt(L"fixedX",  c.fixedX);
    c.fixedY   = GetInt(L"fixedY",  c.fixedY);
    c.trigger  = GetInt(L"trigger", c.trigger);
    c.hotkey.isMouse = GetInt(L"hkMouse", 0) != 0;
    c.hotkey.code    = GetInt(L"hkCode",  c.hotkey.code);
    c.topmost   = GetInt(L"topmost",   0) != 0;
    c.trayOnMin = GetInt(L"trayOnMin", 1) != 0;
    c.expanded  = GetInt(L"expanded",  0) != 0;
    c.winX = GetInt(L"winX", INT_MIN);
    c.winY = GetInt(L"winY", INT_MIN);
    c.tab                = GetInt(L"tab", c.tab);
    c.macroInfinite      = GetInt(L"macroInfinite", 1) != 0;
    c.macroRepeats       = GetInt(L"macroRepeats", c.macroRepeats);
    c.macroSpeed         = GetInt(L"macroSpeed", c.macroSpeed);
    c.macroRestoreCursor = GetInt(L"macroRestoreCursor", 1) != 0;
}

void ConfigSave(const Config& c) {
    PutInt(L"saved", 1);
    PutInt(L"hours", c.hours);
    PutInt(L"mins",  c.mins);
    PutInt(L"secs",  c.secs);
    PutInt(L"msecs", c.msecs);
    PutInt(L"jitter", c.jitter);
    PutInt(L"button", c.button);
    PutInt(L"kind",   c.kind);
    PutInt(L"infinite", c.infinite ? 1 : 0);
    PutInt(L"repeats",  c.repeats);
    PutInt(L"posMode",  c.posMode);
    PutInt(L"fixedX",   c.fixedX);
    PutInt(L"fixedY",   c.fixedY);
    PutInt(L"trigger",  c.trigger);
    PutInt(L"hkMouse",  c.hotkey.isMouse ? 1 : 0);
    PutInt(L"hkCode",   c.hotkey.code);
    PutInt(L"topmost",  c.topmost ? 1 : 0);
    PutInt(L"trayOnMin", c.trayOnMin ? 1 : 0);
    PutInt(L"expanded",  c.expanded ? 1 : 0);
    PutInt(L"winX", c.winX);
    PutInt(L"winY", c.winY);
    PutInt(L"tab", c.tab);
    PutInt(L"macroInfinite", c.macroInfinite ? 1 : 0);
    PutInt(L"macroRepeats",  c.macroRepeats);
    PutInt(L"macroSpeed",    c.macroSpeed);
    PutInt(L"macroRestoreCursor", c.macroRestoreCursor ? 1 : 0);
}

int IntervalMs(const Config& c) {
    long long ms = (long long)c.hours * 3600000LL + (long long)c.mins * 60000LL
                 + (long long)c.secs * 1000LL + (long long)c.msecs;
    if (ms < 1) ms = 1;                    // 1 ms floor keeps hotkeys and the UI responsive
    if (ms > 86400000LL) ms = 86400000LL;
    return (int)ms;
}

std::wstring AutoMacroPath() {
    std::wstring path = IniPath();
    const size_t dot = path.rfind(L'.');
    if (dot != std::wstring::npos) path.erase(dot);
    path += L".acm";
    return path;
}

std::wstring MouseBtnName(int button) {
    switch (button) {
        case MBTN_RIGHT:  return L"ПКМ";
        case MBTN_MIDDLE: return L"СКМ";
        default:        return L"ЛКМ";
    }
}

std::wstring HotkeyName(const HotkeyBind& hk) {
    if (hk.isMouse) {
        switch (hk.code) {
            case HKM_X1:     return L"Мышь 4 (боковая)";
            case HKM_X2:     return L"Мышь 5 (боковая)";
            case HKM_MIDDLE: return L"Средняя кнопка";
            default:         return L"Мышь";
        }
    }

    UINT vk = (UINT)hk.code;
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    bool extended = (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN ||
                     vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT ||
                     vk == VK_INSERT || vk == VK_DELETE || vk == VK_DIVIDE || vk == VK_NUMLOCK);
    LONG lparam = (LONG)(sc << 16) | (extended ? (1 << 24) : 0);

    wchar_t name[64] = { 0 };
    if (GetKeyNameTextW(lparam, name, 64) > 0) return name;

    wsprintfW(name, L"Код %u", vk);
    return name;
}

// ===========================================================================
//  Click engine
// ===========================================================================
namespace {

std::atomic<bool>      a_running{ false };
std::atomic<long long> a_clicks{ 0 };
std::atomic<int>       a_cpsX10{ 0 };

HANDLE   g_thread = nullptr;
HANDLE   g_stop   = nullptr;
Config   g_cfg;
HWND     g_notify = nullptr;
unsigned g_rng    = 0x9E3779B9u;

unsigned NextRand() {
    unsigned x = g_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g_rng = x;
    return x;
}

void SendClick(const Config& c) {
    if (c.posMode == PM_FIXED) SetCursorPos(c.fixedX, c.fixedY);

    DWORD down, up;
    switch (c.button) {
        case MBTN_RIGHT:  down = MOUSEEVENTF_RIGHTDOWN;  up = MOUSEEVENTF_RIGHTUP;  break;
        case MBTN_MIDDLE: down = MOUSEEVENTF_MIDDLEDOWN; up = MOUSEEVENTF_MIDDLEUP; break;
        default:        down = MOUSEEVENTF_LEFTDOWN;   up = MOUSEEVENTF_LEFTUP;   break;
    }

    INPUT in[4] = {};
    const int n = (c.kind == CK_DOUBLE) ? 4 : 2;
    for (int i = 0; i < n; ++i) {
        in[i].type       = INPUT_MOUSE;
        in[i].mi.dwFlags = (i % 2 == 0) ? down : up;
    }
    SendInput(n, in, sizeof(INPUT));
}

DWORD WINAPI Worker(LPVOID) {
    timeBeginPeriod(1);

    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr,
                                          CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, TRUE, nullptr);

    const int base   = IntervalMs(g_cfg);
    const int jitter = g_cfg.jitter > 0 ? g_cfg.jitter : 0;

    long long done       = 0;
    long long windowHits = 0;
    ULONGLONG windowFrom = GetTickCount64();
    bool      finished   = false;

    while (WaitForSingleObject(g_stop, 0) != WAIT_OBJECT_0) {
        SendClick(g_cfg);
        ++done;
        ++windowHits;
        a_clicks.store(done, std::memory_order_relaxed);

        ULONGLONG now = GetTickCount64();
        if (now - windowFrom >= 400) {
            float cps = (float)windowHits * 1000.0f / (float)(now - windowFrom);
            a_cpsX10.store((int)(cps * 10.0f + 0.5f), std::memory_order_relaxed);
            windowFrom = now;
            windowHits = 0;
        }

        if (!g_cfg.infinite && done >= (long long)g_cfg.repeats) { finished = true; break; }

        int delay = base;
        if (jitter) delay += (int)(NextRand() % (unsigned)(2 * jitter + 1)) - jitter;
        if (delay < 1) delay = 1;

        if (timer) {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)delay * 10000LL;
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
            HANDLE waits[2] = { g_stop, timer };
            if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) == WAIT_OBJECT_0) break;
        } else if (WaitForSingleObject(g_stop, (DWORD)delay) == WAIT_OBJECT_0) {
            break;
        }
    }

    if (timer) CloseHandle(timer);
    timeEndPeriod(1);

    a_cpsX10.store(0);
    a_running.store(false);
    if (g_notify) PostMessageW(g_notify, WM_APP_FINISHED, finished ? 1 : 0, 0);
    return 0;
}

} // namespace

bool engine::Start(const Config& c, HWND notify) {
    if (a_running.load()) return false;

    g_cfg    = c;
    g_notify = notify;
    g_rng   ^= (unsigned)GetTickCount64() | 1u;
    a_clicks.store(0);
    a_cpsX10.store(0);

    if (!g_stop) g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ResetEvent(g_stop);
    if (g_thread) { CloseHandle(g_thread); g_thread = nullptr; }

    a_running.store(true);
    g_thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!g_thread) { a_running.store(false); return false; }
    SetThreadPriority(g_thread, THREAD_PRIORITY_ABOVE_NORMAL);
    return true;
}

void engine::Stop() {
    if (g_stop) SetEvent(g_stop);
    if (g_thread) {
        WaitForSingleObject(g_thread, 2000);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    a_running.store(false);
    a_cpsX10.store(0);
}

bool      engine::Running() { return a_running.load(); }
long long engine::Clicks()  { return a_clicks.load(); }
float     engine::Cps()     { return a_cpsX10.load() / 10.0f; }

// ===========================================================================
//  Global hooks: hotkeys (keyboard + side mouse buttons) and position picking
// ===========================================================================
namespace {

enum HookMode { HM_NORMAL = 0, HM_CAPTURE, HM_PICK, HM_RECORD };

HHOOK      h_mouse  = nullptr;
HHOOK      h_keys   = nullptr;
HWND       h_notify = nullptr;
HotkeyBind h_bind   = { false, VK_F6 };
bool       h_hold   = false;
int        h_mode   = HM_NORMAL;
bool       h_swallowUp  = false;   // eat the button-up that follows a captured press
bool       h_keyLatched = false;   // ignore auto-repeat

LRESULT CALLBACK MouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        MSLLHOOKSTRUCT* m = (MSLLHOOKSTRUCT*)lp;
        if (!(m->flags & LLMHF_INJECTED)) {
            if (h_mode == HM_RECORD) {
                // the bound mouse hotkey stops the recording instead of being recorded
                if (h_bind.isMouse) {
                    int which = 0;
                    if (wp == WM_XBUTTONDOWN)      which = (HIWORD(m->mouseData) == XBUTTON2) ? HKM_X2 : HKM_X1;
                    else if (wp == WM_MBUTTONDOWN) which = HKM_MIDDLE;
                    if (which && which == h_bind.code) {
                        h_swallowUp = true;
                        PostMessageW(h_notify, WM_APP_HOTKEY, 1, 0);
                        return 1;
                    }
                    if ((wp == WM_XBUTTONUP || wp == WM_MBUTTONUP) && h_swallowUp) {
                        h_swallowUp = false;
                        return 1;
                    }
                }
                int  btn  = -1;
                bool down = false;
                switch (wp) {
                    case WM_LBUTTONDOWN: btn = MBTN_LEFT;   down = true; break;
                    case WM_LBUTTONUP:   btn = MBTN_LEFT;                break;
                    case WM_RBUTTONDOWN: btn = MBTN_RIGHT;  down = true; break;
                    case WM_RBUTTONUP:   btn = MBTN_RIGHT;               break;
                    case WM_MBUTTONDOWN: btn = MBTN_MIDDLE; down = true; break;
                    case WM_MBUTTONUP:   btn = MBTN_MIDDLE;              break;
                    default: break;
                }
                if (btn >= 0) macro::Feed(ST_MOUSE, btn, down, m->pt.x, m->pt.y);
                // recorded events still reach the app underneath
            } else if (h_mode == HM_PICK) {
                if (wp == WM_LBUTTONDOWN) {
                    h_mode = HM_NORMAL;
                    h_swallowUp = true;
                    PostMessageW(h_notify, WM_APP_PICKED, (WPARAM)m->pt.x, (LPARAM)m->pt.y);
                    return 1;
                }
                if (wp == WM_RBUTTONDOWN) {
                    h_mode = HM_NORMAL;
                    h_swallowUp = true;
                    PostMessageW(h_notify, WM_APP_PICKCANCEL, 0, 0);
                    return 1;
                }
            } else if (h_swallowUp && (wp == WM_LBUTTONUP || wp == WM_RBUTTONUP ||
                                       wp == WM_XBUTTONUP || wp == WM_MBUTTONUP)) {
                h_swallowUp = false;
                return 1;
            } else if (h_mode == HM_CAPTURE) {
                int captured = 0;
                if (wp == WM_XBUTTONDOWN)      captured = (HIWORD(m->mouseData) == XBUTTON2) ? HKM_X2 : HKM_X1;
                else if (wp == WM_MBUTTONDOWN) captured = HKM_MIDDLE;
                if (captured) {
                    h_mode = HM_NORMAL;
                    h_swallowUp = true;
                    PostMessageW(h_notify, WM_APP_CAPTURED, 1, (LPARAM)captured);
                    return 1;
                }
                if (wp == WM_XBUTTONUP || wp == WM_MBUTTONUP) return 1;
            } else if (h_bind.isMouse) {
                int  which  = 0;
                bool isDown = false;
                if (wp == WM_XBUTTONDOWN || wp == WM_XBUTTONUP) {
                    which  = (HIWORD(m->mouseData) == XBUTTON2) ? HKM_X2 : HKM_X1;
                    isDown = (wp == WM_XBUTTONDOWN);
                } else if (wp == WM_MBUTTONDOWN || wp == WM_MBUTTONUP) {
                    which  = HKM_MIDDLE;
                    isDown = (wp == WM_MBUTTONDOWN);
                }
                if (which && which == h_bind.code) {
                    if (isDown)      PostMessageW(h_notify, WM_APP_HOTKEY, 1, 0);
                    else if (h_hold) PostMessageW(h_notify, WM_APP_HOTKEY, 0, 0);
                    return 1;   // the bound button never reaches other apps
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

LRESULT CALLBACK KeyProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        KBDLLHOOKSTRUCT* k = (KBDLLHOOKSTRUCT*)lp;
        const bool isDown = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
        const bool isUp   = (wp == WM_KEYUP   || wp == WM_SYSKEYUP);

        if (!(k->flags & LLKHF_INJECTED)) {
            if (h_mode == HM_RECORD) {
                if (!h_bind.isMouse && (int)k->vkCode == h_bind.code) {
                    if (isDown) PostMessageW(h_notify, WM_APP_HOTKEY, 1, 0);
                    return 1;   // stop key is not part of the macro
                }
                if (isDown || isUp) macro::Feed(ST_KEY, (int)k->vkCode, isDown, 0, 0);
            } else if (h_mode == HM_CAPTURE) {
                if (isDown) {
                    h_mode = HM_NORMAL;
                    LPARAM out = (k->vkCode == VK_ESCAPE) ? 0 : (LPARAM)k->vkCode;
                    PostMessageW(h_notify, WM_APP_CAPTURED, 0, out);
                }
                return 1;
            }
            if (h_mode == HM_PICK) {
                if (isDown && k->vkCode == VK_ESCAPE) {
                    h_mode = HM_NORMAL;
                    PostMessageW(h_notify, WM_APP_PICKCANCEL, 0, 0);
                    return 1;
                }
            } else if (!h_bind.isMouse && (int)k->vkCode == h_bind.code) {
                if (isDown) {
                    if (!h_keyLatched) {
                        h_keyLatched = true;
                        PostMessageW(h_notify, WM_APP_HOTKEY, 1, 0);
                    }
                    return 1;
                }
                if (isUp) {
                    h_keyLatched = false;
                    if (h_hold) PostMessageW(h_notify, WM_APP_HOTKEY, 0, 0);
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

} // namespace

bool hooks::Install(HWND notify) {
    h_notify = notify;
    HINSTANCE hinst = GetModuleHandleW(nullptr);
    if (!h_mouse) h_mouse = SetWindowsHookExW(WH_MOUSE_LL,    MouseProc, hinst, 0);
    if (!h_keys)  h_keys  = SetWindowsHookExW(WH_KEYBOARD_LL, KeyProc,   hinst, 0);
    return h_mouse && h_keys;
}

void hooks::Uninstall() {
    if (h_mouse) { UnhookWindowsHookEx(h_mouse); h_mouse = nullptr; }
    if (h_keys)  { UnhookWindowsHookEx(h_keys);  h_keys  = nullptr; }
}

void hooks::SetBinding(const HotkeyBind& hk, bool holdMode) {
    h_bind = hk;
    h_hold = holdMode;
    h_keyLatched = false;
}

void hooks::BeginCapture() { h_mode = HM_CAPTURE; }
void hooks::BeginPick()    { h_mode = HM_PICK; }
void hooks::BeginRecord()  { h_mode = HM_RECORD; }
void hooks::Cancel()       { h_mode = HM_NORMAL; }
bool hooks::Capturing()    { return h_mode == HM_CAPTURE; }
bool hooks::Picking()      { return h_mode == HM_PICK; }
