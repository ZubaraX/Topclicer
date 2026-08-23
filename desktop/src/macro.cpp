// Macro recorder and player: records real mouse/keyboard actions with their
// timings and replays them through SendInput.
#include "app.h"
#include <atomic>
#include <stdio.h>
#include <mmsystem.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace {

const size_t kMaxSteps = 20000;

std::vector<MacroStep> g_steps;
CRITICAL_SECTION       g_cs;
bool                   g_csReady = false;

std::atomic<bool> a_recording{ false };
std::atomic<bool> a_playing{ false };
std::atomic<int>  a_loop{ 0 };
std::atomic<int>  a_step{ 0 };

HWND      g_recNotify  = nullptr;
HWND      g_playNotify = nullptr;
ULONGLONG g_lastEvent  = 0;

HANDLE g_thread = nullptr;
HANDLE g_stop   = nullptr;
Config g_cfg;

struct Guard {
    Guard()  { if (g_csReady) EnterCriticalSection(&g_cs); }
    ~Guard() { if (g_csReady) LeaveCriticalSection(&g_cs); }
};

bool IsExtendedKey(int vk) {
    switch (vk) {
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
        case VK_HOME: case VK_END:   case VK_PRIOR: case VK_NEXT:
        case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
        case VK_RCONTROL: case VK_RMENU:
            return true;
        default:
            return false;
    }
}

void MouseFlags(int button, bool down, DWORD& flag) {
    switch (button) {
        case MBTN_RIGHT:  flag = down ? MOUSEEVENTF_RIGHTDOWN  : MOUSEEVENTF_RIGHTUP;  break;
        case MBTN_MIDDLE: flag = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
        default:        flag = down ? MOUSEEVENTF_LEFTDOWN   : MOUSEEVENTF_LEFTUP;   break;
    }
}

void ApplyStep(const MacroStep& s) {
    INPUT in = {};
    if (s.type == ST_MOUSE) {
        SetCursorPos(s.x, s.y);
        DWORD flag = 0;
        MouseFlags(s.code, s.down, flag);
        in.type       = INPUT_MOUSE;
        in.mi.dwFlags = flag;
    } else {
        in.type       = INPUT_KEYBOARD;
        in.ki.wVk     = (WORD)s.code;
        in.ki.wScan   = (WORD)MapVirtualKeyW((UINT)s.code, MAPVK_VK_TO_VSC);
        in.ki.dwFlags = (s.down ? 0 : KEYEVENTF_KEYUP) |
                        (IsExtendedKey(s.code) ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    SendInput(1, &in, sizeof(INPUT));
}

// Releases everything the macro pressed but never released (e.g. stopped mid-way).
void ReleasePending(std::vector<MacroStep>& pending) {
    for (size_t i = pending.size(); i-- > 0;) {
        MacroStep s = pending[i];
        s.down = false;
        ApplyStep(s);
    }
    pending.clear();
}

bool WaitOrStop(int ms, HANDLE timer) {
    if (ms <= 0) return false;
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)ms * 10000LL;
        SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        HANDLE waits[2] = { g_stop, timer };
        return WaitForMultipleObjects(2, waits, FALSE, INFINITE) == WAIT_OBJECT_0;
    }
    return WaitForSingleObject(g_stop, (DWORD)ms) == WAIT_OBJECT_0;
}

DWORD WINAPI PlayWorker(LPVOID) {
    timeBeginPeriod(1);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr,
                                          CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, TRUE, nullptr);

    POINT restore = {};
    GetCursorPos(&restore);

    const int speed = (g_cfg.macroSpeed > 0) ? g_cfg.macroSpeed : 100;
    std::vector<MacroStep> pending;
    bool stopped = false;

    for (int loop = 1; !stopped; ++loop) {
        if (!g_cfg.macroInfinite && loop > g_cfg.macroRepeats) break;
        a_loop.store(loop);

        size_t count = macro::Count();
        for (size_t i = 0; i < count; ++i) {
            MacroStep s = macro::At(i);
            int wait = (int)((long long)s.delay * 100 / speed);
            if (WaitOrStop(wait, timer)) { stopped = true; break; }
            if (WaitForSingleObject(g_stop, 0) == WAIT_OBJECT_0) { stopped = true; break; }

            a_step.store((int)i + 1);

            if (s.type == ST_AUTO) {
                // one step, many clicks - the autoclicker built into the macro
                const int shots = (s.count > 0) ? s.count : 1;
                const int gap   = (int)((long long)(s.interval > 0 ? s.interval : 1) * 100 / speed);
                for (int k = 0; k < shots; ++k) {
                    MacroStep down = s; down.type = ST_MOUSE; down.down = true;
                    MacroStep up   = s; up.type   = ST_MOUSE; up.down   = false;
                    ApplyStep(down);
                    ApplyStep(up);
                    if (k + 1 < shots && WaitOrStop(gap, timer)) { stopped = true; break; }
                }
                if (stopped) break;
                continue;
            }

            ApplyStep(s);

            if (s.down) {
                pending.push_back(s);
            } else {
                for (size_t k = pending.size(); k-- > 0;) {
                    if (pending[k].type == s.type && pending[k].code == s.code) {
                        pending.erase(pending.begin() + (ptrdiff_t)k);
                        break;
                    }
                }
            }
        }
    }

    ReleasePending(pending);
    if (g_cfg.macroRestoreCursor) SetCursorPos(restore.x, restore.y);

    if (timer) CloseHandle(timer);
    timeEndPeriod(1);

    a_playing.store(false);
    if (g_playNotify) PostMessageW(g_playNotify, WM_APP_MACRODONE, 0, 0);
    return 0;
}

} // namespace

// ---------------------------------------------------------------------------

void macro::Clear() {
    if (!g_csReady) { InitializeCriticalSection(&g_cs); g_csReady = true; }
    Guard g;
    g_steps.clear();
}

size_t macro::Count() {
    Guard g;
    return g_steps.size();
}

MacroStep macro::At(size_t i) {
    Guard g;
    if (i < g_steps.size()) return g_steps[i];
    MacroStep empty = {};
    return empty;
}

void macro::Add(const MacroStep& s) {
    if (!g_csReady) { InitializeCriticalSection(&g_cs); g_csReady = true; }
    Guard g;
    if (g_steps.size() < kMaxSteps) g_steps.push_back(s);
}

void macro::SetCount(size_t i, int count) {
    Guard g;
    if (i < g_steps.size() && g_steps[i].type == ST_AUTO) {
        if (count < 1) count = 1;
        if (count > 1000000) count = 1000000;
        g_steps[i].count = count;
    }
}

long long macro::TotalMs() {
    Guard g;
    long long total = 0;
    for (size_t i = 0; i < g_steps.size(); ++i) {
        total += g_steps[i].delay;
        if (g_steps[i].type == ST_AUTO)
            total += (long long)g_steps[i].count * g_steps[i].interval;
    }
    return total;
}

void macro::Feed(int type, int code, bool down, int x, int y) {
    if (!a_recording.load()) return;

    ULONGLONG now = GetTickCount64();
    int delay = 0;
    if (g_lastEvent != 0) {
        ULONGLONG diff = now - g_lastEvent;
        delay = (diff > 600000ULL) ? 600000 : (int)diff;   // cap a single pause at 10 min
    }
    g_lastEvent = now;

    MacroStep s = {};
    s.type  = type;
    s.code  = code;
    s.down  = down;
    s.x     = x;
    s.y     = y;
    s.delay = delay;
    Add(s);

    if (g_recNotify) PostMessageW(g_recNotify, WM_APP_RECSTEP, 0, 0);
}

void macro::BeginRecord(HWND notify) {
    g_recNotify = notify;
    g_lastEvent = 0;
    a_recording.store(true);
}

void macro::EndRecord() {
    a_recording.store(false);
}

bool macro::Recording() { return a_recording.load(); }

bool macro::Play(const Config& c, HWND notify) {
    if (a_playing.load() || Count() == 0) return false;

    g_cfg        = c;
    g_playNotify = notify;
    a_loop.store(0);
    a_step.store(0);

    if (!g_stop) g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ResetEvent(g_stop);
    if (g_thread) { CloseHandle(g_thread); g_thread = nullptr; }

    a_playing.store(true);
    g_thread = CreateThread(nullptr, 0, PlayWorker, nullptr, 0, nullptr);
    if (!g_thread) { a_playing.store(false); return false; }
    SetThreadPriority(g_thread, THREAD_PRIORITY_ABOVE_NORMAL);
    return true;
}

void macro::StopPlay() {
    if (g_stop) SetEvent(g_stop);
    if (g_thread) {
        WaitForSingleObject(g_thread, 3000);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    a_playing.store(false);
}

bool macro::Playing()  { return a_playing.load(); }
int  macro::PlayLoop() { return a_loop.load(); }
int  macro::PlayStep() { return a_step.load(); }

void macro::DropTrailingInside(const RECT& screenRect) {
    Guard g;
    while (!g_steps.empty()) {
        const MacroStep& s = g_steps.back();
        if (s.type != ST_MOUSE) break;
        POINT p = { s.x, s.y };
        if (!PtInRect(&screenRect, p)) break;
        g_steps.pop_back();
    }
}

bool macro::Save(const wchar_t* path) {
    FILE* f = _wfopen(path, L"w");
    if (!f) return false;
    fprintf(f, "ACMACRO 2\n");
    size_t n = Count();
    for (size_t i = 0; i < n; ++i) {
        MacroStep s = At(i);
        const char kind = (s.type == ST_MOUSE) ? 'M' : (s.type == ST_KEY ? 'K' : 'A');
        fprintf(f, "%c %d %d %d %d %d %d %d\n", kind,
                s.code, s.down ? 1 : 0, s.x, s.y, s.delay, s.count, s.interval);
    }
    fclose(f);
    return true;
}

bool macro::Load(const wchar_t* path) {
    FILE* f = _wfopen(path, L"r");
    if (!f) return false;

    char header[32] = { 0 };
    int  version = 0;
    if (fscanf(f, "%31s %d", header, &version) != 2 || strcmp(header, "ACMACRO") != 0) {
        fclose(f);
        return false;
    }

    Clear();
    char kind = 0;
    int  code, down, x, y, delay, count, interval;

    if (version >= 2) {
        while (fscanf(f, " %c %d %d %d %d %d %d %d",
                      &kind, &code, &down, &x, &y, &delay, &count, &interval) == 8) {
            MacroStep s = {};
            s.type     = (kind == 'M') ? ST_MOUSE : (kind == 'K' ? ST_KEY : ST_AUTO);
            s.code     = code;
            s.down     = down != 0;
            s.x        = x;
            s.y        = y;
            s.delay    = delay;
            s.count    = count;
            s.interval = interval;
            Add(s);
        }
    } else {
        while (fscanf(f, " %c %d %d %d %d %d", &kind, &code, &down, &x, &y, &delay) == 6) {
            MacroStep s = {};
            s.type  = (kind == 'M') ? ST_MOUSE : ST_KEY;
            s.code  = code;
            s.down  = down != 0;
            s.x     = x;
            s.y     = y;
            s.delay = delay;
            Add(s);
        }
    }

    fclose(f);
    return true;
}

std::wstring macro::StepText(const MacroStep& s) {
    wchar_t buf[128];
    if (s.type == ST_AUTO) {
        wsprintfW(buf, L"Автоклик %s   %d × %d   ×%d",
                  MouseBtnName(s.code).c_str(), s.x, s.y, s.count);
        return buf;
    }
    if (s.type == ST_MOUSE) {
        wsprintfW(buf, L"%s %s   %d × %d", MouseBtnName(s.code).c_str(),
                  s.down ? L"↓" : L"↑", s.x, s.y);
    } else {
        HotkeyBind hk = { false, s.code };
        wsprintfW(buf, L"%s %s", HotkeyName(hk).c_str(), s.down ? L"↓" : L"↑");
    }
    return buf;
}
