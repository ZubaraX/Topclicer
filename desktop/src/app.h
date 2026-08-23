// AutoClick - lightweight native Win32 auto clicker with a macro recorder.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>

// ---- custom messages -------------------------------------------------------
#define WM_APP_HOTKEY      (WM_APP + 1)  // wParam: 1 = pressed, 0 = released
#define WM_APP_CAPTURED    (WM_APP + 2)  // wParam: 1 = mouse / 0 = key, lParam: code (0 = cancelled)
#define WM_APP_PICKED      (WM_APP + 3)  // wParam: x, lParam: y
#define WM_APP_PICKCANCEL  (WM_APP + 4)
#define WM_APP_FINISHED    (WM_APP + 5)  // clicker stopped after the requested repeats
#define WM_APP_TRAY        (WM_APP + 6)
#define WM_APP_MACRODONE   (WM_APP + 7)  // macro playback finished
#define WM_APP_RECSTEP     (WM_APP + 8)  // a step was recorded (repaint the list)

enum MouseBtn  { MBTN_LEFT = 0, MBTN_RIGHT, MBTN_MIDDLE };
enum ClickKind { CK_SINGLE = 0, CK_DOUBLE };
enum PosMode   { PM_CURSOR = 0, PM_FIXED };
enum TrigMode  { TM_TOGGLE = 0, TM_HOLD };
enum Tab       { TAB_CLICK = 0, TAB_MACRO };

// hotkey codes used when HotkeyBind::isMouse is set
enum { HKM_X1 = 1, HKM_X2 = 2, HKM_MIDDLE = 3 };

struct HotkeyBind {
    bool isMouse;
    int  code;      // virtual key, or HKM_* for mouse buttons
};

struct Config {
    int  tab;                        // Tab
    int  hours, mins, secs, msecs;   // click interval
    int  jitter;                     // random spread, +/- ms
    int  button;                     // MouseBtn
    int  kind;                       // ClickKind
    bool infinite;
    int  repeats;
    int  posMode;                    // PosMode
    int  fixedX, fixedY;
    int  trigger;                    // TrigMode
    HotkeyBind hotkey;
    bool topmost;
    bool trayOnMin;
    bool expanded;                   // "more options" panel open
    int  winX, winY;                 // last window position (INT_MIN = center)
    // macro
    bool macroInfinite;
    int  macroRepeats;
    int  macroSpeed;                 // percent: 50 / 100 / 200
    bool macroRestoreCursor;
};

void         ConfigDefaults(Config& c);
void         ConfigLoad(Config& c);
void         ConfigSave(const Config& c);
int          IntervalMs(const Config& c);
std::wstring AutoMacroPath();    // where the current macro is kept between runs
std::wstring HotkeyName(const HotkeyBind& hk);
std::wstring MouseBtnName(int button);

namespace engine {
    bool      Start(const Config& c, HWND notify);
    void      Stop();
    bool      Running();
    long long Clicks();
    float     Cps();
}

// ---- macro recorder / player ----------------------------------------------
// ST_AUTO is a whole autoclicker packed into one step: click the same spot
// `count` times, `interval` ms apart, instead of recording the click over and over.
enum StepType { ST_MOUSE = 0, ST_KEY, ST_AUTO };

struct MacroStep {
    int  type;      // StepType
    int  code;      // MouseBtn for ST_MOUSE / ST_AUTO, virtual key for ST_KEY
    bool down;
    int  x, y;      // screen position (mouse steps)
    int  delay;     // ms to wait before this step
    int  count;     // ST_AUTO: how many clicks
    int  interval;  // ST_AUTO: ms between those clicks
};

namespace macro {
    void       Clear();
    size_t     Count();
    MacroStep  At(size_t i);
    void       Add(const MacroStep& s);
    void       SetCount(size_t i, int count);   // tweak an ST_AUTO step in place
    long long  TotalMs();

    void Feed(int type, int code, bool down, int x, int y);   // called from the hooks
    void BeginRecord(HWND notify);
    void EndRecord();
    bool Recording();

    bool Play(const Config& c, HWND notify);
    void StopPlay();
    bool Playing();
    int  PlayLoop();     // 1-based iteration counter
    int  PlayStep();     // 1-based step counter

    void DropTrailingInside(const RECT& screenRect);   // drop clicks made on our own window
    bool Save(const wchar_t* path);
    bool Load(const wchar_t* path);
    std::wstring StepText(const MacroStep& s);
}

namespace hooks {
    bool Install(HWND notify);
    void Uninstall();
    void SetBinding(const HotkeyBind& hk, bool holdMode);
    void BeginCapture();
    void BeginPick();
    void BeginRecord();
    void Cancel();
    bool Capturing();
    bool Picking();
}
