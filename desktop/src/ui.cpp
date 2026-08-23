// Custom-drawn dark UI (GDI+) for AutoClick.
#include "app.h"
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <commdlg.h>
#include <stdio.h>

using namespace Gdiplus;

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWCP_ROUND 2
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif

// ===========================================================================
//  Palette
// ===========================================================================
#define CL(r, g, b) Color(255, (BYTE)(r), (BYTE)(g), (BYTE)(b))

static const Color C_BG        = CL(14, 16, 20);
static const Color C_CARD      = CL(23, 26, 33);
static const Color C_CARD_HOV  = CL(30, 34, 43);
static const Color C_TRACK     = CL(18, 20, 26);
static const Color C_STROKE    = CL(38, 43, 53);
static const Color C_STROKE_HI = CL(60, 68, 84);
static const Color C_TEXT      = CL(233, 236, 242);
static const Color C_MUTED     = CL(124, 132, 148);
static const Color C_DIM       = CL(88, 95, 110);
static const Color C_ACC_A     = CL(79, 124, 255);
static const Color C_ACC_B     = CL(139, 92, 246);
static const Color C_STOP_A    = CL(255, 84, 112);
static const Color C_STOP_B    = CL(225, 29, 72);
static const Color C_OK        = CL(34, 197, 94);
static const Color C_REC       = CL(255, 77, 109);

// ===========================================================================
//  Widget ids
// ===========================================================================
enum {
    ID_NONE = 0,
    ID_MIN, ID_CLOSE,
    ID_TAB_CLICK, ID_TAB_MACRO,
    // click tab
    ID_H, ID_M, ID_S, ID_MS,
    ID_BTN_L, ID_BTN_R, ID_BTN_M,
    ID_KIND_S, ID_KIND_D,
    ID_REP_INF, ID_REP_N, ID_REPN,
    // macro tab
    ID_LIST, ID_REC, ID_MADD, ID_MCLEAR,
    ID_MREP_INF, ID_MREP_N, ID_MREPN,
    ID_SPD_50, ID_SPD_100, ID_SPD_200,
    // shared
    ID_HOTKEY, ID_START, ID_MORE,
    // advanced
    ID_JIT,
    ID_POS_CUR, ID_POS_FIX, ID_X, ID_Y, ID_PICK,
    ID_RESTORE, ID_MSAVE, ID_MLOAD,
    ID_MODE_T, ID_MODE_H,
    ID_TOP, ID_TRAY,
    ID_COUNT
};

static bool IsField(int id) {
    return id == ID_H || id == ID_M || id == ID_S || id == ID_MS ||
           id == ID_REPN || id == ID_MREPN || id == ID_JIT || id == ID_X || id == ID_Y;
}

static void FieldRange(int id, int& lo, int& hi) {
    switch (id) {
        case ID_H:     lo = 0; hi = 99;      break;
        case ID_M:     lo = 0; hi = 59;      break;
        case ID_S:     lo = 0; hi = 59;      break;
        case ID_MS:    lo = 0; hi = 999;     break;
        case ID_REPN:  lo = 1; hi = 9999999; break;
        case ID_MREPN: lo = 1; hi = 9999999; break;
        case ID_JIT:   lo = 0; hi = 5000;    break;
        case ID_X:     lo = -32000; hi = 32000; break;
        case ID_Y:     lo = -32000; hi = 32000; break;
        default:       lo = 0; hi = 999;     break;
    }
}

// ===========================================================================
//  State
// ===========================================================================
static HINSTANCE g_inst   = nullptr;
static HWND      g_hwnd   = nullptr;
static Config    g_cfg;
static float     S        = 1.0f;     // DPI scale
static RECT      R[ID_COUNT];
static bool      Vis[ID_COUNT];
static float     Anim[ID_COUNT];
static int       g_hover  = 0;
static int       g_press  = 0;
static int       g_focus  = 0;
static bool      g_fresh  = false;    // typing replaces the field content
static bool      g_caret  = true;
static bool      g_tracking = false;
static int       g_scroll = 0;        // macro list scroll, in rows
static int       g_targetH = 0;
static float     g_curH    = 0;
static bool      g_trayShown = false;
static long long g_lastResult = -1;   // clicks done by the last finished run
static wchar_t   g_toast[128] = { 0 };
static DWORD     g_toastUntil = 0;
static std::wstring FT[ID_COUNT];     // field text

static Font *fTitle = nullptr, *fUI = nullptr, *fUIb = nullptr, *fSmall = nullptr,
            *fTiny = nullptr, *fNum = nullptr, *fBtn = nullptr, *fIcon = nullptr;

static inline int px(float v) { return (int)(v * S + 0.5f); }

// what the screen picker is currently collecting
enum { PICK_FIXED = 0, PICK_MACRO };
static int g_pickFor = PICK_FIXED;

static bool Busy()      { return engine::Running() || macro::Playing(); }
static bool Recording() { return macro::Recording(); }
static bool Locked()    { return Busy() || Recording(); }

static void Repaint() { InvalidateRect(g_hwnd, nullptr, FALSE); }

static void Toast(const wchar_t* text) {
    lstrcpynW(g_toast, text, 128);
    g_toastUntil = GetTickCount() + 2600;
}

// ===========================================================================
//  Drawing helpers
// ===========================================================================
static RectF RF(const RECT& r) {
    return RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
}

static RectF Inflate(RectF r, REAL d) {
    return RectF(r.X - d, r.Y - d, r.Width + 2 * d, r.Height + 2 * d);
}

static void AddRR(GraphicsPath& p, RectF r, REAL rad) {
    if (rad < 0.5f) { p.AddRectangle(r); return; }
    REAL d = rad * 2;
    if (d > r.Width)  d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}

static void FillRR(Graphics& g, RectF r, REAL rad, const Color& c) {
    GraphicsPath p;
    AddRR(p, r, rad);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

static void StrokeRR(Graphics& g, RectF r, REAL rad, const Color& c, REAL w = 1.0f) {
    GraphicsPath p;
    AddRR(p, RectF(r.X + w / 2, r.Y + w / 2, r.Width - w, r.Height - w), rad);
    Pen pen(c, w);
    g.DrawPath(&pen, &p);
}

static void FillRRGrad(Graphics& g, RectF r, REAL rad, const Color& a, const Color& b) {
    GraphicsPath p;
    AddRR(p, r, rad);
    LinearGradientBrush br(PointF(r.X, r.Y), PointF(r.GetRight(), r.GetBottom()), a, b);
    g.FillPath(&br, &p);
}

static Color Mix(const Color& a, const Color& b, float t) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return Color(255,
                 (BYTE)(a.GetR() + (b.GetR() - a.GetR()) * t),
                 (BYTE)(a.GetG() + (b.GetG() - a.GetG()) * t),
                 (BYTE)(a.GetB() + (b.GetB() - a.GetB()) * t));
}

// fades a colour toward the background when the panel is locked
static Color D(const Color& c) {
    return Locked() ? Mix(C_BG, c, 0.42f) : c;
}

enum { AL_L = 0, AL_C, AL_R };

static void Txt(Graphics& g, const wchar_t* s, Font* f, RectF r, const Color& c, int align = AL_L) {
    StringFormat sf;
    sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetAlignment(align == AL_C ? StringAlignmentCenter :
                    align == AL_R ? StringAlignmentFar : StringAlignmentNear);
    SolidBrush b(c);
    g.DrawString(s, -1, f, r, &sf, &b);
}

static REAL TextW(Graphics& g, const wchar_t* s, Font* f) {
    RectF box;
    StringFormat sf;
    sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    g.MeasureString(s, -1, f, RectF(0, 0, 4000, 200), &sf, &box);
    return box.Width;
}

// ===========================================================================
//  Fields
// ===========================================================================
static int FieldValue(int id) {
    int lo, hi;
    FieldRange(id, lo, hi);
    if (FT[id].empty()) return lo;
    int v = _wtoi(FT[id].c_str());
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return v;
}

static void SetField(int id, int value) {
    int lo, hi;
    FieldRange(id, lo, hi);
    if (value < lo) value = lo;
    if (value > hi) value = hi;
    wchar_t buf[24];
    wsprintfW(buf, L"%d", value);
    FT[id] = buf;
}

static void FieldsFromConfig() {
    SetField(ID_H,     g_cfg.hours);
    SetField(ID_M,     g_cfg.mins);
    SetField(ID_S,     g_cfg.secs);
    SetField(ID_MS,    g_cfg.msecs);
    SetField(ID_REPN,  g_cfg.repeats);
    SetField(ID_MREPN, g_cfg.macroRepeats);
    SetField(ID_JIT,   g_cfg.jitter);
    SetField(ID_X,     g_cfg.fixedX);
    SetField(ID_Y,     g_cfg.fixedY);
}

static void ConfigFromFields() {
    g_cfg.hours        = FieldValue(ID_H);
    g_cfg.mins         = FieldValue(ID_M);
    g_cfg.secs         = FieldValue(ID_S);
    g_cfg.msecs        = FieldValue(ID_MS);
    g_cfg.repeats      = FieldValue(ID_REPN);
    g_cfg.macroRepeats = FieldValue(ID_MREPN);
    g_cfg.jitter       = FieldValue(ID_JIT);
    g_cfg.fixedX       = FieldValue(ID_X);
    g_cfg.fixedY       = FieldValue(ID_Y);
}

static void Blur() {
    if (!g_focus) return;
    int id = g_focus;
    SetField(id, FieldValue(id));
    g_focus = 0;
    ConfigFromFields();
}

// ===========================================================================
//  Layout
// ===========================================================================
static const int WIN_W = 392;

static void Put(int id, int x, int y, int w, int h) {
    SetRect(&R[id], x, y, x + w, y + h);
    Vis[id] = true;
}

static int  g_labelX = 0, g_ctlX = 0, g_ctlW = 0, g_x0 = 0, g_x1 = 0;
static int  g_yInterval = 0, g_yRows[10] = { 0 };
static int  g_statusY = 0, g_listY = 0, g_advY = 0;

struct RowSlot { int y, h; };
static RowSlot g_slot[24];
static int     g_slots = 0;

static int PushRow(int& y, int h, int gap = 10) {
    int at = y;
    if (g_slots < 24) { g_slot[g_slots].y = at; g_slot[g_slots].h = h; ++g_slots; }
    y += h + px((float)gap);
    return at;
}

static int LayoutAll() {
    for (int i = 0; i < ID_COUNT; ++i) { SetRectEmpty(&R[i]); Vis[i] = false; }
    g_slots = 0;

    const int W  = px(WIN_W);
    const int pad = px(20);
    g_x0 = pad;
    g_x1 = W - pad;
    const int cw = g_x1 - g_x0;
    g_labelX = g_x0;
    g_ctlX   = g_x0 + px(112);
    g_ctlW   = g_x1 - g_ctlX;

    const int bs = px(28);
    Put(ID_CLOSE, g_x1 - bs, px(13), bs, bs);
    Put(ID_MIN,   g_x1 - bs * 2 - px(6), px(13), bs, bs);

    int y = px(54);
    Put(ID_TAB_CLICK, g_x0, y, cw / 2, px(34));
    Put(ID_TAB_MACRO, g_x0 + cw / 2, y, cw - cw / 2, px(34));
    y += px(34) + px(18);

    const int rowH = px(36);

    if (g_cfg.tab == TAB_CLICK) {
        y += px(20);                                   // "Интервал" caption
        g_yInterval = y;
        const int gap = px(8);
        const int fw  = (cw - gap * 3) / 4;
        Put(ID_H,  g_x0, y, fw, px(56));
        Put(ID_M,  g_x0 + fw + gap, y, fw, px(56));
        Put(ID_S,  g_x0 + (fw + gap) * 2, y, fw, px(56));
        Put(ID_MS, g_x0 + (fw + gap) * 3, y, g_x1 - (g_x0 + (fw + gap) * 3), px(56));
        y += px(56) + px(16);

        int r1 = PushRow(y, rowH);
        Put(ID_BTN_L, g_ctlX, r1, g_ctlW / 3, rowH);
        Put(ID_BTN_R, g_ctlX + g_ctlW / 3, r1, g_ctlW / 3, rowH);
        Put(ID_BTN_M, g_ctlX + (g_ctlW / 3) * 2, r1, g_ctlW - (g_ctlW / 3) * 2, rowH);

        int r2 = PushRow(y, rowH);
        Put(ID_KIND_S, g_ctlX, r2, g_ctlW / 2, rowH);
        Put(ID_KIND_D, g_ctlX + g_ctlW / 2, r2, g_ctlW - g_ctlW / 2, rowH);

        int r3 = PushRow(y, rowH);
        const int segW = (int)(g_ctlW * 0.58f);
        const int fldW = g_ctlW - segW - px(8);
        Put(ID_REP_INF, g_ctlX, r3, segW / 2, rowH);
        Put(ID_REP_N,   g_ctlX + segW / 2, r3, segW - segW / 2, rowH);
        Put(ID_REPN,    g_ctlX + segW + px(8), r3, fldW, rowH);
    } else {
        y += px(20);                                   // "Действия" caption
        g_listY = y;
        Put(ID_LIST, g_x0, y, cw, px(152));
        y += px(152) + px(12);

        int rb = PushRow(y, px(38), 14);
        const int gap = px(8);
        const int w1  = (int)(cw * 0.38f);
        const int w2  = (int)(cw * 0.34f);
        Put(ID_REC,    g_x0, rb, w1, px(38));
        Put(ID_MADD,   g_x0 + w1 + gap, rb, w2, px(38));
        Put(ID_MCLEAR, g_x0 + w1 + w2 + gap * 2, rb, cw - w1 - w2 - gap * 2, px(38));

        int r1 = PushRow(y, rowH);
        const int segW = (int)(g_ctlW * 0.58f);
        const int fldW = g_ctlW - segW - px(8);
        Put(ID_MREP_INF, g_ctlX, r1, segW / 2, rowH);
        Put(ID_MREP_N,   g_ctlX + segW / 2, r1, segW - segW / 2, rowH);
        Put(ID_MREPN,    g_ctlX + segW + px(8), r1, fldW, rowH);

        int r2 = PushRow(y, rowH);
        Put(ID_SPD_50,  g_ctlX, r2, g_ctlW / 3, rowH);
        Put(ID_SPD_100, g_ctlX + g_ctlW / 3, r2, g_ctlW / 3, rowH);
        Put(ID_SPD_200, g_ctlX + (g_ctlW / 3) * 2, r2, g_ctlW - (g_ctlW / 3) * 2, rowH);
    }

    int rh = PushRow(y, px(38), 16);
    Put(ID_HOTKEY, g_ctlX, rh, g_ctlW, px(38));

    Put(ID_START, g_x0, y, cw, px(52));
    y += px(52) + px(12);

    g_statusY = y;
    y += px(20);

    Put(ID_MORE, g_x0, y, cw, px(30));
    y += px(30);

    if (g_cfg.expanded) {
        y += px(8);
        g_advY = y;

        if (g_cfg.tab == TAB_CLICK) {
            int a1 = PushRow(y, rowH);
            Put(ID_JIT, g_ctlX, a1, px(92), rowH);

            int a2 = PushRow(y, rowH);
            Put(ID_POS_CUR, g_ctlX, a2, g_ctlW / 2, rowH);
            Put(ID_POS_FIX, g_ctlX + g_ctlW / 2, a2, g_ctlW - g_ctlW / 2, rowH);

            if (g_cfg.posMode == PM_FIXED) {
                int a3 = PushRow(y, rowH);
                const int pickW = px(92);
                const int fw2   = (g_ctlW - pickW - px(16)) / 2;
                Put(ID_X,    g_ctlX, a3, fw2, rowH);
                Put(ID_Y,    g_ctlX + fw2 + px(8), a3, fw2, rowH);
                Put(ID_PICK, g_x1 - pickW, a3, pickW, rowH);
            }
        } else {
            int a1 = PushRow(y, rowH);
            Put(ID_MSAVE, g_ctlX, a1, g_ctlW / 2 - px(4), rowH);
            Put(ID_MLOAD, g_ctlX + g_ctlW / 2 + px(4), a1, g_ctlW / 2 - px(4), rowH);

            int a2 = PushRow(y, px(30), 12);
            Put(ID_RESTORE, g_x1 - px(44), a2 + px(3), px(44), px(24));
        }

        int m1 = PushRow(y, rowH);
        Put(ID_MODE_T, g_ctlX, m1, g_ctlW / 2, rowH);
        Put(ID_MODE_H, g_ctlX + g_ctlW / 2, m1, g_ctlW - g_ctlW / 2, rowH);

        int s1 = PushRow(y, px(30), 12);
        Put(ID_TOP, g_x1 - px(44), s1 + px(3), px(44), px(24));

        int s2 = PushRow(y, px(30), 12);
        Put(ID_TRAY, g_x1 - px(44), s2 + px(3), px(44), px(24));
    }

    y += px(18);
    return y;
}

// ===========================================================================
//  Painting
// ===========================================================================
struct SegItem { int id; const wchar_t* label; };

// The whole group shares one rounded track, drawn before any cell content so a
// neighbour can never paint over the previous label.
static void DrawSegs(Graphics& g, const SegItem* items, int n, int selected) {
    RECT u = R[items[0].id];
    for (int i = 1; i < n; ++i) UnionRect(&u, &u, &R[items[i].id]);

    const REAL rad = (REAL)px(10.0f);
    FillRR(g, RF(u), rad, D(C_TRACK));

    for (int i = 0; i < n; ++i) {
        RectF r = RF(R[items[i].id]);
        const bool sel = (i == selected);
        if (sel) {
            RectF pill = Inflate(r, -px(3.0f));
            FillRR(g, pill, rad - px(2.0f), D(C_CARD_HOV));
            StrokeRR(g, pill, rad - px(2.0f), D(Mix(C_CARD_HOV, C_ACC_A, 0.35f)));
        }
        Color tc = sel ? D(C_TEXT) : D(Mix(C_MUTED, C_TEXT, Anim[items[i].id] * 0.6f));
        Txt(g, items[i].label, sel ? fUIb : fUI, r, tc, AL_C);
    }
}

static void DrawField(Graphics& g, int id, const wchar_t* unit) {
    RectF r = RF(R[id]);
    const bool focused = (g_focus == id);
    REAL rad = px(10.0f);

    FillRR(g, r, rad, D(Mix(C_CARD, C_CARD_HOV, Anim[id])));
    StrokeRR(g, r, rad, focused ? D(C_ACC_A) : D(C_STROKE));

    const wchar_t* text = FT[id].c_str();
    const bool tall = (unit != nullptr);
    Font* f = tall ? fNum : fUIb;

    RectF tr = r;
    if (tall) { tr.Y += px(6.0f); tr.Height = r.Height * 0.58f; }

    Txt(g, text, f, tr, D(C_TEXT), AL_C);

    if (tall) {
        RectF ur(r.X, r.GetBottom() - px(20.0f), r.Width, px(16.0f));
        Txt(g, unit, fTiny, ur, D(C_DIM), AL_C);
    }

    if (focused && g_caret) {
        REAL tw = TextW(g, text, f);
        REAL cx = tr.X + tr.Width / 2 + tw / 2 + px(2.0f);
        REAL ch = tall ? px(22.0f) : px(16.0f);
        REAL cy = tr.Y + tr.Height / 2 - ch / 2;
        SolidBrush b(C_ACC_A);
        g.FillRectangle(&b, RectF(cx, cy, px(1.6f), ch));
    }
}

static void DrawGhost(Graphics& g, int id, const wchar_t* label, const Color& textColor) {
    RectF r = RF(R[id]);
    REAL rad = px(10.0f);
    FillRR(g, r, rad, D(Mix(C_CARD, C_CARD_HOV, Anim[id])));
    StrokeRR(g, r, rad, D(Mix(C_STROKE, C_STROKE_HI, Anim[id])));
    Txt(g, label, fUI, r, textColor, AL_C);
}

static void DrawSwitch(Graphics& g, int id, bool on) {
    RectF r = RF(R[id]);
    REAL rad = r.Height / 2;
    Color track = on ? D(Mix(C_ACC_A, C_ACC_B, 0.35f)) : D(C_TRACK);
    FillRR(g, r, rad, track);
    if (!on) StrokeRR(g, r, rad, D(C_STROKE));

    REAL pad = px(3.0f);
    REAL kd  = r.Height - pad * 2;
    REAL kx  = r.X + pad + (r.Width - kd - pad * 2) * Anim[id];
    SolidBrush kb(on ? Color(255, 255, 255, 255) : D(C_MUTED));
    g.FillEllipse(&kb, RectF(kx, r.Y + pad, kd, kd));
}

static void DrawRowLabel(Graphics& g, int slot, const wchar_t* label) {
    if (slot >= g_slots) return;
    RectF r((REAL)g_labelX, (REAL)g_slot[slot].y, (REAL)(g_ctlX - g_labelX - px(8)),
            (REAL)g_slot[slot].h);
    Txt(g, label, fSmall, r, D(C_MUTED), AL_L);
}

static void DrawCaption(Graphics& g, int y, const wchar_t* label, const wchar_t* right = nullptr) {
    RectF r((REAL)g_x0, (REAL)(y - px(22)), (REAL)(g_x1 - g_x0), (REAL)px(18));
    Txt(g, label, fSmall, r, D(C_MUTED), AL_L);
    if (right) Txt(g, right, fTiny, r, D(C_DIM), AL_R);
}

static std::wstring StatusText() {
    wchar_t buf[160];

    if (g_toast[0] && GetTickCount() < g_toastUntil) return g_toast;
    if (hooks::Capturing()) return L"Нажмите клавишу или боковую кнопку мыши";
    if (hooks::Picking())   return L"Кликните в нужной точке · Esc — отмена";

    if (Recording()) {
        wsprintfW(buf, L"● Запись… %d действий · %s — стоп",
                  (int)macro::Count(), HotkeyName(g_cfg.hotkey).c_str());
        return buf;
    }

    if (engine::Running()) {
        swprintf(buf, 160, L"Кликов: %lld   ·   %.1f в секунду",
                 engine::Clicks(), engine::Cps());
        return buf;
    }

    if (macro::Playing()) {
        if (g_cfg.macroInfinite)
            wsprintfW(buf, L"Повтор %d   ·   шаг %d/%d",
                      macro::PlayLoop(), macro::PlayStep(), (int)macro::Count());
        else
            wsprintfW(buf, L"Повтор %d из %d   ·   шаг %d/%d",
                      macro::PlayLoop(), g_cfg.macroRepeats, macro::PlayStep(), (int)macro::Count());
        return buf;
    }

    if (g_lastResult >= 0) {
        swprintf(buf, 160, L"Готово   ·   выполнено %lld", g_lastResult);
        return buf;
    }

    if (g_cfg.tab == TAB_CLICK) {
        int ms = IntervalMs(g_cfg);
        if (ms >= 1000) swprintf(buf, 160, L"Интервал %.2f с   ·   %s", ms / 1000.0,
                                 MouseBtnName(g_cfg.button).c_str());
        else            wsprintfW(buf, L"Интервал %d мс   ·   %s", ms,
                                  MouseBtnName(g_cfg.button).c_str());
        return buf;
    }

    if (macro::Count() == 0) return L"Запишите действия или добавьте автоклик по точке";
    swprintf(buf, 160, L"%d действий   ·   %.1f с", (int)macro::Count(),
             macro::TotalMs() / 1000.0);
    return buf;
}

static void DrawMacroList(Graphics& g) {
    RectF r = RF(R[ID_LIST]);
    REAL rad = px(12.0f);
    FillRR(g, r, rad, C_TRACK);
    StrokeRR(g, r, rad, C_STROKE);

    const int total = (int)macro::Count();
    if (total == 0) {
        Txt(g, L"Пусто — «Запись» или «+ Автоклик»", fSmall, r, C_DIM, AL_C);
        return;
    }

    const REAL rowH  = (REAL)px(26);
    const int  shown = (int)((r.Height - px(10)) / rowH);
    if (g_scroll > total - shown) g_scroll = total - shown;
    if (g_scroll < 0) g_scroll = 0;

    Region old;
    g.GetClip(&old);
    g.SetClip(r);

    for (int i = 0; i < shown && (i + g_scroll) < total; ++i) {
        const int idx = i + g_scroll;
        MacroStep s = macro::At((size_t)idx);
        REAL ry = r.Y + px(5) + i * rowH;

        RectF num(r.X + px(10), ry, (REAL)px(26), rowH);
        wchar_t no[16];
        wsprintfW(no, L"%d", idx + 1);
        Txt(g, no, fTiny, num, C_DIM, AL_L);

        const bool playing = macro::Playing() && macro::PlayStep() == idx + 1;
        RectF body(r.X + px(38), ry, r.Width - px(110), rowH);
        Txt(g, macro::StepText(s).c_str(), fSmall, body, playing ? C_OK : C_TEXT, AL_L);

        wchar_t dl[24];
        wsprintfW(dl, L"%d мс", s.delay);
        RectF dr(r.GetRight() - px(76), ry, (REAL)px(66), rowH);
        Txt(g, dl, fTiny, dr, C_DIM, AL_R);
    }

    g.SetClip(&old, CombineModeReplace);

    if (total > shown) {   // scrollbar
        REAL trackH = r.Height - px(12);
        REAL thumbH = trackH * shown / total;
        if (thumbH < px(20)) thumbH = (REAL)px(20);
        REAL ty = r.Y + px(6) + (trackH - thumbH) * g_scroll / (REAL)(total - shown);
        FillRR(g, RectF(r.GetRight() - px(6), ty, (REAL)px(3), thumbH), px(1.5f), C_STROKE_HI);
    }
}

static void OnPaint(HDC hdc, const RECT& client) {
    const int w = client.right, h = client.bottom;

    HDC     mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);

    Graphics g(mem);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);

    SolidBrush bg(C_BG);
    g.FillRectangle(&bg, Rect(0, 0, w, h));

    // ---- header ----------------------------------------------------------
    {
        const bool live = Busy();
        REAL dotR = (REAL)px(7);
        RectF dot((REAL)g_x0, (REAL)px(22), dotR, dotR);
        SolidBrush db(Recording() ? C_REC : (live ? C_OK : C_STROKE_HI));
        g.FillEllipse(&db, dot);
        if (live || Recording()) {
            Color glow = Recording() ? C_REC : C_OK;
            SolidBrush gb(Color(60, glow.GetR(), glow.GetG(), glow.GetB()));
            g.FillEllipse(&gb, Inflate(dot, px(4.0f)));
        }

        RectF tr((REAL)(g_x0 + px(16)), (REAL)px(12), (REAL)px(200), (REAL)px(28));
        Txt(g, L"AutoClick", fTitle, tr, C_TEXT, AL_L);

        // window buttons
        for (int i = 0; i < 2; ++i) {
            const int id = i ? ID_CLOSE : ID_MIN;
            RectF br = RF(R[id]);
            if (Anim[id] > 0.01f) {
                Color hl = (id == ID_CLOSE) ? Color((BYTE)(200 * Anim[id]), 232, 60, 90)
                                            : Color((BYTE)(150 * Anim[id]), 60, 66, 82);
                FillRR(g, br, px(8.0f), hl);
            }
            Txt(g, id == ID_CLOSE ? L"" : L"", fIcon, br,
                Mix(C_MUTED, C_TEXT, Anim[id]), AL_C);
        }
    }

    // ---- tabs ------------------------------------------------------------
    {
        const SegItem it[] = { { ID_TAB_CLICK, L"Клики" }, { ID_TAB_MACRO, L"Макрос" } };
        DrawSegs(g, it, 2, g_cfg.tab == TAB_CLICK ? 0 : 1);
    }

    int slot = 0;
    if (g_cfg.tab == TAB_CLICK) {
        DrawCaption(g, g_yInterval, L"ИНТЕРВАЛ");
        DrawField(g, ID_H,  L"часы");
        DrawField(g, ID_M,  L"мин");
        DrawField(g, ID_S,  L"сек");
        DrawField(g, ID_MS, L"мс");

        DrawRowLabel(g, slot++, L"Кнопка");
        {
            const SegItem it[] = { { ID_BTN_L, L"Левая" }, { ID_BTN_R, L"Правая" },
                                   { ID_BTN_M, L"Средняя" } };
            DrawSegs(g, it, 3, g_cfg.button);
        }

        DrawRowLabel(g, slot++, L"Клик");
        {
            const SegItem it[] = { { ID_KIND_S, L"Одиночный" }, { ID_KIND_D, L"Двойной" } };
            DrawSegs(g, it, 2, g_cfg.kind);
        }

        DrawRowLabel(g, slot++, L"Повторы");
        {
            const SegItem it[] = { { ID_REP_INF, L"Всегда" }, { ID_REP_N, L"Счётчик" } };
            DrawSegs(g, it, 2, g_cfg.infinite ? 0 : 1);
        }
        DrawField(g, ID_REPN, nullptr);
    } else {
        wchar_t right[64];
        swprintf(right, 64, L"%.1f с", macro::TotalMs() / 1000.0);
        DrawCaption(g, g_listY, L"ДЕЙСТВИЯ", macro::Count() ? right : nullptr);
        DrawMacroList(g);

        // record button
        {
            RectF r = RF(R[ID_REC]);
            REAL rad = px(11.0f);
            if (Recording()) {
                FillRRGrad(g, r, rad, C_REC, C_STOP_B);
                Txt(g, L"Остановить", fUIb, r, Color(255, 255, 255, 255), AL_C);
            } else {
                FillRR(g, r, rad, Mix(C_CARD, C_CARD_HOV, Anim[ID_REC]));
                StrokeRR(g, r, rad, Mix(C_STROKE, C_REC, 0.35f + 0.3f * Anim[ID_REC]));
                SolidBrush rb(C_REC);
                REAL dr = px(9.0f);
                g.FillEllipse(&rb, RectF(r.X + px(13), r.Y + r.Height / 2 - dr / 2, dr, dr));
                RectF tr(r.X + px(26), r.Y, r.Width - px(32), r.Height);
                Txt(g, L"Запись", fUIb, tr, C_TEXT, AL_C);
            }
        }
        DrawGhost(g, ID_MADD, L"+ Автоклик", D(Mix(C_TEXT, C_ACC_A, 0.35f)));
        DrawGhost(g, ID_MCLEAR, L"Очистить", D(C_MUTED));
        ++slot;                       // the record row carries no label

        DrawRowLabel(g, slot++, L"Повторы");
        {
            const SegItem it[] = { { ID_MREP_INF, L"Всегда" }, { ID_MREP_N, L"Счётчик" } };
            DrawSegs(g, it, 2, g_cfg.macroInfinite ? 0 : 1);
        }
        DrawField(g, ID_MREPN, nullptr);

        DrawRowLabel(g, slot++, L"Скорость");
        {
            const SegItem it[] = { { ID_SPD_50, L"0.5×" }, { ID_SPD_100, L"1×" },
                                   { ID_SPD_200, L"2×" } };
            DrawSegs(g, it, 3, g_cfg.macroSpeed == 50 ? 0 : (g_cfg.macroSpeed == 200 ? 2 : 1));
        }
    }

    // ---- hotkey ----------------------------------------------------------
    {
        DrawRowLabel(g, slot++, L"Клавиша");
        RectF r = RF(R[ID_HOTKEY]);
        REAL rad = px(10.0f);
        const bool cap = hooks::Capturing();
        FillRR(g, r, rad, Mix(C_CARD, C_CARD_HOV, Anim[ID_HOTKEY]));
        StrokeRR(g, r, rad, cap ? C_ACC_A : Mix(C_STROKE, C_STROKE_HI, Anim[ID_HOTKEY]));
        Txt(g, cap ? L"Ждём нажатия…" : HotkeyName(g_cfg.hotkey).c_str(),
            fUIb, r, cap ? C_ACC_A : C_TEXT, AL_C);
    }

    // ---- start button ----------------------------------------------------
    {
        RectF r = RF(R[ID_START]);
        REAL rad = px(13.0f);
        const bool on = Busy();
        Color a = on ? C_STOP_A : C_ACC_A;
        Color b = on ? C_STOP_B : C_ACC_B;
        float lift = Anim[ID_START] * (g_press == ID_START ? 0.0f : 0.12f);
        a = Mix(a, Color(255, 255, 255, 255), lift);
        b = Mix(b, Color(255, 255, 255, 255), lift);

        SolidBrush glow(Color(40, a.GetR(), a.GetG(), a.GetB()));
        GraphicsPath gp;
        AddRR(gp, Inflate(r, px(3.0f)), rad + px(3.0f));
        g.FillPath(&glow, &gp);

        FillRRGrad(g, r, rad, a, b);

        wchar_t label[96];
        const wchar_t* verb = on ? L"СТОП" : (g_cfg.tab == TAB_CLICK ? L"СТАРТ" : L"ЗАПУСК");
        wsprintfW(label, L"%s   ·   %s", verb, HotkeyName(g_cfg.hotkey).c_str());
        Txt(g, label, fBtn, r, Color(255, 255, 255, 255), AL_C);
    }

    // ---- status ----------------------------------------------------------
    {
        RectF r((REAL)g_x0, (REAL)g_statusY, (REAL)(g_x1 - g_x0), (REAL)px(20));
        Color c = C_MUTED;
        if (Recording()) c = C_REC;
        else if (Busy()) c = C_OK;
        Txt(g, StatusText().c_str(), fSmall, r, c, AL_C);
    }

    // ---- "more" toggle ---------------------------------------------------
    {
        RectF r = RF(R[ID_MORE]);
        Color c = Mix(C_DIM, C_TEXT, Anim[ID_MORE]);
        REAL tw = TextW(g, L"Дополнительно", fSmall);
        REAL cx = r.X + r.Width / 2;
        RectF tr(cx - tw / 2 - px(8), r.Y, tw + px(2), r.Height);
        Txt(g, L"Дополнительно", fSmall, tr, c, AL_L);
        RectF ir(tr.GetRight() + px(2), r.Y, (REAL)px(18), r.Height);
        Txt(g, g_cfg.expanded ? L"" : L"", fIcon, ir, c, AL_L);
    }

    // ---- advanced --------------------------------------------------------
    if (g_cfg.expanded) {
        SolidBrush line(C_STROKE);
        g.FillRectangle(&line, RectF((REAL)g_x0, (REAL)(g_advY - px(12)),
                                     (REAL)(g_x1 - g_x0), 1.0f));

        if (g_cfg.tab == TAB_CLICK) {
            DrawRowLabel(g, slot++, L"Разброс ±");
            DrawField(g, ID_JIT, nullptr);
            RectF ur((REAL)(R[ID_JIT].right + px(8)), (REAL)R[ID_JIT].top,
                     (REAL)px(40), (REAL)(R[ID_JIT].bottom - R[ID_JIT].top));
            Txt(g, L"мс", fSmall, ur, D(C_DIM), AL_L);

            DrawRowLabel(g, slot++, L"Позиция");
            {
                const SegItem it[] = { { ID_POS_CUR, L"Курсор" }, { ID_POS_FIX, L"Точка" } };
                DrawSegs(g, it, 2, g_cfg.posMode);
            }

            if (g_cfg.posMode == PM_FIXED) {
                DrawRowLabel(g, slot++, L"X / Y");
                DrawField(g, ID_X, nullptr);
                DrawField(g, ID_Y, nullptr);
                DrawGhost(g, ID_PICK, L"Указать", D(C_TEXT));
            }
        } else {
            DrawRowLabel(g, slot++, L"Макрос");
            DrawGhost(g, ID_MSAVE, L"Сохранить", D(C_TEXT));
            DrawGhost(g, ID_MLOAD, L"Загрузить", D(C_TEXT));

            DrawRowLabel(g, slot++, L"Вернуть курсор");
            DrawSwitch(g, ID_RESTORE, g_cfg.macroRestoreCursor);
        }

        DrawRowLabel(g, slot++, L"Режим");
        {
            const SegItem it[] = { { ID_MODE_T, L"Переключение" }, { ID_MODE_H, L"Удержание" } };
            DrawSegs(g, it, 2, g_cfg.trigger);
        }

        DrawRowLabel(g, slot++, L"Поверх окон");
        DrawSwitch(g, ID_TOP, g_cfg.topmost);

        DrawRowLabel(g, slot++, L"Прятать в трей");
        DrawSwitch(g, ID_TRAY, g_cfg.trayOnMin);
    }

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

// ===========================================================================
//  Hover tips: what the control does, plus a concrete example
// ===========================================================================
struct Tip {
    int             id;
    const wchar_t*  title;
    const wchar_t*  body;
    const wchar_t*  example;
};

static const Tip kTips[] = {
{ ID_TAB_CLICK, L"Автокликер",
  L"Повторяет одиночный клик с постоянным интервалом, пока вы его не остановите.",
  L"Пример: 100 мс — ровно 10 кликов в секунду." },
{ ID_TAB_MACRO, L"Макросы",
  L"Записывает ваши настоящие клики и нажатия клавиш вместе с паузами и повторяет всю последовательность. Кнопку, по которой нужно много кликов, не надо щёлкать сто раз — добавьте её кнопкой «+ Автоклик» одним шагом.",
  L"Пример: открыть меню → автоклик по кнопке ×100 → закрыть, и гонять это по кругу." },

{ ID_H,  L"Часы",
  L"Часть интервала между кликами. Колесо мыши и стрелки ↑↓ меняют значение, с Shift — шагом 10.",
  L"Пример: 1 час — клик раз в час, чтобы не уходил статус «отошёл»." },
{ ID_M,  L"Минуты",
  L"Часть интервала между кликами. Складывается с остальными полями.",
  L"Пример: 5 минут — периодически обновлять страницу." },
{ ID_S,  L"Секунды",
  L"Часть интервала между кликами. Складывается с остальными полями.",
  L"Пример: 1 с 500 мс — клик раз в полторы секунды." },
{ ID_MS, L"Миллисекунды",
  L"Самая точная часть интервала: 1000 мс = 1 секунда. Минимум — 1 мс.",
  L"Пример: 50 мс ≈ 20 кликов в секунду; 20 мс ≈ 50 кликов в секунду." },

{ ID_BTN_L, L"Левая кнопка",
  L"Кликер будет нажимать левую кнопку мыши — обычный клик.",
  L"Пример: кликеры-игры, подтверждение диалогов, сбор ресурсов." },
{ ID_BTN_R, L"Правая кнопка",
  L"Кликер будет нажимать правую кнопку мыши.",
  L"Пример: в играх — атака второй рукой или открытие контекстного меню." },
{ ID_BTN_M, L"Средняя кнопка",
  L"Кликер будет нажимать колесо мыши.",
  L"Пример: закрывать вкладки в браузере или открывать ссылки в новых." },

{ ID_KIND_S, L"Одиночный клик",
  L"Одно нажатие и отпускание кнопки за раз.",
  L"Подходит для большинства задач." },
{ ID_KIND_D, L"Двойной клик",
  L"Два клика подряд без паузы — система распознаёт их как двойной щелчок.",
  L"Пример: открывать файлы или выделять слова двойным щелчком." },

{ ID_REP_INF, L"Без остановки",
  L"Кликер работает бесконечно, пока вы не нажмёте горячую клавишу ещё раз.",
  L"Пример: фарм в игре, пока вы не вернётесь." },
{ ID_REP_N, L"По счётчику",
  L"Кликер сам остановится, сделав столько кликов, сколько указано в поле справа.",
  L"Пример: 100 — ровно сто кликов и стоп." },
{ ID_REPN, L"Сколько кликов сделать",
  L"Работает вместе с режимом «Счётчик». Колесо мыши меняет значение.",
  L"Пример: 500 — кликер выключится после пятисотого клика." },

{ ID_HOTKEY, L"Горячая клавиша",
  L"Нажмите сюда, а затем любую клавишу или боковую кнопку мыши — она станет переключателем. Работает поверх других программ и в играх.",
  L"Пример: назначьте «Мышь 4» — большой палец запускает и останавливает кликер, не отрываясь от игры." },
{ ID_START, L"Запуск и остановка",
  L"То же самое, что горячая клавиша. Во время работы настройки блокируются.",
  L"Совет: окно можно свернуть в трей — кликер продолжит работать." },
{ ID_MORE, L"Дополнительные настройки",
  L"Разброс интервала, клик в заданной точке, режим удержания, поведение окна.",
  L"Открывается и закрывается одним щелчком." },

{ ID_JIT, L"Случайный разброс",
  L"К каждому интервалу прибавляется случайное число миллисекунд от −N до +N, чтобы клики не шли идеально ровно.",
  L"Пример: интервал 100 мс и разброс 25 → реальные паузы 75–125 мс." },
{ ID_POS_CUR, L"Клик под курсором",
  L"Кликер жмёт там, где в этот момент находится мышь. Курсор остаётся полностью в вашем управлении.",
  L"Пример: навели на кнопку — пошли клики; отвели — кликает в другом месте." },
{ ID_POS_FIX, L"Клик в заданной точке",
  L"Перед каждым кликом курсор сам переносится в точку X/Y.",
  L"Пример: жать кнопку в углу окна, пока вы работаете в другом месте экрана." },
{ ID_X, L"Координата X",
  L"Пиксели от левого края экрана. Проще всего нажать «Указать» и щёлкнуть по нужному месту.",
  L"Пример: 960 — середина экрана шириной 1920." },
{ ID_Y, L"Координата Y",
  L"Пиксели от верхнего края экрана. Проще всего нажать «Указать» и щёлкнуть по нужному месту.",
  L"Пример: 540 — середина экрана высотой 1080." },
{ ID_PICK, L"Указать точку мышью",
  L"Окно станет полупрозрачным — щёлкните в нужном месте экрана, и координаты подставятся сами. Esc или правая кнопка — отмена.",
  L"Самый быстрый способ задать точку." },

{ ID_MODE_T, L"Режим переключения",
  L"Первое нажатие горячей клавиши запускает кликер, второе — останавливает.",
  L"Пример: нажали «Мышь 4» — пошло, нажали ещё раз — встало." },
{ ID_MODE_H, L"Режим удержания",
  L"Кликер работает только пока клавиша зажата, и сразу останавливается при отпускании.",
  L"Пример: в шутере держите боковую кнопку — идёт автоклик, отпустили — прекратился." },
{ ID_TOP, L"Поверх других окон",
  L"Окно всегда остаётся сверху и не прячется за браузером или игрой.",
  L"Пример: видеть счётчик кликов, не сворачивая игру (в оконном режиме)." },
{ ID_TRAY, L"Прятать в трей",
  L"При сворачивании окно уходит в область уведомлений рядом с часами. Горячая клавиша продолжает работать.",
  L"Правый клик по значку в трее — меню запуска и выхода." },

{ ID_LIST, L"Записанные действия",
  L"Номер шага, само действие и пауза перед ним. Колесо мыши прокручивает список, Ctrl + колесо меняет число кликов у шага «Автоклик» (с Shift — сразу на 100).",
  L"Пример строки: Автоклик ЛКМ 640 × 420 ×100." },
{ ID_REC, L"Запись макроса",
  L"Нажмите и выполняйте обычные действия мышью и клавиатурой — они запишутся вместе с настоящими паузами. Остановка — горячей клавишей.",
  L"Пример: записать вход в меню и покупку предмета, а потом повторить это 50 раз." },
{ ID_MADD, L"Автоклик по точке",
  L"Не нужно щёлкать одно и то же сто раз при записи: нажмите сюда, укажите кнопку на экране — и она добавится одним шагом, который сам отстучит по ней нужное число кликов. Настройки берутся со вкладки «Клики»: кнопка мыши, интервал и счётчик повторов. Число кликов потом меняется Ctrl + колесом прямо в списке.",
  L"Пример: записали открытие меню, добавили «Автоклик» по кнопке «Купить» ×100 — и весь макрос повторяется целиком." },
{ ID_MCLEAR, L"Очистить",
  L"Удаляет все записанные действия.",
  L"Перед записью нового макроса очищать не обязательно — запись начинается с чистого списка." },
{ ID_MREP_INF, L"Повторять всегда",
  L"Макрос крутится по кругу, пока вы не остановите его горячей клавишей.",
  L"Пример: бесконечный цикл сбора ресурсов." },
{ ID_MREP_N, L"Заданное число повторов",
  L"Макрос проиграется столько раз, сколько указано в поле справа, и остановится.",
  L"Пример: 10 — десять полных проходов." },
{ ID_MREPN, L"Сколько раз повторить",
  L"Число полных проходов макроса. Колесо мыши меняет значение.",
  L"Пример: 25 — двадцать пять повторов подряд." },
{ ID_SPD_50, L"Половинная скорость",
  L"Все паузы удваиваются — макрос идёт вдвое медленнее записанного.",
  L"Пример: если программа не успевает прогрузиться между шагами." },
{ ID_SPD_100, L"Обычная скорость",
  L"Паузы точно такие, какими были при записи.",
  L"Безопасный вариант по умолчанию." },
{ ID_SPD_200, L"Двойная скорость",
  L"Все паузы уменьшаются вдвое — макрос идёт быстрее.",
  L"Пример: ускорить длинную рутину, если интерфейс успевает отвечать." },
{ ID_MSAVE, L"Сохранить макрос",
  L"Записывает последовательность в файл .acm, чтобы вернуться к ней позже.",
  L"Пример: держать отдельные файлы под разные игры или задачи." },
{ ID_MLOAD, L"Загрузить макрос",
  L"Открывает ранее сохранённый файл .acm и заменяет текущий список.",
  L"Пример: подгрузить макрос, записанный вчера." },
{ ID_RESTORE, L"Вернуть курсор",
  L"После проигрывания макроса мышь вернётся туда, где была до запуска.",
  L"Удобно, если макрос уводит курсор в другой угол экрана." },

{ ID_MIN,   L"Свернуть", L"Прячет окно. Если включено «Прятать в трей», окно уйдёт к часам.",
  L"Кликер и горячая клавиша продолжают работать." },
{ ID_CLOSE, L"Закрыть", L"Полностью закрывает программу и останавливает кликер.",
  L"Настройки сохраняются автоматически." },
};

static HWND       g_tipWnd = nullptr;
static const Tip* g_curTip = nullptr;
static int        g_tipFor = 0;

static const Tip* FindTip(int id) {
    for (size_t i = 0; i < sizeof(kTips) / sizeof(kTips[0]); ++i)
        if (kTips[i].id == id) return &kTips[i];
    return nullptr;
}

static void HideTip() {
    g_curTip = nullptr;
    g_tipFor = 0;
    if (g_tipWnd) ShowWindow(g_tipWnd, SW_HIDE);
}

// NOTE: the layout box must be passed as RectF - a SizeF argument silently binds
// to the PointF (origin) overload, which measures the string unwrapped.
static SizeF MeasureBlock(Graphics& g, const wchar_t* s, Font* f, REAL maxW) {
    RectF box;
    StringFormat sf;
    sf.SetTrimming(StringTrimmingNone);
    g.MeasureString(s, -1, f, RectF(0, 0, maxW, 4000.0f), &sf, &box);
    return SizeF(box.Width, box.Height + 2.0f);
}

static void ShowTip(int id) {
    const Tip* tip = FindTip(id);
    if (!tip || !g_tipWnd) return;

    const REAL pad  = (REAL)px(14);
    const REAL maxW = (REAL)px(290);

    SizeF sTitle, sBody, sEx;
    HDC screen = GetDC(nullptr);
    {
        Graphics g(screen);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        sTitle = MeasureBlock(g, tip->title,   fUIb,   maxW);
        sBody  = MeasureBlock(g, tip->body,    fSmall, maxW);
        sEx    = MeasureBlock(g, tip->example, fTiny,  maxW);
    }
    ReleaseDC(nullptr, screen);

    REAL contentW = sTitle.Width;
    if (sBody.Width > contentW) contentW = sBody.Width;
    if (sEx.Width   > contentW) contentW = sEx.Width;
    if (contentW > maxW) contentW = maxW;

    const int w = (int)(contentW + pad * 2 + 1);
    const int h = (int)(sTitle.Height + px(6) + sBody.Height + px(9) + sEx.Height + pad * 2 + 1);

    POINT c;
    GetCursorPos(&c);
    int x = c.x + px(18);
    int y = c.y + px(24);

    HMONITOR mon = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    if (GetMonitorInfoW(mon, &mi)) {
        if (x + w > mi.rcWork.right)  x = mi.rcWork.right - w - px(4);
        if (y + h > mi.rcWork.bottom) y = c.y - h - px(12);
        if (x < mi.rcWork.left) x = mi.rcWork.left + px(4);
        if (y < mi.rcWork.top)  y = mi.rcWork.top + px(4);
    }

    g_curTip = tip;
    g_tipFor = id;
    SetWindowPos(g_tipWnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_tipWnd, nullptr, TRUE);
}

static LRESULT CALLBACK TipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        HDC     mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);

        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

        RectF full(0, 0, (REAL)rc.right, (REAL)rc.bottom);
        FillRR(g, full, (REAL)px(10), Color(255, 28, 32, 41));
        StrokeRR(g, full, (REAL)px(10), Color(255, 58, 65, 82));

        if (g_curTip) {
            const REAL pad = (REAL)px(14);
            const REAL w   = full.Width - pad * 2;
            REAL y = pad;

            StringFormat sf;
            sf.SetTrimming(StringTrimmingNone);

            SizeF s = MeasureBlock(g, g_curTip->title, fUIb, w);
            SolidBrush b1(C_TEXT);
            g.DrawString(g_curTip->title, -1, fUIb, RectF(pad, y, w, s.Height), &sf, &b1);
            y += s.Height + px(6);

            s = MeasureBlock(g, g_curTip->body, fSmall, w);
            SolidBrush b2(Color(255, 176, 183, 198));
            g.DrawString(g_curTip->body, -1, fSmall, RectF(pad, y, w, s.Height), &sf, &b2);
            y += s.Height + px(9);

            s = MeasureBlock(g, g_curTip->example, fTiny, w);
            SolidBrush bar(Mix(C_ACC_A, C_ACC_B, 0.4f));
            g.FillRectangle(&bar, RectF(pad, y + px(2), (REAL)px(2), s.Height - px(4)));
            SolidBrush b3(Mix(C_MUTED, C_ACC_A, 0.45f));
            g.DrawString(g_curTip->example, -1, fTiny,
                         RectF(pad + px(9), y, w - px(9), s.Height), &sf, &b3);
        }

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void CreateTipWindow() {
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_DROPSHADOW;
    wc.lpfnWndProc   = TipProc;
    wc.hInstance     = g_inst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"AutoClickTip";
    RegisterClassExW(&wc);

    g_tipWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST |
                                   WS_EX_TRANSPARENT,
                               wc.lpszClassName, L"", WS_POPUP,
                               0, 0, 10, 10, g_hwnd, nullptr, g_inst, nullptr);
    if (g_tipWnd) {
        DWORD corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(g_tipWnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    }
}

// ===========================================================================
//  Window plumbing
// ===========================================================================
static void MakeFonts() {
    delete fTitle; delete fUI; delete fUIb; delete fSmall;
    delete fTiny;  delete fNum; delete fBtn; delete fIcon;

    fTitle = new Font(L"Segoe UI Semibold", (REAL)px(15.5f), FontStyleRegular, UnitPixel);
    fUI    = new Font(L"Segoe UI",          (REAL)px(13.0f), FontStyleRegular, UnitPixel);
    fUIb   = new Font(L"Segoe UI Semibold", (REAL)px(13.0f), FontStyleRegular, UnitPixel);
    fSmall = new Font(L"Segoe UI",          (REAL)px(12.0f), FontStyleRegular, UnitPixel);
    fTiny  = new Font(L"Segoe UI",          (REAL)px(10.5f), FontStyleRegular, UnitPixel);
    fNum   = new Font(L"Segoe UI Semibold", (REAL)px(22.0f), FontStyleRegular, UnitPixel);
    fBtn   = new Font(L"Segoe UI Semibold", (REAL)px(14.5f), FontStyleRegular, UnitPixel);
    fIcon  = new Font(L"Segoe MDL2 Assets", (REAL)px(10.0f), FontStyleRegular, UnitPixel);
}

static void Relayout(bool animate = true) {
    g_targetH = LayoutAll();
    if (!animate) {
        g_curH = (REAL)g_targetH;
        SetWindowPos(g_hwnd, nullptr, 0, 0, px(WIN_W), g_targetH,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    Repaint();
}

static void ApplyTopmost() {
    SetWindowPos(g_hwnd, g_cfg.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void TrayAdd() {
    if (g_trayShown) return;
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd   = g_hwnd;
    nid.uID    = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_APP_TRAY;
    nid.hIcon  = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    lstrcpynW(nid.szTip, L"AutoClick", 128);
    Shell_NotifyIconW(NIM_ADD, &nid);
    g_trayShown = true;
}

static void TrayRemove() {
    if (!g_trayShown) return;
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd   = g_hwnd;
    nid.uID    = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayShown = false;
}

static void RestoreFromTray() {
    ShowWindow(g_hwnd, SW_SHOW);
    ShowWindow(g_hwnd, SW_RESTORE);
    SetForegroundWindow(g_hwnd);
    TrayRemove();
}

static void SetLayeredAlpha(BYTE a) {
    LONG ex = GetWindowLongW(g_hwnd, GWL_EXSTYLE);
    if (a == 255) {
        if (ex & WS_EX_LAYERED) {
            SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
            RedrawWindow(g_hwnd, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
        }
        return;
    }
    if (!(ex & WS_EX_LAYERED)) SetWindowLongW(g_hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    SetLayeredWindowAttributes(g_hwnd, 0, a, LWA_ALPHA);
}

// ---- actions --------------------------------------------------------------
static void StopAll() {
    if (engine::Running()) engine::Stop();
    if (macro::Playing())  macro::StopPlay();
    Repaint();
}

static void StartAction() {
    Blur();
    if (Recording()) return;

    hooks::SetBinding(g_cfg.hotkey, g_cfg.trigger == TM_HOLD);
    g_lastResult = -1;

    if (g_cfg.tab == TAB_CLICK) {
        engine::Start(g_cfg, g_hwnd);
    } else {
        if (macro::Count() == 0) { Toast(L"Сначала запишите макрос"); Repaint(); return; }
        macro::Play(g_cfg, g_hwnd);
    }
    ConfigSave(g_cfg);
    Repaint();
}

static void ToggleRun() { Busy() ? StopAll() : StartAction(); }

static void StopRecord() {
    if (!Recording()) return;
    macro::EndRecord();
    hooks::Cancel();
    RECT wr;
    GetWindowRect(g_hwnd, &wr);
    macro::DropTrailingInside(wr);
    g_scroll = 1 << 20;      // clamped while drawing
    Repaint();
}

static void StartRecord() {
    if (Busy()) return;
    Blur();
    macro::Clear();
    g_scroll = 0;
    macro::BeginRecord(g_hwnd);
    hooks::SetBinding(g_cfg.hotkey, false);
    hooks::BeginRecord();
    Repaint();
}

static void BrowseMacro(bool save) {
    wchar_t path[MAX_PATH] = L"macro.acm";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = L"Макрос AutoClick (*.acm)\0*.acm\0Все файлы\0*.*\0";
    ofn.lpstrFile   = path;
    ofn.nMaxFile    = MAX_PATH;
    ofn.lpstrDefExt = L"acm";
    ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR |
                (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST);

    const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (!ok) return;

    if (save) Toast(macro::Save(path) ? L"Макрос сохранён" : L"Не удалось сохранить");
    else {
        if (macro::Load(path)) { g_scroll = 0; Toast(L"Макрос загружен"); }
        else                     Toast(L"Не удалось открыть файл");
    }
    Repaint();
}

static void Activate(int id) {
    if (Locked() && id != ID_START && id != ID_MIN && id != ID_CLOSE && id != ID_MORE &&
        id != ID_TOP && id != ID_TRAY && id != ID_REC) {
        return;
    }

    switch (id) {
        case ID_CLOSE: PostMessageW(g_hwnd, WM_CLOSE, 0, 0); return;
        case ID_MIN:   ShowWindow(g_hwnd, SW_MINIMIZE); return;

        case ID_TAB_CLICK: Blur(); g_cfg.tab = TAB_CLICK; Relayout(); break;
        case ID_TAB_MACRO: Blur(); g_cfg.tab = TAB_MACRO; Relayout(); break;

        case ID_BTN_L: g_cfg.button = MBTN_LEFT;   break;
        case ID_BTN_R: g_cfg.button = MBTN_RIGHT;  break;
        case ID_BTN_M: g_cfg.button = MBTN_MIDDLE; break;

        case ID_KIND_S: g_cfg.kind = CK_SINGLE; break;
        case ID_KIND_D: g_cfg.kind = CK_DOUBLE; break;

        case ID_REP_INF: g_cfg.infinite = true;  break;
        case ID_REP_N:   g_cfg.infinite = false; g_focus = ID_REPN; g_fresh = true; break;

        case ID_MREP_INF: g_cfg.macroInfinite = true;  break;
        case ID_MREP_N:   g_cfg.macroInfinite = false; g_focus = ID_MREPN; g_fresh = true; break;

        case ID_SPD_50:  g_cfg.macroSpeed = 50;  break;
        case ID_SPD_100: g_cfg.macroSpeed = 100; break;
        case ID_SPD_200: g_cfg.macroSpeed = 200; break;

        case ID_REC:
            if (Recording()) StopRecord();
            else if (!Busy()) StartRecord();
            break;
        case ID_MADD:
            Blur();
            g_pickFor = PICK_MACRO;
            hooks::BeginPick();
            SetLayeredAlpha(110);
            break;
        case ID_MCLEAR: macro::Clear(); g_scroll = 0; break;
        case ID_MSAVE:  BrowseMacro(true);  break;
        case ID_MLOAD:  BrowseMacro(false); break;

        case ID_HOTKEY:
            Blur();
            hooks::BeginCapture();
            break;

        case ID_START: ToggleRun(); return;
        case ID_MORE:  Blur(); g_cfg.expanded = !g_cfg.expanded; Relayout(); break;

        case ID_POS_CUR: g_cfg.posMode = PM_CURSOR; Relayout(); break;
        case ID_POS_FIX: g_cfg.posMode = PM_FIXED;  Relayout(); break;
        case ID_PICK:
            Blur();
            g_pickFor = PICK_FIXED;
            hooks::BeginPick();
            SetLayeredAlpha(110);
            break;

        case ID_MODE_T: g_cfg.trigger = TM_TOGGLE; hooks::SetBinding(g_cfg.hotkey, false); break;
        case ID_MODE_H: g_cfg.trigger = TM_HOLD;   hooks::SetBinding(g_cfg.hotkey, true);  break;

        case ID_RESTORE: g_cfg.macroRestoreCursor = !g_cfg.macroRestoreCursor; break;
        case ID_TOP:     g_cfg.topmost = !g_cfg.topmost; ApplyTopmost(); break;
        case ID_TRAY:    g_cfg.trayOnMin = !g_cfg.trayOnMin; break;

        default:
            if (IsField(id)) { g_focus = id; g_fresh = true; }
            break;
    }

    ConfigFromFields();
    ConfigSave(g_cfg);
    Repaint();
}

// index of the macro row under the cursor, or -1
static int RowAt(POINT p) {
    if (!Vis[ID_LIST] || !PtInRect(&R[ID_LIST], p)) return -1;
    const int rowH = px(26);
    int row = (p.y - (R[ID_LIST].top + px(5))) / rowH;
    if (row < 0) return -1;
    row += g_scroll;
    return (row < (int)macro::Count()) ? row : -1;
}

static int HitTest(POINT p) {
    for (int i = 1; i < ID_COUNT; ++i)
        if (Vis[i] && PtInRect(&R[i], p)) return i;
    return ID_NONE;
}

static void ShowTrayMenu() {
    POINT p;
    GetCursorPos(&p);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 100, L"Показать");
    AppendMenuW(m, MF_STRING, 101, Busy() ? L"Остановить" : L"Запустить");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 102, L"Выход");
    SetForegroundWindow(g_hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, g_hwnd, nullptr);
    DestroyMenu(m);

    if (cmd == 100) RestoreFromTray();
    else if (cmd == 101) ToggleRun();
    else if (cmd == 102) PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        S = GetDpiForWindow(hwnd) / 96.0f;
        MakeFonts();
        FieldsFromConfig();
        Relayout(false);

        DWORD corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        COLORREF border = RGB(38, 43, 53);
        DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));

        CreateTipWindow();
        hooks::Install(hwnd);
        hooks::SetBinding(g_cfg.hotkey, g_cfg.trigger == TM_HOLD);
        ApplyTopmost();

        SetTimer(hwnd, 1, 16, nullptr);    // animation
        SetTimer(hwnd, 2, 120, nullptr);   // live stats
        SetTimer(hwnd, 3, 530, nullptr);   // caret
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        OnPaint(hdc, rc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_TIMER:
        if (wp == 1) {
            bool dirty = false;
            for (int i = 1; i < ID_COUNT; ++i) {
                float target = 0.0f;
                if (i == ID_TOP)          target = g_cfg.topmost ? 1.0f : 0.0f;
                else if (i == ID_TRAY)    target = g_cfg.trayOnMin ? 1.0f : 0.0f;
                else if (i == ID_RESTORE) target = g_cfg.macroRestoreCursor ? 1.0f : 0.0f;
                else                      target = (g_hover == i) ? 1.0f : 0.0f;

                float d = target - Anim[i];
                if (d > 0.004f || d < -0.004f) { Anim[i] += d * 0.28f; dirty = true; }
                else if (Anim[i] != target)    { Anim[i] = target; dirty = true; }
            }
            float dh = g_targetH - g_curH;
            if (dh > 0.6f || dh < -0.6f) {
                g_curH += dh * 0.3f;
                SetWindowPos(hwnd, nullptr, 0, 0, px(WIN_W), (int)(g_curH + 0.5f),
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                dirty = true;
            } else if (g_curH != (float)g_targetH) {
                g_curH = (float)g_targetH;
                SetWindowPos(hwnd, nullptr, 0, 0, px(WIN_W), g_targetH,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                dirty = true;
            }
            if (dirty) Repaint();
        } else if (wp == 2) {
            if (Busy() || Recording() || g_toast[0]) {
                if (g_toast[0] && GetTickCount() >= g_toastUntil) g_toast[0] = 0;
                Repaint();
            }
        } else if (wp == 3) {
            if (g_focus) { g_caret = !g_caret; Repaint(); }
        } else if (wp == 4) {
            KillTimer(hwnd, 4);
            if (g_hover) ShowTip(g_hover);
        }
        return 0;

    case WM_MOUSEMOVE: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int id = HitTest(p);
        if (id != g_hover) {
            g_hover = id;
            KillTimer(hwnd, 4);
            if (g_tipFor != id) HideTip();
            if (FindTip(id)) SetTimer(hwnd, 4, 380, nullptr);
            Repaint();
        }
        if (!g_tracking) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            g_tracking = true;
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        g_tracking = false;
        g_hover = 0;
        KillTimer(hwnd, 4);
        HideTip();
        Repaint();
        return 0;

    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        g_press = HitTest(p);
        KillTimer(hwnd, 4);
        HideTip();
        if (g_press == ID_NONE || (!IsField(g_press) && g_focus)) Blur();
        if (hooks::Capturing() && g_press != ID_HOTKEY) hooks::Cancel();
        Repaint();
        return 0;
    }

    case WM_LBUTTONUP: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int id = HitTest(p);
        if (id && id == g_press) Activate(id);
        g_press = 0;
        Repaint();
        return 0;
    }

    case WM_MOUSEWHEEL: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &p);
        int id = HitTest(p);
        int delta = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1;
        if (id == ID_LIST) {
            // Ctrl+wheel over an autoclick row changes how many clicks it fires
            if ((GetKeyState(VK_CONTROL) & 0x8000) && !Locked()) {
                const int row = RowAt(p);
                if (row >= 0) {
                    MacroStep s = macro::At((size_t)row);
                    if (s.type == ST_AUTO) {
                        const int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 100 : 10;
                        macro::SetCount((size_t)row, s.count + delta * step);
                        Repaint();
                        return 0;
                    }
                }
            }
            g_scroll -= delta * 2;
            if (g_scroll < 0) g_scroll = 0;
            Repaint();
        } else if (IsField(id) && !Locked()) {
            int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
            SetField(id, FieldValue(id) + delta * step);
            ConfigFromFields();
            ConfigSave(g_cfg);
            Repaint();
        }
        return 0;
    }

    case WM_CHAR: {
        if (!g_focus) return 0;
        wchar_t ch = (wchar_t)wp;
        if (ch >= L'0' && ch <= L'9') {
            if (g_fresh) { FT[g_focus].clear(); g_fresh = false; }
            if (FT[g_focus].size() < 8) FT[g_focus] += ch;
            Repaint();
        } else if (ch == L'-' && (g_focus == ID_X || g_focus == ID_Y)) {
            if (g_fresh) { FT[g_focus].clear(); g_fresh = false; }
            if (FT[g_focus].empty()) FT[g_focus] += ch;
            Repaint();
        } else if (ch == 8) {          // backspace
            if (g_fresh) { FT[g_focus].clear(); g_fresh = false; }
            else if (!FT[g_focus].empty()) FT[g_focus].erase(FT[g_focus].size() - 1);
            Repaint();
        } else if (ch == 13 || ch == 27) {
            Blur();
            ConfigSave(g_cfg);
            Repaint();
        }
        return 0;
    }

    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) {
            if (hooks::Capturing() || hooks::Picking()) { hooks::Cancel(); SetLayeredAlpha(255); }
            else Blur();
            Repaint();
            return 0;
        }
        if (!g_focus) return 0;
        if (wp == VK_UP || wp == VK_DOWN) {
            int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
            SetField(g_focus, FieldValue(g_focus) + (wp == VK_UP ? step : -step));
            g_fresh = false;
            ConfigFromFields();
            Repaint();
        } else if (wp == VK_TAB) {
            int next = g_focus;
            for (int i = 0; i < ID_COUNT; ++i) {
                next = (next + 1) % ID_COUNT;
                if (IsField(next) && Vis[next]) break;
            }
            Blur();
            g_focus = next;
            g_fresh = true;
            Repaint();
        }
        return 0;
    }

    case WM_APP_HOTKEY:
        if (Recording()) { if (wp == 1) StopRecord(); return 0; }
        if (g_cfg.trigger == TM_TOGGLE) { if (wp == 1) ToggleRun(); }
        else { if (wp == 1) StartAction(); else StopAll(); }
        return 0;

    case WM_APP_CAPTURED:
        if (lp != 0) {
            g_cfg.hotkey.isMouse = (wp == 1);
            g_cfg.hotkey.code    = (int)lp;
            hooks::SetBinding(g_cfg.hotkey, g_cfg.trigger == TM_HOLD);
            ConfigSave(g_cfg);
            Toast(L"Клавиша назначена");
        }
        Repaint();
        return 0;

    case WM_APP_PICKED: {
        SetLayeredAlpha(255);
        const int pickedX = (int)(LONG)wp;
        const int pickedY = (int)(LONG)lp;

        if (g_pickFor == PICK_MACRO) {
            g_pickFor = PICK_FIXED;
            MacroStep s = {};
            s.type     = ST_AUTO;
            s.code     = g_cfg.button;
            s.x        = pickedX;
            s.y        = pickedY;
            s.delay    = macro::Count() ? 300 : 0;
            s.count    = g_cfg.infinite ? 100 : g_cfg.repeats;
            s.interval = IntervalMs(g_cfg);
            macro::Add(s);
            g_scroll = 1 << 20;

            wchar_t msg[96];
            wsprintfW(msg, L"Автоклик ×%d каждые %d мс", s.count, s.interval);
            Toast(msg);
            Repaint();
            return 0;
        }

        g_cfg.posMode = PM_FIXED;
        g_cfg.fixedX  = pickedX;
        g_cfg.fixedY  = pickedY;
        SetField(ID_X, g_cfg.fixedX);
        SetField(ID_Y, g_cfg.fixedY);
        ConfigSave(g_cfg);
        Toast(L"Точка выбрана");
        Relayout();
        return 0;
    }

    case WM_APP_PICKCANCEL:
        g_pickFor = PICK_FIXED;
        SetLayeredAlpha(255);
        Repaint();
        return 0;

    case WM_APP_FINISHED:
        g_lastResult = engine::Clicks();
        engine::Stop();
        Repaint();
        return 0;

    case WM_APP_MACRODONE:
        macro::StopPlay();
        g_lastResult = -1;
        Toast(L"Макрос завершён");
        Repaint();
        return 0;

    case WM_APP_RECSTEP:
        g_scroll = 1 << 20;
        Repaint();
        return 0;

    case WM_APP_TRAY:
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) RestoreFromTray();
        else if (lp == WM_RBUTTONUP) ShowTrayMenu();
        return 0;

    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) HideTip();
        if (wp == SIZE_MINIMIZED && g_cfg.trayOnMin) {
            TrayAdd();
            ShowWindow(hwnd, SW_HIDE);
        }
        return 0;

    case WM_NCHITTEST: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &p);
        if (p.y < px(50) && HitTest(p) == ID_NONE) return HTCAPTION;
        return HTCLIENT;
    }

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            if (IsField(g_hover))      SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
            else if (g_hover != ID_NONE && g_hover != ID_LIST)
                                       SetCursor(LoadCursorW(nullptr, IDC_HAND));
            else                       SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
        break;

    case WM_DPICHANGED: {
        S = HIWORD(wp) / 96.0f;
        MakeFonts();
        RECT* sug = (RECT*)lp;
        g_targetH = LayoutAll();
        g_curH    = (float)g_targetH;
        SetWindowPos(hwnd, nullptr, sug->left, sug->top, px(WIN_W), g_targetH,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        Repaint();
        return 0;
    }

    case WM_MOVE: {
        HideTip();
        RECT wr;
        GetWindowRect(hwnd, &wr);
        if (!IsIconic(hwnd)) { g_cfg.winX = wr.left; g_cfg.winY = wr.top; }
        return 0;
    }

    case WM_CLOSE:
        StopAll();
        StopRecord();
        Blur();
        ConfigSave(g_cfg);
        macro::Save(AutoMacroPath().c_str());
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        hooks::Uninstall();
        TrayRemove();
        if (g_tipWnd) { DestroyWindow(g_tipWnd); g_tipWnd = nullptr; }
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        KillTimer(hwnd, 3);
        KillTimer(hwnd, 4);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    g_inst = inst;

    // one instance only - bring the existing window up instead
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"AutoClick.SingleInstance.v1");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND prev = FindWindowW(L"AutoClickWindow", nullptr);
        if (prev) { ShowWindow(prev, SW_SHOW); ShowWindow(prev, SW_RESTORE); SetForegroundWindow(prev); }
        return 0;
    }

    GdiplusStartupInput gsi;
    ULONG_PTR gdiplusToken = 0;
    GdiplusStartup(&gdiplusToken, &gsi, nullptr);

    ConfigLoad(g_cfg);
    macro::Load(AutoMacroPath().c_str());   // the macro survives a restart

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = inst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm       = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"AutoClickWindow";
    RegisterClassExW(&wc);

    const UINT dpi = GetDpiForSystem();
    const float scale = dpi / 96.0f;
    int w = (int)(WIN_W * scale), h = (int)(520 * scale);
    int x = g_cfg.winX, y = g_cfg.winY;
    if (x == INT_MIN || y == INT_MIN) {
        x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
        y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    }

    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"AutoClick",
                                WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                                x, y, w, h, nullptr, nullptr, inst, nullptr);
    if (!hwnd) return 1;

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    GdiplusShutdown(gdiplusToken);
    if (mutex) CloseHandle(mutex);
    return 0;
}
