#ifndef FFRS_CRYSTAL_UI_H
#define FFRS_CRYSTAL_UI_H

#include "ffrs_ue5_core.h"
#include "ffrs_state.h"
#include "ffrs_assets_data.h"
#include "neoru_gdiplus_ui.h"
#include "neoru_fullscreen_guard.h"
#include "neoru_wow_fx.h"
#include <math.h>

/* =========================================================================
 * FINAL FANTASY RESONANCE - Bespoke "Кристальная Скрижаль Резонанса" UI
 *   F1 / L3+R3 : Full Crystal Tablet (1120x680 logical, 5 tabs, [RU | EN])
 *   F2         : Compact Right-Edge Sapphire Battle Dock (300x484 logical)
 * ========================================================================= */

#define FFRS_TABLET_W 1120
#define FFRS_TABLET_H 680
#define FFRS_DOCK_W   300
#define FFRS_DOCK_H   484
#define WM_NEORU_GAMETHREAD (WM_APP + 0x57)
#define WM_NEORU_TOGGLE_VIEW (WM_APP + 0x58)
#define WM_NEORU_HOTKEY_CMD  (WM_APP + 0x59)
#define WM_NEORU_NAV_KEY     (WM_APP + 0x5A)

/* Engine callbacks implemented in winhttp_proxy.cpp */
static void FfrsOnInit(void);
static void FfrsOnUeReady(void);
static void FfrsOnGameThreadCmd(int cmdId, int arg);
static void FfrsOnPeriodicTick(bool viewOpen);
static void FfrsSaveIniIfEnabled(void);
static void FfrsSaveIniForce(void);
static void FfrsOpenUrlSafe(const wchar_t* url);
static void FfrsEnsureGameHwndHooked(void);

/* Global state shared with winhttp_proxy.cpp */
static FfrsModState g_st = {};
static HWND g_gameHwnd = NULL;
static WNDPROC volatile g_origGameWndProc = NULL;
static uint32_t g_lastUeInitAttemptMs = 0;
static int g_ueInitFailures = 0;
static HWND g_ovlHwnd = NULL;
static NeoruGp g_gp = {};
static NeoruFullscreenGuard g_fsGuard = {};
static neoru_wow::NeoruShellCache g_tabletShell;
static neoru_wow::NeoruShellCache g_dockShell;
static neoru_wow::NeoruRevealAnim g_reveal;
static neoru_wow::NeoruParticlePool<24> g_particles;
static neoru_wow::NeoruPerfTelemetry g_perf;

static void* g_logoImg = NULL;
static void* g_fTitle = NULL;
static void* g_fSec = NULL;
static void* g_fTab = NULL;
static void* g_fRow = NULL;
static void* g_fRowBold = NULL;
static void* g_fSmall = NULL;
static void* g_fMini = NULL;
static float g_fontScaleBuilt = 0.0f;

static FfrsViewMode g_viewMode = FFRS_VIEW_CLOSED;
static FfrsTabId g_tab = FFRS_TAB_BATTLE;
static int g_selRow = 0;
static int g_hoverRow = -1;
static int g_hoverTab = -1;
static int g_hoverBtn = -1;
static bool g_searchFocused = false;
static bool g_userMovedTablet = false;
static bool g_userMovedDock = false;
static int g_tabletX = 120, g_tabletY = 70;
static int g_dockX = 1580, g_dockY = 260;
static float g_curScale = 1.0f;
static bool g_dragging = false;
static POINT g_dragOffset = {0, 0};
static DWORD g_lastTickMs = 0;
static float g_crystalPulse = 0.0f;
#if NEORU_EN_ONLY
static wchar_t g_statusLine[180] = L"Ready · F1 Tablet · F2 Quick Dock · Alt+0 Reset";
#else
static wchar_t g_statusLine[180] = L"Готово к работе · F1 Скрижаль · F2 Быстрая панель · Alt+0 сброс";
#endif

static FfrsSpawnerRow g_spawnerCache[FFRS_VISION_COUNT + FFRS_ITEM_COUNT];
static int g_spawnerTotal = 0;
static bool g_spawnerDirty = true;

/* Helpers */
static inline const wchar_t* FL(const wchar_t* ru, const wchar_t* en) {
    return NeoruIsEn() ? en : ru;
}

static void FfrsSetStatus(const wchar_t* ru, const wchar_t* en) {
    const wchar_t* s = NeoruIsEn() ? en : ru;
    wcsncpy(g_statusLine, s, 179);
    g_statusLine[179] = 0;
}

static void FfrsRefreshSpawnerCache(void) {
    if (!g_spawnerDirty) return;
    g_spawnerTotal = FfrsBuildSpawnerList(
        g_st.spawnerCat,
        g_st.searchQuery,
        g_spawnerCache,
        FFRS_VISION_COUNT + FFRS_ITEM_COUNT
    );
    int maxScroll = g_spawnerTotal - FFRS_MAX_SPAWNER_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (g_st.spawnerScroll > maxScroll) g_st.spawnerScroll = maxScroll;
    if (g_st.spawnerScroll < 0) g_st.spawnerScroll = 0;
    g_spawnerDirty = false;
}

static void FfrsUiDetachOnProcessExit(void) {
    g_tabletShell.DetachOnProcessExit();
    g_dockShell.DetachOnProcessExit();
}

static void FfrsDispatchGameThread(int cmdId, int arg) {
    WNDPROC orig = (WNDPROC)InterlockedCompareExchangePointer((PVOID*)&g_origGameWndProc, NULL, NULL);
    if (g_gameHwnd && IsWindow(g_gameHwnd) && orig) {
        DWORD_PTR res = 0;
        SendMessageTimeoutW(g_gameHwnd, WM_NEORU_GAMETHREAD, (WPARAM)cmdId, (LPARAM)arg,
                            SMTO_ABORTIFHUNG, 1500, &res);
    } else {
        FfrsOnGameThreadCmd(cmdId, arg);
    }
}

static void FfrsSpawnCrystalSparks(float cx, float cy) {
    for (int i = 0; i < 8; i++) {
        float ang = (float)i * (3.14159265f * 2.0f / 8.0f) + g_crystalPulse;
        float spd = 34.0f + (float)(i % 3) * 14.0f;
        uint32_t col = (i & 1) ? NEORU_ARGB(230, 128, 232, 255) : NEORU_ARGB(220, 224, 244, 255);
        g_particles.Spawn(cx, cy, cosf(ang) * spd, sinf(ang) * spd, 0.48f, 2.6f, col);
    }
}

static bool IsGameWindowFocused(void) {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    if (fg == g_gameHwnd || fg == g_ovlHwnd) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

/* =========================================================================
 * Font & GDI+ Drawing Primitives
 * ========================================================================= */
static void FfrsDeleteFonts(void) {
    if (!g_gp.initialized) return;
    NeoruGpDeleteFont(&g_gp, g_fTitle); g_fTitle = NULL;
    NeoruGpDeleteFont(&g_gp, g_fSec); g_fSec = NULL;
    NeoruGpDeleteFont(&g_gp, g_fTab); g_fTab = NULL;
    NeoruGpDeleteFont(&g_gp, g_fRow); g_fRow = NULL;
    NeoruGpDeleteFont(&g_gp, g_fRowBold); g_fRowBold = NULL;
    NeoruGpDeleteFont(&g_gp, g_fSmall); g_fSmall = NULL;
    NeoruGpDeleteFont(&g_gp, g_fMini); g_fMini = NULL;
    g_fontScaleBuilt = 0.0f;
}

static void FfrsEnsureFonts(float sc) {
    if (!g_gp.initialized) return;
    if (g_fTitle && fabsf(sc - g_fontScaleBuilt) < 0.015f) return;
    FfrsDeleteFonts();
    g_fTitle = NeoruGpCreateFont(&g_gp, L"Oranienbaum", 25.5f * sc, NEORU_FONT_REGULAR, 1);
    if (!g_fTitle) g_fTitle = NeoruGpCreateFont(&g_gp, L"Georgia", 22.0f * sc, NEORU_FONT_REGULAR, 0);
    g_fSec = NeoruGpCreateFont(&g_gp, L"Oranienbaum", 17.5f * sc, NEORU_FONT_REGULAR, 1);
    if (!g_fSec) g_fSec = NeoruGpCreateFont(&g_gp, L"Segoe UI", 15.0f * sc, NEORU_FONT_BOLD, 0);
    g_fTab = NeoruGpCreateFont(&g_gp, L"Segoe UI", 13.0f * sc, NEORU_FONT_BOLD, 0);
    g_fRow = NeoruGpCreateFont(&g_gp, L"Segoe UI", 14.0f * sc, NEORU_FONT_REGULAR, 0);
    g_fRowBold = NeoruGpCreateFont(&g_gp, L"Segoe UI", 14.0f * sc, NEORU_FONT_BOLD, 0);
    g_fSmall = NeoruGpCreateFont(&g_gp, L"Segoe UI", 12.0f * sc, NEORU_FONT_REGULAR, 0);
    g_fMini = NeoruGpCreateFont(&g_gp, L"Segoe UI", 11.0f * sc, NEORU_FONT_BOLD, 0);
    g_fontScaleBuilt = sc;
}

/* Concave quarter-circle scalloped rectangle (signature FF Resonance Crystal Tablet frame) */
static bool FfrsInitScallopedPath(neoru_wow::detail::ScopedPath& path, float x, float y, float w, float h, float r) {
    path.Reset();
    if (!g_gp.initialized || w <= r * 2.5f || h <= r * 2.5f) return false;
    void* raw = NULL;
    if (g_gp.CreatePath(0, &raw) != 0 || !raw) return false;
    float d = r * 2.0f;
    /* Concave corners sweep inward at each of the 4 corners */
    g_gp.AddPathArc(raw, x - r, y - r, d, d, 90.0f, -90.0f);
    g_gp.AddPathArc(raw, x + w - r, y - r, d, d, 180.0f, -90.0f);
    g_gp.AddPathArc(raw, x + w - r, y + h - r, d, d, 270.0f, -90.0f);
    g_gp.AddPathArc(raw, x - r, y + h - r, d, d, 0.0f, -90.0f);
    g_gp.ClosePathFigure(raw);
    /* Transfer into ScopedPath? ScopedPath doesn't have Attach, so draw directly helper below. */
    g_gp.DeletePath(raw);
    return false;
}

static void FfrsDrawScallopedPanel(
    void* g, float x, float y, float w, float h, float r,
    uint32_t topCol, uint32_t botCol, uint32_t outerBorder, uint32_t innerBorder
) {
    void* pOuter = NULL;
    if (g_gp.CreatePath(0, &pOuter) == 0 && pOuter) {
        float d = r * 2.0f;
        g_gp.AddPathArc(pOuter, x - r, y - r, d, d, 90.0f, -90.0f);
        g_gp.AddPathArc(pOuter, x + w - r, y - r, d, d, 180.0f, -90.0f);
        g_gp.AddPathArc(pOuter, x + w - r, y + h - r, d, d, 270.0f, -90.0f);
        g_gp.AddPathArc(pOuter, x - r, y + h - r, d, d, 0.0f, -90.0f);
        g_gp.ClosePathFigure(pOuter);

        neoru_wow::detail::ScopedBrush fill(&g_gp);
        NeoruRectF rc = {x, y, w, h};
        if (fill.CreateLinear(rc, topCol, botCol, NEORU_GRADIENT_VERTICAL)) {
            g_gp.FillPath(g, fill.get(), pOuter);
        }
        neoru_wow::detail::ScopedPen penOut(&g_gp);
        if (penOut.Create(outerBorder, 1.5f)) {
            g_gp.DrawPath(g, penOut.get(), pOuter);
        }
        g_gp.DeletePath(pOuter);
    }

    float ins = 5.0f;
    float ri = (r > 3.5f) ? (r - 2.5f) : 2.0f;
    void* pInner = NULL;
    if (g_gp.CreatePath(0, &pInner) == 0 && pInner) {
        float ix = x + ins, iy = y + ins, iw = w - ins * 2.0f, ih = h - ins * 2.0f;
        float d = ri * 2.0f;
        g_gp.AddPathArc(pInner, ix - ri, iy - ri, d, d, 90.0f, -90.0f);
        g_gp.AddPathArc(pInner, ix + iw - ri, iy - ri, d, d, 180.0f, -90.0f);
        g_gp.AddPathArc(pInner, ix + iw - ri, iy + ih - ri, d, d, 270.0f, -90.0f);
        g_gp.AddPathArc(pInner, ix - ri, iy + ih - ri, d, d, 0.0f, -90.0f);
        g_gp.ClosePathFigure(pInner);

        neoru_wow::detail::ScopedPen penIn(&g_gp);
        if (penIn.Create(innerBorder, 1.0f)) {
            g_gp.DrawPath(g, penIn.get(), pInner);
        }
        g_gp.DeletePath(pInner);
    }
}

static void FfrsDrawDiamond(void* g, float cx, float cy, float rx, float ry, uint32_t fillCol, uint32_t strokeCol) {
    neoru_wow::detail::ScopedPen pen(&g_gp);
    neoru_wow::detail::ScopedBrush br(&g_gp);
    /* Crisp faceted diamond via rotated-feel lines & small core ellipse */
    if (br.CreateSolid(fillCol)) {
        g_gp.FillEllipse(g, br.get(), cx - rx * 0.72f, cy - ry * 0.72f, rx * 1.44f, ry * 1.44f);
    }
    if (pen.Create(strokeCol, 1.3f)) {
        g_gp.DrawLine(g, pen.get(), cx, cy - ry, cx + rx, cy);
        g_gp.DrawLine(g, pen.get(), cx + rx, cy, cx, cy + ry);
        g_gp.DrawLine(g, pen.get(), cx, cy + ry, cx - rx, cy);
        g_gp.DrawLine(g, pen.get(), cx - rx, cy, cx, cy - ry);
    }
}

static void FfrsDrawCard(void* g, float x, float y, float w, float h, uint32_t fillCol, uint32_t borderCol) {
    neoru_wow::detail::ScopedBrush br(&g_gp);
    neoru_wow::detail::ScopedPen pn(&g_gp);
    if (br.CreateSolid(fillCol)) g_gp.FillRectangle(g, br.get(), x, y, w, h);
    if (pn.Create(borderCol, 1.0f)) g_gp.DrawRectangle(g, pn.get(), x, y, w, h);
}

static void FfrsDrawPillButton(
    void* g, float x, float y, float w, float h,
    const wchar_t* label, int style, bool hovered, void* font
) {
    /* style: 0=slate(off), 1=azure(on/primary), 2=ice-teal(heal), 3=ruby(visions), 4=danger */
    uint32_t top = NEORU_ARGB(225, 28, 44, 66);
    uint32_t bot = NEORU_ARGB(235, 18, 30, 48);
    uint32_t bdr = hovered ? NEORU_ARGB(240, 152, 224, 255) : NEORU_ARGB(160, 96, 134, 168);
    uint32_t fg  = NEORU_ARGB(245, 210, 228, 242);

    if (style == 1) {
        top = hovered ? NEORU_ARGB(245, 58, 174, 228) : NEORU_ARGB(240, 38, 146, 198);
        bot = hovered ? NEORU_ARGB(245, 32, 126, 176) : NEORU_ARGB(240, 22, 102, 148);
        bdr = NEORU_ARGB(235, 148, 226, 255);
        fg  = NEORU_ARGB(255, 255, 255, 255);
    } else if (style == 2) {
        top = hovered ? NEORU_ARGB(245, 38, 158, 178) : NEORU_ARGB(240, 24, 128, 148);
        bot = hovered ? NEORU_ARGB(245, 20, 108, 126) : NEORU_ARGB(240, 16, 88, 104);
        bdr = NEORU_ARGB(225, 118, 224, 236);
        fg  = NEORU_ARGB(255, 246, 255, 250);
    } else if (style == 3) {
        top = hovered ? NEORU_ARGB(245, 186, 62, 114) : NEORU_ARGB(240, 152, 44, 88);
        bot = hovered ? NEORU_ARGB(245, 138, 38, 82) : NEORU_ARGB(240, 108, 28, 62);
        bdr = NEORU_ARGB(225, 242, 152, 192);
        fg  = NEORU_ARGB(255, 255, 244, 250);
    } else if (style == 4) {
        top = hovered ? NEORU_ARGB(245, 176, 56, 64) : NEORU_ARGB(235, 134, 42, 48);
        bot = NEORU_ARGB(235, 96, 26, 32);
        bdr = NEORU_ARGB(220, 240, 132, 138);
        fg  = NEORU_ARGB(255, 255, 242, 242);
    }

    NeoruDrawRectBtn(&g_gp, g, x, y, w, h, top, bot, bdr, 1.0f);
    NeoruDrawTextShadow(&g_gp, g, x + 2.0f, y, w - 4.0f, h, label, fg, NEORU_ARGB(170, 0, 0, 0), font, g_gp.sfCenter);
}

/* =========================================================================
 * Static Shell Baking (0 dynamic allocations during frame ticks)
 * ========================================================================= */
static void FfrsBakeTabletShell(const NeoruGp* gp, void* g, int w, int h) {
    (void)gp;
    float sc = (float)w / (float)FFRS_TABLET_W;
    float fw = (float)w - 8.0f;
    float fh = (float)h - 8.0f;
    FfrsDrawScallopedPanel(
        g, 4.0f, 4.0f, fw, fh, 13.0f * sc,
        NEORU_ARGB(236, 15, 28, 46),
        NEORU_ARGB(244, 9, 18, 31),
        NEORU_ARGB(220, 174, 210, 238),
        NEORU_ARGB(92, 120, 172, 214)
    );

    /* Subtle top sapphire aurora band */
    {
        neoru_wow::detail::ScopedBrush hdr(&g_gp);
        NeoruRectF rc = {12.0f * sc, 10.0f * sc, (float)w - 24.0f * sc, 74.0f * sc};
        if (hdr.CreateLinear(rc, NEORU_ARGB(135, 26, 64, 104), NEORU_ARGB(35, 14, 28, 48), NEORU_GRADIENT_VERTICAL)) {
            g_gp.FillRectangle(g, hdr.get(), rc.X, rc.Y, rc.Width, rc.Height);
        }
    }

    /* Official crystal emblem PNG top-left */
    if (g_logoImg) {
        g_gp.DrawImageRect(g, g_logoImg, 24.0f * sc, 17.0f * sc, 126.0f * sc, 56.0f * sc);
    }

    /* Thin header silver divider */
    {
        neoru_wow::detail::ScopedPen sep(&g_gp);
        if (sep.Create(NEORU_ARGB(120, 124, 176, 216), 1.0f)) {
            g_gp.DrawLine(g, sep.get(), 22.0f * sc, 84.0f * sc, (float)w - 22.0f * sc, 84.0f * sc);
            g_gp.DrawLine(g, sep.get(), 22.0f * sc, (float)h - 38.0f * sc, (float)w - 22.0f * sc, (float)h - 38.0f * sc);
        }
    }
}

static void FfrsBakeDockShell(const NeoruGp* gp, void* g, int w, int h) {
    (void)gp;
    float sc = (float)w / (float)FFRS_DOCK_W;
    FfrsDrawScallopedPanel(
        g, 3.0f, 3.0f, (float)w - 6.0f, (float)h - 6.0f, 10.0f * sc,
        NEORU_ARGB(234, 15, 29, 48),
        NEORU_ARGB(242, 9, 18, 32),
        NEORU_ARGB(215, 164, 206, 236),
        NEORU_ARGB(88, 114, 168, 212)
    );
    if (g_logoImg) {
        g_gp.DrawImageRect(g, g_logoImg, 16.0f * sc, 14.0f * sc, 72.0f * sc, 32.0f * sc);
    }
    neoru_wow::detail::ScopedPen sep(&g_gp);
    if (sep.Create(NEORU_ARGB(120, 124, 176, 216), 1.0f)) {
        g_gp.DrawLine(g, sep.get(), 16.0f * sc, 56.0f * sc, (float)w - 16.0f * sc, 56.0f * sc);
        g_gp.DrawLine(g, sep.get(), 16.0f * sc, (float)h - 34.0f * sc, (float)w - 16.0f * sc, (float)h - 34.0f * sc);
    }
}

/* =========================================================================
 * Interactive 8-Facet Crystal Resonator + Live Party HUD (Left Column)
 * ========================================================================= */
static void FfrsGetSpokePos(float cx, float cy, float rad, int idx, float* ox, float* oy) {
    float ang = -3.14159265f * 0.5f + (float)idx * (3.14159265f * 2.0f / 8.0f);
    *ox = cx + cosf(ang) * rad;
    *oy = cy + sinf(ang) * rad;
}

static bool FfrsIsSpokeActive(int idx) {
    switch (idx) {
        case 0: return g_st.godMode;
        case 1: return g_st.instantStagger;
        case 2: return g_st.fullLimitBurst;
        case 3: return g_st.dmgMultIdx > 0;
        case 4: return g_st.infMp;
        case 5: return g_st.dropSteal100;
        case 6: return g_st.expMrpMultIdx > 0;
        case 7: return g_st.noEncounters || g_st.speedIdx > 0;
        default: return false;
    }
}

static void FfrsDrawLeftColumn(void* g, float sc) {
    float x = 22.0f * sc;
    float y = 136.0f * sc;
    float w = 326.0f * sc;
    float h = 496.0f * sc;
    FfrsDrawCard(g, x, y, w, h, NEORU_ARGB(135, 11, 22, 37), NEORU_ARGB(120, 88, 134, 174));

    /* Section Title */
    NeoruDrawTextShadow(
        &g_gp, g, x + 14.0f * sc, y + 10.0f * sc, w - 28.0f * sc, 24.0f * sc,
        FL(L"КРИСТАЛЬНЫЙ РЕЗОНАТОР", L"CRYSTAL RESONATOR"),
        NEORU_ARGB(255, 222, 238, 252), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft
    );

    wchar_t sub[96];
    int act = FfrsCountActiveSeals(&g_st);
    const wchar_t* locTxt = g_st.inBattle ? FL(L"в бою", L"in battle")
                          : (g_st.inWorld ? FL(L"в мире", L"exploring") : FL(L"ожидание", L"menu"));
    _snwprintf(sub, 95, FL(L"Активных печатей: %d из 8 · %ls", L"Active seals: %d / 8 · %ls"), act, locTxt);
    NeoruDrawTextShadow(
        &g_gp, g, x + 14.0f * sc, y + 34.0f * sc, w - 28.0f * sc, 18.0f * sc,
        sub, NEORU_ARGB(210, 148, 184, 214), NEORU_ARGB(150, 0, 0, 0), g_fSmall, g_gp.sfLeft
    );

    /* 8-Facet Crystal Resonator Wheel */
    float cx = x + w * 0.5f;
    float cy = y + 157.0f * sc;
    float rad = 60.0f * sc;

    {
        neoru_wow::detail::ScopedPen ring(&g_gp);
        if (ring.Create(NEORU_ARGB(95, 96, 152, 198), 1.0f)) {
            g_gp.DrawEllipse(g, ring.get(), cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
            float r2 = rad * 0.62f;
            g_gp.DrawEllipse(g, ring.get(), cx - r2, cy - r2, r2 * 2.0f, r2 * 2.0f);
        }
    }

    static const wchar_t* kSpokeRu[8] = {
        L"Бог", L"Оглуш.", L"Предел", L"Урон", L"Без MP", L"100% дроп", L"Опыт/MRP", L"Мир"
    };
    static const wchar_t* kSpokeEn[8] = {
        L"God", L"Stagger", L"200% LB", L"Dmg", L"No MP", L"100% Drop", L"EXP/MRP", L"World"
    };

    /* Spokes + Nodes */
    for (int i = 0; i < 8; i++) {
        float sx, sy;
        FfrsGetSpokePos(cx, cy, rad, i, &sx, &sy);
        bool on = FfrsIsSpokeActive(i);
        {
            neoru_wow::detail::ScopedPen sp(&g_gp);
            uint32_t scol = on ? NEORU_ARGB(220, 74, 214, 255) : NEORU_ARGB(72, 92, 134, 172);
            if (sp.Create(scol, on ? 1.8f : 1.0f)) {
                g_gp.DrawLine(g, sp.get(), cx, cy, sx, sy);
            }
        }
        FfrsDrawDiamond(
            g, sx, sy, 5.6f * sc, 5.6f * sc,
            on ? NEORU_ARGB(255, 86, 224, 255) : NEORU_ARGB(220, 26, 46, 72),
            on ? NEORU_ARGB(255, 220, 250, 255) : NEORU_ARGB(170, 114, 156, 194)
        );

        float lx, ly;
        float lblRad = rad + ((i == 0 || i == 4) ? 18.0f : 27.0f) * sc;
        FfrsGetSpokePos(cx, cy, lblRad, i, &lx, &ly);
        if (i == 2) lx += 12.0f * sc;
        if (i == 6) lx -= 14.0f * sc;
        if (i == 1 || i == 3) lx += 10.0f * sc;
        if (i == 5 || i == 7) lx -= 10.0f * sc;
        const wchar_t* sn = NeoruIsEn() ? kSpokeEn[i] : kSpokeRu[i];
        NeoruDrawTextShadow(
            &g_gp, g, lx - 40.0f * sc, ly - 9.0f * sc, 80.0f * sc, 18.0f * sc,
            sn, on ? NEORU_ARGB(255, 224, 248, 255) : NEORU_ARGB(182, 152, 184, 214),
            NEORU_ARGB(170, 0, 0, 0), g_fMini, g_gp.sfCenter
        );
    }

    /* Central Luminous Crystal Facet */
    float glow = 0.65f + 0.35f * sinf(g_crystalPulse);
    uint8_t ga = (uint8_t)((act > 0 ? 75.0f : 32.0f) * glow);
    {
        neoru_wow::detail::ScopedBrush halo(&g_gp);
        if (halo.CreateSolid(NEORU_ARGB(ga, 68, 212, 255))) {
            g_gp.FillEllipse(g, halo.get(), cx - 28.0f * sc, cy - 34.0f * sc, 56.0f * sc, 68.0f * sc);
        }
    }
    FfrsDrawDiamond(
        g, cx, cy - 2.0f * sc, 15.0f * sc, 24.0f * sc,
        act > 0 ? NEORU_ARGB(245, 78, 206, 255) : NEORU_ARGB(225, 42, 112, 168),
        NEORU_ARGB(255, 232, 248, 255)
    );
    FfrsDrawDiamond(
        g, cx - 2.0f * sc, cy - 6.0f * sc, 6.0f * sc, 11.0f * sc,
        NEORU_ARGB(220, 220, 250, 255), NEORU_ARGB(180, 255, 255, 255)
    );

    /* Gil Counter Strip */
    float hudTop = y + 258.0f * sc;
    {
        neoru_wow::detail::ScopedPen sep(&g_gp);
        if (sep.Create(NEORU_ARGB(95, 92, 140, 182), 1.0f)) {
            g_gp.DrawLine(g, sep.get(), x + 12.0f * sc, hudTop, x + w - 12.0f * sc, hudTop);
        }
    }
    wchar_t gilTxt[64];
    _snwprintf(gilTxt, 63, FL(L"АКТИВНЫЙ ОТРЯД · %d Гил", L"ACTIVE PARTY · %d Gil"), g_st.gil);
    NeoruDrawTextShadow(
        &g_gp, g, x + 14.0f * sc, hudTop + 8.0f * sc, w - 28.0f * sc, 18.0f * sc,
        gilTxt, NEORU_ARGB(240, 124, 212, 250), NEORU_ARGB(160, 0, 0, 0), g_fMini, g_gp.sfLeft
    );

    /* 4-Slot Live Party Bars */
    float py = hudTop + 32.0f * sc;
    float pStep = 50.0f * sc;
    for (int i = 0; i < FFRS_MAX_PARTY_HUD; i++) {
        const FfrsUnitHud* u = &g_st.party[i];
        const wchar_t* nm = u->valid ? u->name : FfrsUnitDisplayName(i, NeoruIsEn() != 0);
        int hp = u->valid ? u->hp : 0;
        int mhp = (u->valid && u->maxHp > 0) ? u->maxHp : 1;
        int mp = u->valid ? u->mp : 0;
        int lb = u->valid ? u->lbPct : 0;
        int lv = u->valid ? u->level : 1;

        float hpFrac = u->valid ? ((float)hp / (float)mhp) : 0.0f;
        if (hpFrac < 0.0f) hpFrac = 0.0f;
        if (hpFrac > 1.0f) hpFrac = 1.0f;
        float lbFrac = u->valid ? ((float)lb / 200.0f) : 0.0f;
        if (lbFrac > 1.0f) lbFrac = 1.0f;

        wchar_t slotNm[48];
        if (u->valid) {
            wcsncpy(slotNm, nm, 47); slotNm[47] = 0;
        } else if (g_st.inWorld) {
            _snwprintf(slotNm, 47, FL(L"Слот %d", L"Slot %d"), i + 1);
        } else {
            wcsncpy(slotNm, nm, 47); slotNm[47] = 0;
        }
        NeoruDrawTextShadow(&g_gp, g, x + 14.0f * sc, py, 128.0f * sc, 18.0f * sc, slotNm,
                            u->valid ? NEORU_ARGB(250, 236, 244, 252) : NEORU_ARGB(140, 152, 178, 204),
                            NEORU_ARGB(160, 0, 0, 0), g_fSmall, g_gp.sfLeft);

        wchar_t stats[64];
        if (u->valid) {
            _snwprintf(stats, 63, FL(L"Ур.%d  HP %d/%d", L"Lv.%d  HP %d/%d"), lv, hp, mhp);
        } else if (g_st.inWorld) {
            wcsncpy(stats, FL(L"свободен", L"empty"), 63);
        } else {
            wcsncpy(stats, FL(L"Загрузите игру", L"Load save"), 63);
        }
        NeoruDrawTextShadow(&g_gp, g, x + 132.0f * sc, py, w - 146.0f * sc, 18.0f * sc, stats,
                            NEORU_ARGB(215, 178, 208, 234), NEORU_ARGB(150, 0, 0, 0), g_fMini, g_gp.sfRight);

        /* HP bar (left 58%) + LB bar (right 38%) */
        float bx = x + 14.0f * sc;
        float by = py + 21.0f * sc;
        float bw1 = (w - 36.0f * sc) * 0.58f;
        float bw2 = (w - 36.0f * sc) * 0.38f;
        float bh = 6.0f * sc;

        FfrsDrawCard(g, bx, by, bw1, bh, NEORU_ARGB(180, 14, 28, 42), NEORU_ARGB(100, 68, 102, 134));
        if (hpFrac > 0.01f) {
            neoru_wow::detail::ScopedBrush hpBrush(&g_gp);
            if (hpBrush.CreateSolid(NEORU_ARGB(245, 58, 208, 134))) {
                g_gp.FillRectangle(g, hpBrush.get(), bx + 1.0f, by + 1.0f, (bw1 - 2.0f) * hpFrac, bh - 2.0f);
            }
        }

        float bx2 = bx + bw1 + 8.0f * sc;
        FfrsDrawCard(g, bx2, by, bw2, bh, NEORU_ARGB(180, 26, 18, 34), NEORU_ARGB(100, 118, 72, 102));
        if (lbFrac > 0.01f) {
            neoru_wow::detail::ScopedBrush lbb(&g_gp);
            if (lbb.CreateSolid(NEORU_ARGB(245, 224, 92, 148))) {
                g_gp.FillRectangle(g, lbb.get(), bx2 + 1.0f, by + 1.0f, (bw2 - 2.0f) * lbFrac, bh - 2.0f);
            }
        }

        wchar_t subMp[64];
        if (u->valid) {
            _snwprintf(subMp, 63, FL(L"MP %d · Предел %d%%", L"MP %d · LB %d%%"), mp, lb);
        } else if (g_st.inWorld) {
            wcsncpy(subMp, FL(L"Свободная ячейка отряда", L"Open party slot"), 63);
        } else {
            wcsncpy(subMp, FL(L"Ожидание активного отряда", L"Waiting for active party"), 63);
        }
        NeoruDrawTextShadow(&g_gp, g, bx, by + 8.0f * sc, w - 28.0f * sc, 15.0f * sc, subMp,
                            NEORU_ARGB(175, 146, 178, 206), NEORU_ARGB(140, 0, 0, 0), g_fMini, g_gp.sfLeft);

        py += pStep;
    }
}

/* =========================================================================
 * Right Column Row Query (Battle / Party / World)
 * ========================================================================= */
static void FfrsGetStandardRow(
    FfrsTabId tab, int row,
    wchar_t* lbl, size_t lCap,
    wchar_t* hk, size_t hkCap,
    wchar_t* pill, size_t pCap,
    int* pillStyle
) {
    lbl[0] = 0; hk[0] = 0; pill[0] = 0; *pillStyle = 0;
    bool en = NeoruIsEn() != 0;

    if (tab == FFRS_TAB_BATTLE) {
        switch (row) {
            case 0:
                wcsncpy(lbl, en ? L"God Mode (Party Immortality)" : L"Режим Бога (бессмертие отряда)", lCap);
                wcsncpy(hk, L"Alt+1", hkCap);
                wcsncpy(pill, g_st.godMode ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.godMode ? 1 : 0; break;
            case 1:
                wcsncpy(lbl, en ? L"Infinite Mana (No MP Cost)" : L"Бесконечная мана (MP не тратится)", lCap);
                wcsncpy(hk, L"Alt+2", hkCap);
                wcsncpy(pill, g_st.infMp ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.infMp ? 1 : 0; break;
            case 2:
                wcsncpy(lbl, en ? L"Instant Stagger / Sweeping Stagger" : L"Мгновенное оглушение / Полное оглушение", lCap);
                wcsncpy(hk, L"Alt+3", hkCap);
                wcsncpy(pill, g_st.instantStagger ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.instantStagger ? 1 : 0; break;
            case 3:
                wcsncpy(lbl, en ? L"Full Limit Burst Charge (200% LB)" : L"Полный заряд Предела (200% LB)", lCap);
                wcsncpy(hk, L"Alt+4", hkCap);
                wcsncpy(pill, g_st.fullLimitBurst ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.fullLimitBurst ? 1 : 0; break;
            case 4:
                wcsncpy(lbl, en ? L"Ally Damage Multiplier" : L"Множитель урона союзников", lCap);
                wcsncpy(hk, L"Alt+5", hkCap);
                wcsncpy(pill, FfrsDmgMultLabel(g_st.dmgMultIdx, en), pCap);
                *pillStyle = g_st.dmgMultIdx > 0 ? 1 : 0; break;
            case 5:
                wcsncpy(lbl, en ? L"EXP & Vision Mastery (MRP) Multiplier" : L"Множитель Опыта и Очков мастерства (MRP)", lCap);
                wcsncpy(hk, L"Alt+6", hkCap);
                wcsncpy(pill, FfrsExpMultLabel(g_st.expMrpMultIdx), pCap);
                *pillStyle = g_st.expMrpMultIdx > 0 ? 1 : 0; break;
            case 6:
                wcsncpy(lbl, en ? L"100% Item Drop & Steal Rate" : L"100% шанс дропа и кражи трофеев", lCap);
                wcsncpy(hk, L"Alt+7", hkCap);
                wcsncpy(pill, g_st.dropSteal100 ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.dropSteal100 ? 1 : 0; break;
            case 7:
                wcsncpy(lbl, en ? L"Battle & Exploration Game Speed" : L"Скорость анимаций боя и мира", lCap);
                wcsncpy(hk, L"Alt+8", hkCap);
                wcsncpy(pill, FfrsSpeedLabel(g_st.speedIdx), pCap);
                *pillStyle = g_st.speedIdx > 0 ? 1 : 0; break;
        }
    } else if (tab == FFRS_TAB_PARTY) {
        switch (row) {
            case 0:
                wcsncpy(lbl, en ? L"Target Party Member (click to switch)" : L"Выбранный персонаж (клик для смены)", lCap);
                wcsncpy(pill, FfrsUnitDisplayName(g_st.selectedUnitIdx, en), pCap);
                *pillStyle = 1; break;
            case 1:
                wcsncpy(lbl, en ? L"Full Restore HP & MP (Whole Party)" : L"Полное восстановление HP и MP отряду", lCap);
                wcsncpy(pill, en ? L"Heal" : L"Исцелить", pCap);
                *pillStyle = 2; break;
            case 2:
                wcsncpy(lbl, en ? L"Grant Experience (+50,000 EXP)" : L"Добавить опыт выбранному (+50 000 Опыт)", lCap);
                wcsncpy(pill, L"+50 000", pCap);
                *pillStyle = 1; break;
            case 3:
                wcsncpy(lbl, en ? L"Boost Base Stats (+25 STR/MAG/SPR/SPD)" : L"Поднять параметры (+25 Сила/Магия/Дух/Скр.)", lCap);
                wcsncpy(pill, L"+25", pCap);
                *pillStyle = 1; break;
            case 4:
                wcsncpy(lbl, en ? L"Boost Max HP & Stamina (+500 HP)" : L"Поднять макс. HP и Стойкость (+500 HP)", lCap);
                wcsncpy(pill, L"+500 HP", pCap);
                *pillStyle = 2; break;
            case 5:
                wcsncpy(lbl, en ? L"Add Vision Mastery Points (+5,000 MRP)" : L"Добавить Очки мастерства Видений (+5 000 MRP)", lCap);
                wcsncpy(pill, L"+5 000", pCap);
                *pillStyle = 3; break;
            case 6:
                wcsncpy(lbl, en ? L"Max Awaken Unlocked Visions" : L"Пробудить открытые Видения до максимума", lCap);
                wcsncpy(pill, en ? L"Awaken" : L"Пробудить", pCap);
                *pillStyle = 3; break;
            case 7:
                wcsncpy(lbl, en ? L"Instant Victory (End Current Battle)" : L"Мгновенная победа в текущем бою", lCap);
                wcsncpy(pill, en ? L"Victory" : L"Победа", pCap);
                *pillStyle = 4; break;
        }
    } else if (tab == FFRS_TAB_WORLD) {
        switch (row) {
            case 0:
                wcsncpy(lbl, en ? L"No Random Encounters" : L"Отключить случайные бои (0 встреч)", lCap);
                wcsncpy(pill, g_st.noEncounters ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.noEncounters ? 1 : 0; break;
            case 1:
                wcsncpy(lbl, en ? L"Post-Battle Gil Multiplier" : L"Множитель Гил после боя", lCap);
                wcsncpy(pill, FfrsExpMultLabel(g_st.gilMultIdx), pCap);
                *pillStyle = g_st.gilMultIdx > 0 ? 1 : 0; break;
            case 2:
                wcsncpy(lbl, en ? L"100% Drop & Steal Rate" : L"100% шанс дропа и кражи трофеев", lCap);
                wcsncpy(pill, g_st.dropSteal100 ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.dropSteal100 ? 1 : 0; break;
            case 3:
                wcsncpy(lbl, en ? L"Exploration & Battle Speed" : L"Скорость игры и анимаций", lCap);
                wcsncpy(pill, FfrsSpeedLabel(g_st.speedIdx), pCap);
                *pillStyle = g_st.speedIdx > 0 ? 1 : 0; break;
            case 4:
                wcsncpy(lbl, en ? L"Unlock In-Game Fast Forward (x2/x4)" : L"Разблокировать штатное ускорение боя", lCap);
                wcsncpy(pill, g_st.unlockBattleSpeed ? (en ? L"ON" : L"ВКЛ") : (en ? L"OFF" : L"ВЫКЛ"), pCap);
                *pillStyle = g_st.unlockBattleSpeed ? 1 : 0; break;
            case 5:
                wcsncpy(lbl, en ? L"Unlock Bonus DLC Rewards" : L"Разблокировать бонусные DLC-награды", lCap);
                wcsncpy(pill, en ? L"Unlock" : L"Открыть", pCap);
                *pillStyle = 3; break;
            case 6:
                wcsncpy(lbl, en ? L"Unlock Full Bestiary Libra Analysis" : L"Открыть полный анализ бестиария (Анализ)", lCap);
                wcsncpy(pill, en ? L"Apply" : L"Открыть", pCap);
                *pillStyle = 2; break;
            case 7:
                wcsncpy(lbl, en ? L"Panic Reset All Active Seals" : L"Сбросить все активные функции мода", lCap);
                wcsncpy(hk, L"Alt+0", hkCap);
                wcsncpy(pill, en ? L"Reset" : L"Сброс", pCap);
                *pillStyle = 4; break;
        }
    }
}

/* =========================================================================
 * Right Column Rendering for Tabs 0..4
 * ========================================================================= */
static void FfrsDrawStandardRightTab(void* g, float sc) {
    float rx = 364.0f * sc;
    float ry = 136.0f * sc;
    float rw = 734.0f * sc;
    float rh = 496.0f * sc;
    FfrsDrawCard(g, rx, ry, rw, rh, NEORU_ARGB(135, 11, 22, 37), NEORU_ARGB(120, 88, 134, 174));

    const wchar_t* title = L"";
    const wchar_t* sub = L"";
    if (g_tab == FFRS_TAB_BATTLE) {
        title = FL(L"УПРАВЛЕНИЕ БОЕМ И РЕЗОНАНСОМ", L"BATTLE & RESONANCE CONTROL");
        sub   = FL(L"Работает через отражение UE5 без патчинга кода · Мгновенный откат по Alt+0",
                   L"Live UE5 reflection with zero code patching · Instant rollback via Alt+0");
    } else if (g_tab == FFRS_TAB_PARTY) {
        title = FL(L"РЕДАКТОР ОТРЯДА И ПАРАМЕТРОВ", L"PARTY & PARAMETER SCULPTOR");
        sub   = FL(L"Изменения применяются сразу в активной игровой сессии и сохраняются в сейв",
                   L"Changes apply live in the active session and persist when you save");
    } else {
        title = FL(L"МИР, ВСТРЕЧИ И НАГРАДЫ", L"WORLD, ENCOUNTERS & LOOT");
        sub   = FL(L"Управление темпом исследования, случайными боями, дропом и бонусами DLC",
                   L"Control exploration pace, random encounters, drop rates and DLC rewards");
    }

    NeoruDrawTextShadow(&g_gp, g, rx + 18.0f * sc, ry + 10.0f * sc, rw - 36.0f * sc, 24.0f * sc,
                        title, NEORU_ARGB(255, 224, 240, 255), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft);
    NeoruDrawTextShadow(&g_gp, g, rx + 18.0f * sc, ry + 34.0f * sc, rw - 36.0f * sc, 18.0f * sc,
                        sub, NEORU_ARGB(195, 146, 180, 210), NEORU_ARGB(150, 0, 0, 0), g_fSmall, g_gp.sfLeft);

    float rowY = ry + 60.0f * sc;
    float rowStep = 44.0f * sc;
    float rowH = 38.0f * sc;

    for (int r = 0; r < 8; r++) {
        float y = rowY + (float)r * rowStep;
        bool sel = (r == g_selRow);
        bool hov = (r == g_hoverRow);
        float bx = rx + 16.0f * sc;
        float bw = rw - 32.0f * sc;

        if (sel || hov) {
            neoru_wow::detail::ScopedBrush sb(&g_gp);
            NeoruRectF rc = {bx, y, bw, rowH};
            uint32_t c0 = sel ? NEORU_ARGB(205, 26, 114, 166) : NEORU_ARGB(135, 24, 62, 98);
            uint32_t c1 = sel ? NEORU_ARGB(150, 15, 58, 94) : NEORU_ARGB(95, 16, 36, 58);
            if (sb.CreateLinear(rc, c0, c1, NEORU_GRADIENT_HORIZONTAL)) {
                g_gp.FillRectangle(g, sb.get(), bx, y, bw, rowH);
            }
            neoru_wow::detail::ScopedPen bp(&g_gp);
            if (bp.Create(sel ? NEORU_ARGB(225, 116, 212, 255) : NEORU_ARGB(140, 96, 162, 210), 1.0f)) {
                g_gp.DrawRectangle(g, bp.get(), bx, y, bw, rowH);
            }
            if (sel) {
                neoru_wow::detail::ScopedBrush bar(&g_gp);
                if (bar.CreateSolid(NEORU_ARGB(255, 128, 234, 255))) {
                    g_gp.FillRectangle(g, bar.get(), bx, y, 3.0f * sc, rowH);
                }
                FfrsDrawDiamond(g, bx + 16.0f * sc, y + rowH * 0.5f, 4.8f * sc, 4.8f * sc,
                                NEORU_ARGB(255, 140, 236, 255), NEORU_ARGB(255, 255, 255, 255));
            }
        } else {
            FfrsDrawCard(g, bx, y, bw, rowH, NEORU_ARGB(115, 16, 30, 48), NEORU_ARGB(80, 62, 98, 134));
        }

        wchar_t lbl[120], hk[24], pill[48];
        int pStyle = 0;
        FfrsGetStandardRow(g_tab, r, lbl, 119, hk, 23, pill, 47, &pStyle);

        float textX = bx + (sel ? 30.0f : 16.0f) * sc;
        NeoruDrawTextShadow(
            &g_gp, g, textX, y, bw - 220.0f * sc, rowH,
            lbl, sel ? NEORU_ARGB(255, 255, 255, 255) : NEORU_ARGB(235, 214, 230, 245),
            NEORU_ARGB(170, 0, 0, 0), sel ? g_fRowBold : g_fRow, g_gp.sfLeft
        );

        if (hk[0]) {
            float hkx = bx + bw - 196.0f * sc;
            FfrsDrawCard(g, hkx, y + 6.0f * sc, 62.0f * sc, rowH - 12.0f * sc,
                         NEORU_ARGB(170, 12, 22, 36), NEORU_ARGB(120, 86, 126, 164));
            NeoruDrawTextShadow(&g_gp, g, hkx, y + 6.0f * sc, 62.0f * sc, rowH - 12.0f * sc,
                                hk, NEORU_ARGB(215, 174, 206, 232), NEORU_ARGB(140, 0, 0, 0), g_fMini, g_gp.sfCenter);
        }

        float px = bx + bw - 124.0f * sc;
        FfrsDrawPillButton(g, px, y + 4.0f * sc, 114.0f * sc, rowH - 8.0f * sc, pill, pStyle, hov, g_fTab);
    }

    /* Bottom 4 Quick Action Buttons (exact approved Variant A footer bar) */
    float bY = ry + rh - 54.0f * sc;
    float bH = 38.0f * sc;
    float gap = 10.0f * sc;
    float bW = (rw - 32.0f * sc - gap * 3.0f) * 0.25f;
    const wchar_t* qLbl[4] = {
        FL(L"+100 000 Гил", L"+100,000 Gil"),
        FL(L"Макс. HP/MP", L"Max HP / MP"),
        FL(L"Все 26 Видений", L"All 26 Visions"),
        FL(L"Бэкап сейва", L"Backup Save")
    };
    const int qStyle[4] = { 1, 2, 3, 0 };
    for (int i = 0; i < 4; i++) {
        float bx = rx + 16.0f * sc + (float)i * (bW + gap);
        FfrsDrawPillButton(g, bx, bY, bW, bH, qLbl[i], qStyle[i], g_hoverBtn == i, g_fTab);
    }
}

static void FfrsDrawSpawnerTab(void* g, float sc) {
    FfrsRefreshSpawnerCache();
    float rx = 364.0f * sc;
    float ry = 136.0f * sc;
    float rw = 734.0f * sc;
    float rh = 496.0f * sc;
    FfrsDrawCard(g, rx, ry, rw, rh, NEORU_ARGB(135, 11, 22, 37), NEORU_ARGB(120, 88, 134, 174));

    wchar_t hdr[96];
    _snwprintf(hdr, 95, FL(L"СПАВНЕР ПРЕДМЕТОВ И 26 ВИДЕНИЙ (%d)", L"ITEM & 26 VISIONS SPAWNER (%d)"), g_spawnerTotal);
    NeoruDrawTextShadow(&g_gp, g, rx + 18.0f * sc, ry + 10.0f * sc, rw - 36.0f * sc, 24.0f * sc,
                        hdr, NEORU_ARGB(255, 224, 240, 255), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft);

    /* Category Pills (6 categories) */
    const wchar_t* catRu[6] = { L"Все", L"Видения (26)", L"Расходники", L"Снаряжение", L"Артефакты", L"Важное" };
    const wchar_t* catEn[6] = { L"All", L"Visions (26)", L"Consumables", L"Equipment", L"Artifacts", L"Valuables" };
    float cx = rx + 16.0f * sc;
    float cy = ry + 40.0f * sc;
    float cw = (rw - 32.0f * sc - 25.0f * sc) / 6.0f;
    for (int i = 0; i < 6; i++) {
        FfrsDrawPillButton(g, cx + (float)i * (cw + 5.0f * sc), cy, cw, 28.0f * sc,
                           NeoruIsEn() ? catEn[i] : catRu[i], (g_st.spawnerCat == i) ? 1 : 0, false, g_fMini);
    }

    /* Search Bar */
    float sy = ry + 76.0f * sc;
    float sw = rw - 116.0f * sc;
    FfrsDrawCard(g, rx + 16.0f * sc, sy, sw, 32.0f * sc,
                 NEORU_ARGB(200, 10, 20, 34),
                 g_searchFocused ? NEORU_ARGB(245, 118, 222, 255) : NEORU_ARGB(130, 86, 134, 178));
    wchar_t qDisp[96];
    if (g_st.searchQuery[0]) {
        _snwprintf(qDisp, 95, L"%ls%ls", g_st.searchQuery, g_searchFocused ? L"|" : L"");
    } else {
#if NEORU_EN_ONLY
        wcsncpy(qDisp, L"Search item or Vision name (click and type)...", 95);
#else
        wcsncpy(qDisp, FL(L"Поиск по названию RU/EN (кликните и введите)...", L"Search RU/EN name (click and type)..."), 95);
#endif
    }
    NeoruDrawTextShadow(
        &g_gp, g, rx + 26.0f * sc, sy, sw - 20.0f * sc, 32.0f * sc, qDisp,
        g_st.searchQuery[0] ? NEORU_ARGB(255, 240, 248, 255) : NEORU_ARGB(145, 148, 178, 206),
        NEORU_ARGB(150, 0, 0, 0), g_fSmall, g_gp.sfLeft
    );
    FfrsDrawPillButton(g, rx + 22.0f * sc + sw, sy, 78.0f * sc, 32.0f * sc,
                       FL(L"Очистить", L"Clear"), 0, false, g_fMini);

    /* 7 Scrollable Rows */
    float listY = ry + 116.0f * sc;
    float rowStep = 44.0f * sc;
    float rowH = 38.0f * sc;
    for (int i = 0; i < FFRS_MAX_SPAWNER_ROWS; i++) {
        int idx = g_st.spawnerScroll + i;
        if (idx >= g_spawnerTotal) break;
        const FfrsSpawnerRow* it = &g_spawnerCache[idx];
        float y = listY + (float)i * rowStep;
        bool hov = (i == g_hoverRow);
        FfrsDrawCard(g, rx + 16.0f * sc, y, rw - 32.0f * sc, rowH,
                     hov ? NEORU_ARGB(170, 24, 64, 102) : NEORU_ARGB(115, 16, 30, 48),
                     hov ? NEORU_ARGB(200, 118, 210, 255) : NEORU_ARGB(80, 62, 98, 134));

        /* Tag pill */
        const wchar_t* tag = it->isVision ? FL(L"Видение", L"Vision")
                           : (it->cat == 1 ? FL(L"Расход.", L"Item")
                           : (it->cat == 2 ? FL(L"Экип.", L"Equip")
                           : (it->cat == 3 ? FL(L"Артеф.", L"Artif") : FL(L"Важн.", L"Key"))));
        FfrsDrawCard(g, rx + 24.0f * sc, y + 8.0f * sc, 66.0f * sc, 22.0f * sc,
                     it->isVision ? NEORU_ARGB(190, 112, 36, 74) : NEORU_ARGB(175, 22, 54, 86),
                     NEORU_ARGB(130, 140, 186, 222));
        NeoruDrawTextShadow(&g_gp, g, rx + 24.0f * sc, y + 8.0f * sc, 66.0f * sc, 22.0f * sc,
                            tag, NEORU_ARGB(250, 236, 244, 255), NEORU_ARGB(140, 0, 0, 0), g_fMini, g_gp.sfCenter);

        wchar_t nmBuf[128];
        if (NeoruIsEn()) {
            mbstowcs(nmBuf, it->en, 120);
            nmBuf[120] = 0;
        } else {
            wcsncpy(nmBuf, it->ru, 120);
            nmBuf[120] = 0;
        }
        wchar_t fullNm[150];
        _snwprintf(fullNm, 149, L"%ls  (#%d)", nmBuf, it->id);
        NeoruDrawTextShadow(&g_gp, g, rx + 98.0f * sc, y, rw - 296.0f * sc, rowH,
                            fullNm, NEORU_ARGB(248, 232, 242, 252), NEORU_ARGB(160, 0, 0, 0), g_fRow, g_gp.sfLeft);

        /* Action Buttons (+1 / +10 or Unlock / Max MR) */
        float bx1 = rx + rw - 188.0f * sc;
        float bx2 = rx + rw - 102.0f * sc;
        if (it->isVision) {
            FfrsDrawPillButton(g, bx1, y + 5.0f * sc, 80.0f * sc, rowH - 10.0f * sc,
                               FL(L"Открыть", L"Unlock"), 3, false, g_fMini);
            FfrsDrawPillButton(g, bx2, y + 5.0f * sc, 80.0f * sc, rowH - 10.0f * sc,
                               FL(L"Макс. MR", L"Max MR"), 1, false, g_fMini);
        } else {
            FfrsDrawPillButton(g, bx1, y + 5.0f * sc, 80.0f * sc, rowH - 10.0f * sc, L"+1", 1, false, g_fTab);
            FfrsDrawPillButton(g, bx2, y + 5.0f * sc, 80.0f * sc, rowH - 10.0f * sc, L"+10", 2, false, g_fTab);
        }
    }

    /* Bottom Bulk Kit Buttons + Scroll info */
    float bY = ry + rh - 54.0f * sc;
    float bH = 38.0f * sc;
    float gap = 10.0f * sc;
    float bW = (rw - 32.0f * sc - gap * 2.0f) / 3.0f;
    FfrsDrawPillButton(g, rx + 16.0f * sc, bY, bW, bH, FL(L"Стартовый набор зелий", L"Starter Potion Kit"), 2, g_hoverBtn == 0, g_fTab);
    FfrsDrawPillButton(g, rx + 16.0f * sc + bW + gap, bY, bW, bH, FL(L"Открыть все 26 Видений", L"Unlock All 26 Visions"), 3, g_hoverBtn == 1, g_fTab);
    FfrsDrawPillButton(g, rx + 16.0f * sc + (bW + gap) * 2.0f, bY, bW, bH, FL(L"Магицит и кристаллы x50", L"Magicite Pack x50"), 1, g_hoverBtn == 2, g_fTab);
}

static void FfrsDrawAboutTab(void* g, float sc) {
    float x = 22.0f * sc;
    float y = 136.0f * sc;
    float totalW = (float)FFRS_TABLET_W * sc - 44.0f * sc;
    float h = 496.0f * sc;
    float halfW = (totalW - 16.0f * sc) * 0.5f;

    /* Left Card: Save Manager & INI Settings */
    FfrsDrawCard(g, x, y, halfW, h, NEORU_ARGB(140, 11, 22, 37), NEORU_ARGB(120, 88, 134, 174));
    NeoruDrawTextShadow(&g_gp, g, x + 18.0f * sc, y + 14.0f * sc, halfW - 36.0f * sc, 26.0f * sc,
                        FL(L"МЕНЕДЖЕР ЛОКАЛЬНЫХ СЕЙВОВ", L"OFFLINE SAVE BACKUP MANAGER"),
                        NEORU_ARGB(255, 224, 240, 255), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft);

    wchar_t bkInfo[128];
    _snwprintf(bkInfo, 127,
               FL(L"Найдено резервных копий: %d · Последний бэкап: %ls",
                  L"Saved backups found: %d · Latest backup: %ls"),
               g_st.backupCount,
               g_st.lastBackupLabel[0] ? g_st.lastBackupLabel : FL(L"нет", L"none"));
    NeoruDrawTextShadow(&g_gp, g, x + 18.0f * sc, y + 46.0f * sc, halfW - 36.0f * sc, 36.0f * sc,
                        bkInfo, NEORU_ARGB(215, 166, 202, 232), NEORU_ARGB(150, 0, 0, 0), g_fSmall, g_gp.sfLeftWrap);

    FfrsDrawPillButton(g, x + 18.0f * sc, y + 96.0f * sc, halfW - 36.0f * sc, 42.0f * sc,
                       FL(L"Создать резервную копию сейвов сейчас", L"Create Save Backup Now"), 1, g_hoverBtn == 10, g_fRowBold);
    FfrsDrawPillButton(g, x + 18.0f * sc, y + 148.0f * sc, halfW - 36.0f * sc, 42.0f * sc,
                       FL(L"Восстановить последний бэкап сейвов", L"Restore Latest Save Backup"), 2, g_hoverBtn == 11, g_fRowBold);

    NeoruDrawTextShadow(&g_gp, g, x + 18.0f * sc, y + 214.0f * sc, halfW - 36.0f * sc, 24.0f * sc,
                        FL(L"НАСТРОЙКИ МОДА (.INI)", L"MOD SETTINGS (.INI)"),
                        NEORU_ARGB(255, 224, 240, 255), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft);

    FfrsDrawPillButton(g, x + 18.0f * sc, y + 248.0f * sc, halfW - 36.0f * sc, 40.0f * sc,
                       g_st.autosaveIni ? FL(L"Автосохранение флагов в .ini: ВКЛ", L"Autosave toggles to .ini: ON")
                                        : FL(L"Автосохранение флагов в .ini: ВЫКЛ", L"Autosave toggles to .ini: OFF"),
                       g_st.autosaveIni ? 1 : 0, g_hoverBtn == 12, g_fRow);
    FfrsDrawPillButton(g, x + 18.0f * sc, y + 298.0f * sc, halfW - 36.0f * sc, 40.0f * sc,
                       FL(L"Сохранить текущие флаги в ffrs_mod.ini", L"Write Current Toggles to ffrs_mod.ini"),
                       0, g_hoverBtn == 13, g_fRow);
    FfrsDrawPillButton(g, x + 18.0f * sc, y + 348.0f * sc, halfW - 36.0f * sc, 40.0f * sc,
                       FL(L"Сбросить все активные функции (Alt+0)", L"Panic Reset All Toggles (Alt+0)"),
                       4, g_hoverBtn == 14, g_fRowBold);

    NeoruDrawTextShadow(
        &g_gp, g, x + 18.0f * sc, y + 408.0f * sc, halfW - 36.0f * sc, 72.0f * sc,
        FL(L"Полное удаление: закройте игру и удалите файл winhttp.dll из папки FFRS\\Binaries\\Win64. Исходные файлы игры не изменяются.",
           L"Clean uninstall: close the game and delete winhttp.dll from FFRS\\Binaries\\Win64. No game files are modified."),
        NEORU_ARGB(185, 152, 184, 212), NEORU_ARGB(140, 0, 0, 0), g_fSmall, g_gp.sfLeftWrap
    );

    /* Right Card: About & Links (STRICTLY only here, Boosty-first!) */
    float rx = x + halfW + 16.0f * sc;
    FfrsDrawCard(g, rx, y, halfW, h, NEORU_ARGB(140, 11, 22, 37), NEORU_ARGB(120, 88, 134, 174));
    NeoruDrawTextShadow(&g_gp, g, rx + 18.0f * sc, y + 14.0f * sc, halfW - 36.0f * sc, 26.0f * sc,
                        FL(L"О МОД-МЕНЮ И ОБНОВЛЕНИЯ", L"ABOUT & UPDATES"),
                        NEORU_ARGB(255, 224, 240, 255), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft);

#if NEORU_EN_ONLY
    const wchar_t* aboutBody =
        L"FINAL FANTASY RESONANCE · Crystal Tablet v" FFRS_MOD_VERSION_W L"\n"
        L"Author: neoru-droid · Live UE 5.6 Reflection Overlay\n\n"
        L"Hotkeys:\n"
        L"  F1 / L3+R3 : toggle full Crystal Tablet\n"
        L"  F2 : collapsible right-edge battle dock\n"
        L"  Alt+1..8 : instant battle & speed toggles\n"
        L"  Alt+0 : panic rollback of all functions\n"
        L"  ESC : close overlay";
#else
    const wchar_t* aboutBody = FL(
        L"FINAL FANTASY RESONANCE · Кристальная Скрижаль v" FFRS_MOD_VERSION_W L"\n"
        L"Автор: neoru-droid · Совместимо с русским переводом v1.0\n\n"
        L"Горячие клавиши:\n"
        L"  F1 / L3+R3 : открыть или скрыть полную Скрижаль\n"
        L"  F2 : компактная боковая панель во время боя\n"
        L"  Alt+1..8 : быстрые печати боя и скорости\n"
        L"  Alt+0 : мгновенный сброс всех функций\n"
        L"  ESC : закрыть окно меню",
        L"FINAL FANTASY RESONANCE · Crystal Tablet v" FFRS_MOD_VERSION_W L"\n"
        L"Author: neoru-droid · Compatible with Russian Patch v1.0\n\n"
        L"Hotkeys:\n"
        L"  F1 / L3+R3 : toggle full Crystal Tablet\n"
        L"  F2 : collapsible right-edge battle dock\n"
        L"  Alt+1..8 : instant battle & speed toggles\n"
        L"  Alt+0 : panic rollback of all functions\n"
        L"  ESC : close overlay"
    );
#endif
    NeoruDrawTextShadow(&g_gp, g, rx + 18.0f * sc, y + 48.0f * sc, halfW - 36.0f * sc, 225.0f * sc,
                        aboutBody, NEORU_ARGB(235, 214, 232, 248), NEORU_ARGB(150, 0, 0, 0), g_fSmall, g_gp.sfLeftWrap);

#if NEORU_EN_ONLY
    FfrsDrawPillButton(g, rx + 18.0f * sc, y + 342.0f * sc, halfW - 36.0f * sc, 42.0f * sc,
                       L"Releases & Source on GitHub", 1, g_hoverBtn == 22, g_fRowBold);
#else
    FfrsDrawPillButton(g, rx + 18.0f * sc, y + 290.0f * sc, halfW - 36.0f * sc, 42.0f * sc,
                       FL(L"Страница игры и свежие обновления", L"Mod Page & Latest Updates"), 1, g_hoverBtn == 20, g_fRowBold);
    FfrsDrawPillButton(g, rx + 18.0f * sc, y + 342.0f * sc, halfW - 36.0f * sc, 42.0f * sc,
                       FL(L"Поддержать проект на Boosty", L"Support on Boosty"), 3, g_hoverBtn == 21, g_fRowBold);
    FfrsDrawPillButton(g, rx + 18.0f * sc, y + 394.0f * sc, halfW - 36.0f * sc, 42.0f * sc,
                       FL(L"Релизы и исходники на GitHub", L"Releases & Source on GitHub"), 0, g_hoverBtn == 22, g_fRow);
#endif
}

/* =========================================================================
 * Full Render (F1 Tablet OR F2 Compact Battle Dock) -> UpdateLayeredWindow
 * ========================================================================= */
static void FfrsRenderTablet(void* g, int w, int h, float sc) {
    uint64_t th = (uint64_t)w * 31u + (uint64_t)h;
    g_tabletShell.EnsureBaked(&g_gp, w, h, (int)(sc * 100.0f), th, FfrsBakeTabletShell);
    g_tabletShell.BlitToSurface(&g_gp);

    /* Title & Subtitle */
    NeoruDrawTextShadow(
        &g_gp, g, 162.0f * sc, 18.0f * sc, 720.0f * sc, 34.0f * sc,
        FL(L"КРИСТАЛЬНАЯ СКРИЖАЛЬ РЕЗОНАНСА", L"RESONANCE CRYSTAL TABLET"),
        NEORU_ARGB(255, 236, 246, 255), NEORU_ARGB(200, 0, 0, 0), g_fTitle, g_gp.sfLeft
    );
    NeoruDrawTextShadow(
        &g_gp, g, 164.0f * sc, 53.0f * sc, 740.0f * sc, 20.0f * sc,
        FL(L"Бой, отряд, спавнер Видений и менеджер сейвов · F1 скрыть · F2 панель · Alt+0 сброс",
           L"Battle, party, Visions spawner & save manager · F1 hide · F2 dock · Alt+0 reset"),
        NEORU_ARGB(195, 152, 188, 218), NEORU_ARGB(160, 0, 0, 0), g_fSmall, g_gp.sfLeft
    );

    /* Bilingual [RU | EN] Pill Switcher (top-right) */
    float lx = (float)w - 138.0f * sc;
    float ly = 26.0f * sc;
#if !NEORU_EN_ONLY
    FfrsDrawPillButton(g, lx, ly, 44.0f * sc, 30.0f * sc, L"RU", NeoruIsEn() ? 0 : 1, false, g_fTab);
    FfrsDrawPillButton(g, lx + 46.0f * sc, ly, 44.0f * sc, 30.0f * sc, L"EN", NeoruIsEn() ? 1 : 0, false, g_fTab);
#endif
    FfrsDrawPillButton(g, lx + 96.0f * sc, ly, 26.0f * sc, 30.0f * sc, L"×", 0, false, g_fTab);

    /* 5 Tabs */
    const wchar_t* tabRu[FFRS_TAB_COUNT] = { L"БОЙ", L"ОТРЯД", L"СПАВНЕР", L"МИР И ДРОП", L"СЕЙВ И О МОДЕ" };
    const wchar_t* tabEn[FFRS_TAB_COUNT] = { L"BATTLE", L"PARTY", L"SPAWNER", L"WORLD & LOOT", L"SAVE & ABOUT" };
    float tx = 22.0f * sc;
    float ty = 94.0f * sc;
    float tw = 166.0f * sc;
    float thBtn = 34.0f * sc;
    for (int i = 0; i < FFRS_TAB_COUNT; i++) {
        bool act = ((int)g_tab == i);
        float bx = tx + (float)i * (tw + 8.0f * sc);
        FfrsDrawPillButton(g, bx, ty, tw, thBtn, NeoruIsEn() ? tabEn[i] : tabRu[i], act ? 1 : 0, g_hoverTab == i, g_fTab);
        if (act) {
            FfrsDrawDiamond(g, bx + 15.0f * sc, ty + thBtn * 0.5f, 4.0f * sc, 4.0f * sc,
                            NEORU_ARGB(255, 198, 246, 255), NEORU_ARGB(255, 255, 255, 255));
        }
    }

    /* Body */
    if (g_tab == FFRS_TAB_ABOUT) {
        FfrsDrawAboutTab(g, sc);
    } else {
        FfrsDrawLeftColumn(g, sc);
        if (g_tab == FFRS_TAB_SPAWNER) {
            FfrsDrawSpawnerTab(g, sc);
        } else {
            FfrsDrawStandardRightTab(g, sc);
        }
    }

    /* Micro-particles overlay */
    g_particles.Render(&g_gp, g);

    /* Footer Status Strip */
    float fy = (float)h - 33.0f * sc;
    NeoruDrawTextShadow(&g_gp, g, 24.0f * sc, fy, (float)w - 380.0f * sc, 22.0f * sc,
                        g_statusLine, NEORU_ARGB(210, 174, 210, 238), NEORU_ARGB(150, 0, 0, 0), g_fSmall, g_gp.sfLeft);
    wchar_t footR[80];
    _snwprintf(footR, 79, FL(L"FINAL FANTASY RESONANCE v" FFRS_MOD_VERSION_W L" · Геймпад: L3+R3",
                             L"FINAL FANTASY RESONANCE v" FFRS_MOD_VERSION_W L" · Pad: L3+R3"));
    NeoruDrawTextShadow(&g_gp, g, (float)w - 364.0f * sc, fy, 340.0f * sc, 22.0f * sc,
                        footR, NEORU_ARGB(165, 134, 170, 202), NEORU_ARGB(140, 0, 0, 0), g_fMini, g_gp.sfRight);
}

static void FfrsRenderDock(void* g, int w, int h, float sc) {
    uint64_t th = (uint64_t)w * 37u + (uint64_t)h;
    g_dockShell.EnsureBaked(&g_gp, w, h, (int)(sc * 100.0f), th, FfrsBakeDockShell);
    g_dockShell.BlitToSurface(&g_gp);

    /* Dock Header */
    NeoruDrawTextShadow(&g_gp, g, 92.0f * sc, 14.0f * sc, 150.0f * sc, 22.0f * sc,
                        FL(L"РЕЗОНАНС", L"RESONANCE"),
                        NEORU_ARGB(255, 232, 246, 255), NEORU_ARGB(180, 0, 0, 0), g_fSec, g_gp.sfLeft);
    wchar_t cnt[32];
    _snwprintf(cnt, 31, FL(L"Печатей: %d/8", L"Seals: %d/8"), FfrsCountActiveSeals(&g_st));
    NeoruDrawTextShadow(&g_gp, g, 92.0f * sc, 34.0f * sc, 150.0f * sc, 16.0f * sc,
                        cnt, NEORU_ARGB(210, 124, 214, 252), NEORU_ARGB(150, 0, 0, 0), g_fMini, g_gp.sfLeft);
    FfrsDrawPillButton(g, (float)w - 40.0f * sc, 16.0f * sc, 24.0f * sc, 24.0f * sc, L"×", 0, false, g_fTab);

    /* 6 Compact Battle Toggles */
    const int mapRows[6] = { 0, 1, 2, 3, 4, 7 };
    const wchar_t* shortRu[6] = { L"Бог", L"Без MP", L"Оглушение", L"200% Предел", L"Урон", L"Скорость" };
    const wchar_t* shortEn[6] = { L"God Mode", L"Inf MP", L"Stagger", L"200% LB", L"Damage", L"Speed" };

    float y = 66.0f * sc;
    float step = 46.0f * sc;
    for (int i = 0; i < 6; i++) {
        wchar_t dummy[120], hk[24], pill[48];
        int pStyle = 0;
        FfrsGetStandardRow(FFRS_TAB_BATTLE, mapRows[i], dummy, 119, hk, 23, pill, 47, &pStyle);
        bool hov = (i == g_hoverRow);
        FfrsDrawCard(g, 14.0f * sc, y, (float)w - 28.0f * sc, 40.0f * sc,
                     hov ? NEORU_ARGB(170, 24, 74, 116) : NEORU_ARGB(120, 15, 28, 46),
                     pStyle ? NEORU_ARGB(185, 92, 194, 242) : NEORU_ARGB(85, 64, 102, 138));
        NeoruDrawTextShadow(&g_gp, g, 24.0f * sc, y, 140.0f * sc, 40.0f * sc,
                            NeoruIsEn() ? shortEn[i] : shortRu[i],
                            NEORU_ARGB(245, 224, 238, 252), NEORU_ARGB(160, 0, 0, 0), g_fRow, g_gp.sfLeft);
        FfrsDrawPillButton(g, (float)w - 102.0f * sc, y + 6.0f * sc, 80.0f * sc, 28.0f * sc, pill, pStyle, hov, g_fMini);
        y += step;
    }

    /* Quick Action Buttons */
    FfrsDrawPillButton(g, 14.0f * sc, y + 4.0f * sc, (float)w - 28.0f * sc, 36.0f * sc,
                       FL(L"Макс. HP / MP отряду", L"Max Party HP / MP"), 2, g_hoverBtn == 0, g_fTab);
    float half = ((float)w - 36.0f * sc) * 0.5f;
    FfrsDrawPillButton(g, 14.0f * sc, y + 48.0f * sc, half, 34.0f * sc,
                       FL(L"Скрижаль (F1)", L"Tablet (F1)"), 1, g_hoverBtn == 1, g_fMini);
    FfrsDrawPillButton(g, 22.0f * sc + half, y + 48.0f * sc, half, 34.0f * sc,
                       FL(L"Сброс (Alt+0)", L"Reset (Alt+0)"), 4, g_hoverBtn == 2, g_fMini);

    NeoruDrawTextShadow(&g_gp, g, 14.0f * sc, (float)h - 28.0f * sc, (float)w - 28.0f * sc, 20.0f * sc,
                        FL(L"F2 скрыть · Перетащить за шапку", L"F2 hide · Drag header"),
                        NEORU_ARGB(165, 138, 174, 206), NEORU_ARGB(140, 0, 0, 0), g_fMini, g_gp.sfCenter);
}

static void FfrsComputeOverlaySize(int* outW, int* outH, float* outScale) {
    RECT rc = {0, 0, 1920, 1080};
    if (g_gameHwnd && IsWindow(g_gameHwnd)) GetWindowRect(g_gameHwnd, &rc);
    int gw = rc.right - rc.left;
    int gh = rc.bottom - rc.top;
    if (gw < 640) gw = 1280;
    if (gh < 400) gh = 720;

    float sx = (float)(gw - 48) / (float)FFRS_TABLET_W;
    float sy = (float)(gh - 48) / (float)FFRS_TABLET_H;
    float sc = (sx < sy) ? sx : sy;
    if (sc > 1.0f) sc = 1.0f;
    if (sc < 0.62f) sc = 0.62f;
    *outScale = sc;

    if (g_viewMode == FFRS_VIEW_DOCK) {
        *outW = (int)(FFRS_DOCK_W * sc + 0.5f);
        *outH = (int)(FFRS_DOCK_H * sc + 0.5f);
    } else {
        *outW = (int)(FFRS_TABLET_W * sc + 0.5f);
        *outH = (int)(FFRS_TABLET_H * sc + 0.5f);
    }
}

static void FfrsPaintLayered(void) {
    if (!g_ovlHwnd || !g_gp.initialized || g_viewMode == FFRS_VIEW_CLOSED) return;
    LARGE_INTEGER t0, t1, freq;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);

    int w = 0, h = 0;
    float sc = 1.0f;
    FfrsComputeOverlaySize(&w, &h, &sc);
    g_curScale = sc;
    FfrsEnsureFonts(sc);

    NeoruPargbSurface* surf = NeoruGpEnsurePargbSurface(&g_gp, w, h);
    if (!surf || !surf->graphics) return;
    NeoruGpClearSurface(&g_gp, 0u);

    if (g_viewMode == FFRS_VIEW_DOCK) {
        FfrsRenderDock(surf->graphics, w, h, sc);
    } else {
        FfrsRenderTablet(surf->graphics, w, h, sc);
    }

    int ox = (g_viewMode == FFRS_VIEW_DOCK) ? g_dockX : g_tabletX;
    int oy = (g_viewMode == FFRS_VIEW_DOCK) ? g_dockY : g_tabletY;
    float alphaF = g_reveal.Alpha();
    if (alphaF < 0.08f) alphaF = 1.0f;
    BYTE alpha = (BYTE)(alphaF * 255.0f + 0.5f);

    POINT dstPos = { ox, oy + (int)(g_reveal.OffsetY(10.0f) + 0.5f) };
    SIZE dstSz = { w, h };
    POINT srcPos = { 0, 0 };
    BLENDFUNCTION bf = {};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;

    UpdateLayeredWindow(g_ovlHwnd, NULL, &dstPos, &dstSz, surf->hdc, &srcPos, 0, &bf, ULW_ALPHA);

    QueryPerformanceCounter(&t1);
    if (freq.QuadPart > 0) {
        double us = (double)(t1.QuadPart - t0.QuadPart) * 1e6 / (double)freq.QuadPart;
        g_perf.RecordPaintUs(us);
    }
}

/* =========================================================================
 * Actions & Toggle Dispatch
 * ========================================================================= */
static void FfrsToggleBattleSeal(int row) {
    switch (row) {
        case 0:
            g_st.godMode = !g_st.godMode;
            FfrsSetStatus(g_st.godMode ? L"Режим Бога включён." : L"Режим Бога выключен.",
                          g_st.godMode ? L"God Mode enabled." : L"God Mode disabled.");
            break;
        case 1:
            g_st.infMp = !g_st.infMp;
            FfrsSetStatus(g_st.infMp ? L"Бесконечная мана включена." : L"Бесконечная мана выключена.",
                          g_st.infMp ? L"Infinite MP enabled." : L"Infinite MP disabled.");
            break;
        case 2:
            g_st.instantStagger = !g_st.instantStagger;
            FfrsSetStatus(g_st.instantStagger ? L"Мгновенное оглушение включено." : L"Мгновенное оглушение выключено.",
                          g_st.instantStagger ? L"Instant Stagger enabled." : L"Instant Stagger disabled.");
            break;
        case 3:
            g_st.fullLimitBurst = !g_st.fullLimitBurst;
            FfrsSetStatus(g_st.fullLimitBurst ? L"Полный заряд Предела (200% LB) включён." : L"Полный заряд Предела выключен.",
                          g_st.fullLimitBurst ? L"Full 200% Limit Burst enabled." : L"Full Limit Burst disabled.");
            break;
        case 4:
            g_st.dmgMultIdx = (g_st.dmgMultIdx + 1) % 5;
            FfrsSetStatus(L"Множитель урона обновлён.", L"Damage multiplier updated.");
            break;
        case 5:
            g_st.expMrpMultIdx = (g_st.expMrpMultIdx + 1) % 4;
            FfrsSetStatus(L"Множитель Опыта и MRP обновлён.", L"EXP & MRP multiplier updated.");
            break;
        case 6:
            g_st.dropSteal100 = !g_st.dropSteal100;
            FfrsSetStatus(g_st.dropSteal100 ? L"100% шанс дропа и кражи включён." : L"100% дроп выключен.",
                          g_st.dropSteal100 ? L"100% Drop & Steal enabled." : L"100% Drop & Steal disabled.");
            break;
        case 7:
            g_st.speedIdx = (g_st.speedIdx + 1) % 4;
            FfrsSetStatus(L"Скорость боя и мира обновлена.", L"Game speed updated.");
            break;
    }
    FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0);
    FfrsSaveIniIfEnabled();
}

static void FfrsTriggerStandardRow(FfrsTabId tab, int row) {
    if (tab == FFRS_TAB_BATTLE) {
        FfrsToggleBattleSeal(row);
    } else if (tab == FFRS_TAB_PARTY) {
        int uArg = (g_st.selectedUnitIdx == 7) ? -1 : g_st.selectedUnitIdx;
        switch (row) {
            case 0: g_st.selectedUnitIdx = (g_st.selectedUnitIdx + 1) % 8; break;
            case 1: FfrsDispatchGameThread(FFRS_CMD_HEAL_PARTY, 0); break;
            case 2: FfrsDispatchGameThread(FFRS_CMD_ADD_EXP, uArg); break;
            case 3: FfrsDispatchGameThread(FFRS_CMD_BOOST_STATS, uArg); break;
            case 4: FfrsDispatchGameThread(FFRS_CMD_BOOST_HP, uArg); break;
            case 5: FfrsDispatchGameThread(FFRS_CMD_ADD_VISION_MRP, 5000); break;
            case 6: FfrsDispatchGameThread(FFRS_CMD_AWAKEN_VISIONS, 0); break;
            case 7: FfrsDispatchGameThread(FFRS_CMD_WIN_BATTLE, 0); break;
        }
    } else if (tab == FFRS_TAB_WORLD) {
        switch (row) {
            case 0: g_st.noEncounters = !g_st.noEncounters; FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0); FfrsSaveIniIfEnabled(); break;
            case 1: g_st.gilMultIdx = (g_st.gilMultIdx + 1) % 4; FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0); FfrsSaveIniIfEnabled(); break;
            case 2: g_st.dropSteal100 = !g_st.dropSteal100; FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0); FfrsSaveIniIfEnabled(); break;
            case 3: g_st.speedIdx = (g_st.speedIdx + 1) % 4; FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0); FfrsSaveIniIfEnabled(); break;
            case 4: g_st.unlockBattleSpeed = !g_st.unlockBattleSpeed; FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0); FfrsSaveIniIfEnabled(); break;
            case 5: FfrsDispatchGameThread(FFRS_CMD_UNLOCK_DLC, 0); break;
            case 6: FfrsDispatchGameThread(FFRS_CMD_ANALYZE_ALL, 0); break;
            case 7: FfrsResetAllFlags(&g_st); FfrsDispatchGameThread(FFRS_CMD_PANIC_RESET, 0); FfrsSaveIniIfEnabled(); break;
        }
    }
}

/* =========================================================================
 * Window Sync, Fullscreen Guard & Hit-Testing
 * ========================================================================= */
static void FfrsSyncPosition(void) {
    if (!g_gameHwnd || !IsWindow(g_gameHwnd)) return;
    RECT rc;
    if (!GetWindowRect(g_gameHwnd, &rc)) return;
    int gw = rc.right - rc.left;
    int gh = rc.bottom - rc.top;
    int w = 0, h = 0;
    float sc = 1.0f;
    FfrsComputeOverlaySize(&w, &h, &sc);

    if (g_viewMode == FFRS_VIEW_TABLET && !g_userMovedTablet) {
        g_tabletX = rc.left + (gw - w) / 2;
        g_tabletY = rc.top + (gh - h) / 2;
        if (g_tabletX < rc.left + 8) g_tabletX = rc.left + 8;
        if (g_tabletY < rc.top + 8) g_tabletY = rc.top + 8;
    } else if (g_viewMode == FFRS_VIEW_DOCK && !g_userMovedDock) {
        g_dockX = rc.right - w - 18;
        g_dockY = rc.top + (gh - h) / 2;
        if (g_dockX < rc.left + 8) g_dockX = rc.left + 8;
        if (g_dockY < rc.top + 8) g_dockY = rc.top + 8;
    }
}

static bool EnsureGdiplusOnFirstOpen(void) {
    if (g_gp.initialized) return true;
    FfrsEnsureGameHwndHooked();
    if (!g_gameHwnd || !IsWindow(g_gameHwnd)) return false;
    if (!NeoruGpInit(&g_gp)) return false;
    NeoruGpAddMemoryFont(&g_gp, kFfrsOranienbaumTtf, (int)sizeof(kFfrsOranienbaumTtf));
    g_logoImg = NeoruGpDecodePng(&g_gp, kFfrsLogoPng, sizeof(kFfrsLogoPng));
    return true;
}

static void FfrsSetViewMode(FfrsViewMode mode) {
    if (!g_ovlHwnd) return;
    if (mode != FFRS_VIEW_CLOSED) {
        if (!EnsureGdiplusOnFirstOpen()) return;
        if (g_gameHwnd && IsWindow(g_gameHwnd)) {
            NeoruFsSwitchResult fsRes = NeoruFsEnsureBorderlessWin32(&g_fsGuard, g_gameHwnd, NULL, NULL);
            if (fsRes > 0) {
                FfrsSetStatus(NeoruFsStatusText(0), NeoruFsStatusText(1));
            }
        }
    }
    g_viewMode = mode;
    g_hoverRow = -1; g_hoverTab = -1; g_hoverBtn = -1; g_searchFocused = false;
    if (mode != FFRS_VIEW_CLOSED) {
        FfrsSyncPosition();
        g_reveal.Snap(true);
        ClipCursor(NULL);
        int w = 0, h = 0; float sc = 1.0f;
        FfrsComputeOverlaySize(&w, &h, &sc);
        int ox = (mode == FFRS_VIEW_DOCK) ? g_dockX : g_tabletX;
        int oy = (mode == FFRS_VIEW_DOCK) ? g_dockY : g_tabletY;
        ShowWindow(g_ovlHwnd, SW_SHOW);
        SetWindowPos(g_ovlHwnd, HWND_TOPMOST, ox, oy, w, h, SWP_SHOWWINDOW);
        SetForegroundWindow(g_ovlHwnd);
        SetTimer(g_ovlHwnd, 1, 160, NULL);
        if (g_ue.ready) FfrsDispatchGameThread(FFRS_CMD_REFRESH_TELEM, 0);
        FfrsPaintLayered();
    } else {
        g_particles.Clear();
        SetTimer(g_ovlHwnd, 1, 500, NULL);
        ShowWindow(g_ovlHwnd, SW_HIDE);
        if (g_gameHwnd && IsWindow(g_gameHwnd)) {
            SetForegroundWindow(g_gameHwnd);
        }
    }
}

static bool FfrsHandleTabletClick(float lx, float ly) {
    /* Header right buttons: [RU | EN | x] */
    float ruX = (float)FFRS_TABLET_W - 138.0f;
    if (ly >= 22.0f && ly <= 60.0f) {
#if !NEORU_EN_ONLY
        if (lx >= ruX && lx <= ruX + 44.0f) { NeoruSetLangEn(0); g_spawnerDirty = true; FfrsSetStatus(L"Язык интерфейса: Русский.", L"Language: Russian."); return true; }
        if (lx >= ruX + 46.0f && lx <= ruX + 90.0f) { NeoruSetLangEn(1); g_spawnerDirty = true; FfrsSetStatus(L"Язык интерфейса: English.", L"Language: English."); return true; }
#endif
        if (lx >= ruX + 96.0f && lx <= ruX + 124.0f) { FfrsSetViewMode(FFRS_VIEW_CLOSED); return true; }
    }

    /* 5 Tabs */
    if (ly >= 94.0f && ly <= 128.0f) {
        for (int i = 0; i < FFRS_TAB_COUNT; i++) {
            float bx = 22.0f + (float)i * 174.0f;
            if (lx >= bx && lx <= bx + 166.0f) {
                g_tab = (FfrsTabId)i;
                g_selRow = 0;
                g_searchFocused = false;
                return true;
            }
        }
    }

    /* Interactive 8-Facet Crystal Resonator clicks (left column, Tabs 0..3) */
    if (g_tab != FFRS_TAB_ABOUT && lx >= 22.0f && lx <= 348.0f && ly >= 136.0f && ly <= 390.0f) {
        float cx = 22.0f + 163.0f;
        float cy = 136.0f + 157.0f;
        for (int i = 0; i < 8; i++) {
            float sx, sy;
            FfrsGetSpokePos(cx, cy, 60.0f, i, &sx, &sy);
            float dx = lx - sx, dy = ly - sy;
            if (dx * dx + dy * dy <= 24.0f * 24.0f) {
                static const int spokeMap[8] = { 0, 2, 3, 4, 1, 6, 5, 7 };
                if (i == 7) {
                    g_st.noEncounters = !g_st.noEncounters;
                    FfrsDispatchGameThread(FFRS_CMD_APPLY_ALL, 0);
                    FfrsSaveIniIfEnabled();
                } else {
                    FfrsToggleBattleSeal(spokeMap[i]);
                }
                FfrsSpawnCrystalSparks(sx * g_curScale, sy * g_curScale);
                return true;
            }
        }
    }

    /* Tab 4: Save & About */
    if (g_tab == FFRS_TAB_ABOUT) {
        float halfW = ((float)FFRS_TABLET_W - 44.0f - 16.0f) * 0.5f;
        float rx = 22.0f + halfW + 16.0f;
        if (lx >= 40.0f && lx <= 22.0f + halfW - 18.0f) {
            if (ly >= 232.0f && ly <= 274.0f) { FfrsDispatchGameThread(FFRS_CMD_BACKUP_SAVE, 0); return true; }
            if (ly >= 284.0f && ly <= 326.0f) { FfrsDispatchGameThread(FFRS_CMD_RESTORE_SAVE, 0); return true; }
            if (ly >= 384.0f && ly <= 424.0f) { g_st.autosaveIni = !g_st.autosaveIni; FfrsSaveIniForce(); return true; }
            if (ly >= 434.0f && ly <= 474.0f) { FfrsSaveIniForce(); return true; }
            if (ly >= 484.0f && ly <= 524.0f) { FfrsResetAllFlags(&g_st); FfrsDispatchGameThread(FFRS_CMD_PANIC_RESET, 0); return true; }
        }
        if (lx >= rx + 18.0f && lx <= rx + halfW - 18.0f) {
#if NEORU_EN_ONLY
            if (ly >= 478.0f && ly <= 520.0f) {
                FfrsOpenUrlSafe(L"https://github.com/neoru-droid/final-fantasy-resonance-mod-ru/releases");
                return true;
            }
#else
            if (ly >= 426.0f && ly <= 468.0f) {
                FfrsOpenUrlSafe(NeoruIsEn() ? NEORU_OVERLAY_SITE_URL_EN_W(L"final-fantasy-resonance")
                                            : NEORU_OVERLAY_SITE_URL_RU_W(L"final-fantasy-resonance"));
                return true;
            }
            if (ly >= 478.0f && ly <= 520.0f) {
                FfrsOpenUrlSafe(NEORU_OVERLAY_BOOSTY_URL_W(L"final-fantasy-resonance"));
                return true;
            }
            if (ly >= 530.0f && ly <= 572.0f) {
                FfrsOpenUrlSafe(L"https://github.com/neoru-droid/final-fantasy-resonance-mod-ru/releases");
                return true;
            }
#endif
        }
        return false;
    }

    /* Tab 2: Spawner */
    if (g_tab == FFRS_TAB_SPAWNER) {
        float rx = 364.0f, ry = 136.0f, rw = 734.0f, rh = 496.0f;
        /* Category pills */
        if (ly >= ry + 40.0f && ly <= ry + 68.0f && lx >= rx + 16.0f && lx <= rx + rw - 16.0f) {
            float cw = (rw - 32.0f - 25.0f) / 6.0f;
            int idx = (int)((lx - (rx + 16.0f)) / (cw + 5.0f));
            if (idx >= 0 && idx < 6) {
                g_st.spawnerCat = idx;
                g_st.spawnerScroll = 0;
                g_spawnerDirty = true;
                return true;
            }
        }
        /* Search bar & Clear */
        if (ly >= ry + 76.0f && ly <= ry + 108.0f) {
            float sw = rw - 116.0f;
            if (lx >= rx + 16.0f && lx <= rx + 16.0f + sw) { g_searchFocused = true; return true; }
            if (lx >= rx + 22.0f + sw && lx <= rx + rw - 16.0f) {
                g_st.searchQuery[0] = 0; g_st.spawnerScroll = 0; g_spawnerDirty = true; g_searchFocused = false; return true;
            }
        }
        g_searchFocused = false;
        /* Rows */
        if (ly >= ry + 116.0f && ly < ry + 116.0f + FFRS_MAX_SPAWNER_ROWS * 44.0f) {
            int row = (int)((ly - (ry + 116.0f)) / 44.0f);
            int idx = g_st.spawnerScroll + row;
            if (idx >= 0 && idx < g_spawnerTotal) {
                const FfrsSpawnerRow* it = &g_spawnerCache[idx];
                float bx1 = rx + rw - 188.0f;
                float bx2 = rx + rw - 102.0f;
                if (lx >= bx1 && lx <= bx1 + 80.0f) {
                    if (it->isVision) FfrsDispatchGameThread(FFRS_CMD_UNLOCK_VISION, it->id);
                    else FfrsDispatchGameThread(FFRS_CMD_SPAWN_ITEM, (1 << 20) | (it->id & 0xFFFFF));
                    return true;
                }
                if (lx >= bx2 && lx <= bx2 + 80.0f) {
                    if (it->isVision) {
                        FfrsDispatchGameThread(FFRS_CMD_UNLOCK_VISION, it->id);
                        FfrsDispatchGameThread(FFRS_CMD_ADD_VISION_MRP, 9999);
                    } else {
                        FfrsDispatchGameThread(FFRS_CMD_SPAWN_ITEM, (10 << 20) | (it->id & 0xFFFFF));
                    }
                    return true;
                }
            }
        }
        /* Bottom bulk buttons */
        float bY = ry + rh - 54.0f;
        if (ly >= bY && ly <= bY + 38.0f && lx >= rx + 16.0f && lx <= rx + rw - 16.0f) {
            float bW = (rw - 32.0f - 20.0f) / 3.0f;
            int bi = (int)((lx - (rx + 16.0f)) / (bW + 10.0f));
            if (bi == 0) FfrsDispatchGameThread(FFRS_CMD_STARTER_KIT, 0);
            else if (bi == 1) FfrsDispatchGameThread(FFRS_CMD_UNLOCK_ALL_VISIONS, 0);
            else if (bi == 2) FfrsDispatchGameThread(FFRS_CMD_MAGICITE_PACK, 0);
            return true;
        }
        return false;
    }

    /* Tabs 0, 1, 3: Standard 8 rows + 4 bottom quick buttons */
    float rx = 364.0f, ry = 136.0f, rw = 734.0f, rh = 496.0f;
    if (lx >= rx + 16.0f && lx <= rx + rw - 16.0f) {
        if (ly >= ry + 60.0f && ly < ry + 60.0f + 8.0f * 44.0f) {
            int r = (int)((ly - (ry + 60.0f)) / 44.0f);
            if (r >= 0 && r < 8) {
                g_selRow = r;
                FfrsTriggerStandardRow(g_tab, r);
                return true;
            }
        }
        float bY = ry + rh - 54.0f;
        if (ly >= bY && ly <= bY + 38.0f) {
            float bW = (rw - 32.0f - 30.0f) * 0.25f;
            int bi = (int)((lx - (rx + 16.0f)) / (bW + 10.0f));
            if (bi == 0) FfrsDispatchGameThread(FFRS_CMD_ADD_GIL, 100000);
            else if (bi == 1) FfrsDispatchGameThread(FFRS_CMD_HEAL_PARTY, 0);
            else if (bi == 2) FfrsDispatchGameThread(FFRS_CMD_UNLOCK_ALL_VISIONS, 0);
            else if (bi == 3) FfrsDispatchGameThread(FFRS_CMD_BACKUP_SAVE, 0);
            return true;
        }
    }
    return false;
}

static bool FfrsHandleDockClick(float lx, float ly) {
    if (ly >= 12.0f && ly <= 44.0f && lx >= (float)FFRS_DOCK_W - 44.0f) {
        FfrsSetViewMode(FFRS_VIEW_CLOSED);
        return true;
    }
    if (ly >= 66.0f && ly < 66.0f + 6.0f * 46.0f) {
        int i = (int)((ly - 66.0f) / 46.0f);
        static const int mapRows[6] = { 0, 1, 2, 3, 4, 7 };
        if (i >= 0 && i < 6) {
            FfrsToggleBattleSeal(mapRows[i]);
            return true;
        }
    }
    float yBtn = 66.0f + 6.0f * 46.0f;
    if (ly >= yBtn + 4.0f && ly <= yBtn + 40.0f) {
        FfrsDispatchGameThread(FFRS_CMD_HEAL_PARTY, 0);
        return true;
    }
    if (ly >= yBtn + 48.0f && ly <= yBtn + 82.0f) {
        if (lx < (float)FFRS_DOCK_W * 0.5f) {
            FfrsSetViewMode(FFRS_VIEW_TABLET);
        } else {
            FfrsResetAllFlags(&g_st);
            FfrsDispatchGameThread(FFRS_CMD_PANIC_RESET, 0);
        }
        return true;
    }
    return false;
}

/* =========================================================================
 * Subclassing, Window Proc & Foreground-Guarded Input Thread
 * ========================================================================= */
static wchar_t FfrsDecodeCharW(HWND hwnd, WPARAM wp) {
    if (hwnd && IsWindowUnicode(hwnd)) {
        return (wchar_t)wp;
    }
    unsigned int ch = (unsigned int)wp;
    if (ch < 0x80u) return (wchar_t)ch;
    char mb = (char)(ch & 0xFFu);
    wchar_t wc = 0;
    if (MultiByteToWideChar(CP_ACP, 0, &mb, 1, &wc, 1) == 1) return wc;
    return (wchar_t)ch;
}

static LRESULT CALLBACK FfrsGameSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NEORU_GAMETHREAD) {
        FfrsOnGameThreadCmd((int)wp, (int)lp);
        return 0;
    }
    if (g_viewMode != FFRS_VIEW_CLOSED &&
        (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR || msg == WM_SYSKEYDOWN)) {
        if (wp == VK_TAB || wp == VK_RETURN || wp == VK_ESCAPE ||
            wp == VK_UP || wp == VK_DOWN || wp == VK_LEFT || wp == VK_RIGHT || g_searchFocused) {
            return 0;
        }
    }
    WNDPROC orig = (WNDPROC)InterlockedCompareExchangePointer((PVOID*)&g_origGameWndProc, NULL, NULL);
    if (orig) return CallWindowProcW(orig, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static BOOL CALLBACK FfrsFindGameHwndCb(HWND hwnd, LPARAM lp) {
    (void)lp;
    if (hwnd == g_ovlHwnd || !IsWindowVisible(hwnd)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    RECT rc;
    if (!GetWindowRect(hwnd, &rc)) return TRUE;
    if ((rc.right - rc.left) >= 640 && (rc.bottom - rc.top) >= 400) {
        g_gameHwnd = hwnd;
        return FALSE;
    }
    return TRUE;
}

static void FfrsEnsureGameHwndHooked(void) {
    if (g_gameHwnd && IsWindow(g_gameHwnd) &&
        InterlockedCompareExchangePointer((PVOID*)&g_origGameWndProc, NULL, NULL) != NULL) {
        return;
    }
    if (!g_gameHwnd || !IsWindow(g_gameHwnd)) {
        g_gameHwnd = NULL;
        InterlockedExchangePointer((PVOID*)&g_origGameWndProc, NULL);
        EnumWindows(FfrsFindGameHwndCb, 0);
    }
    if (g_gameHwnd) {
        WNDPROC cur = (WNDPROC)GetWindowLongPtrW(g_gameHwnd, GWLP_WNDPROC);
        if (cur && cur != FfrsGameSubclassProc) {
            InterlockedExchangePointer((PVOID*)&g_origGameWndProc, (PVOID)cur);
            MemoryBarrier();
            SetLastError(0);
            WNDPROC prev = (WNDPROC)SetWindowLongPtrW(g_gameHwnd, GWLP_WNDPROC, (LONG_PTR)FfrsGameSubclassProc);
            if (!prev && GetLastError() != 0) {
                InterlockedExchangePointer((PVOID*)&g_origGameWndProc, NULL);
            } else if (prev && prev != FfrsGameSubclassProc && prev != cur) {
                InterlockedExchangePointer((PVOID*)&g_origGameWndProc, (PVOID)prev);
            }
        }
    }
}

static LRESULT CALLBACK FfrsOvlWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEMOVE: {
            int px = (int)(short)LOWORD(lp), py = (int)(short)HIWORD(lp);
            if (g_dragging) {
                POINT pt; GetCursorPos(&pt);
                if (g_viewMode == FFRS_VIEW_DOCK) {
                    g_dockX = pt.x - g_dragOffset.x; g_dockY = pt.y - g_dragOffset.y; g_userMovedDock = true;
                } else {
                    g_tabletX = pt.x - g_dragOffset.x; g_tabletY = pt.y - g_dragOffset.y; g_userMovedTablet = true;
                }
                FfrsPaintLayered();
                return 0;
            }
            float sc = (g_curScale > 0.1f) ? g_curScale : 1.0f;
            float lx = (float)px / sc, ly = (float)py / sc;
            int prevR = g_hoverRow, prevT = g_hoverTab;
            g_hoverRow = -1; g_hoverTab = -1;
            if (g_viewMode == FFRS_VIEW_DOCK) {
                if (ly >= 66.0f && ly < 66.0f + 6.0f * 46.0f) g_hoverRow = (int)((ly - 66.0f) / 46.0f);
            } else if (g_viewMode == FFRS_VIEW_TABLET) {
                if (ly >= 94.0f && ly <= 128.0f && lx >= 22.0f) {
                    int ti = (int)((lx - 22.0f) / 174.0f);
                    if (ti >= 0 && ti < FFRS_TAB_COUNT) g_hoverTab = ti;
                } else if (g_tab != FFRS_TAB_ABOUT && lx >= 380.0f && lx <= 1082.0f) {
                    float base = (g_tab == FFRS_TAB_SPAWNER) ? 252.0f : 196.0f;
                    int maxR = (g_tab == FFRS_TAB_SPAWNER) ? FFRS_MAX_SPAWNER_ROWS : 8;
                    if (ly >= base && ly < base + (float)maxR * 44.0f) {
                        g_hoverRow = (int)((ly - base) / 44.0f);
                    }
                }
            }
            if (prevR != g_hoverRow || prevT != g_hoverTab) FfrsPaintLayered();
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int px = (int)(short)LOWORD(lp), py = (int)(short)HIWORD(lp);
            float sc = (g_curScale > 0.1f) ? g_curScale : 1.0f;
            float lx = (float)px / sc, ly = (float)py / sc;
            bool handled = (g_viewMode == FFRS_VIEW_DOCK) ? FfrsHandleDockClick(lx, ly) : FfrsHandleTabletClick(lx, ly);
            if (!handled) {
                /* Header drag */
                float hdrH = (g_viewMode == FFRS_VIEW_DOCK) ? 56.0f : 84.0f;
                if (ly <= hdrH) {
                    g_dragging = true;
                    g_dragOffset.x = px; g_dragOffset.y = py;
                    SetCapture(hwnd);
                }
            }
            if (g_viewMode != FFRS_VIEW_CLOSED) FfrsPaintLayered();
            return 0;
        }
        case WM_LBUTTONUP:
            if (g_dragging) { g_dragging = false; ReleaseCapture(); }
            return 0;
        case WM_MOUSEWHEEL: {
            if (g_viewMode == FFRS_VIEW_TABLET && g_tab == FFRS_TAB_SPAWNER) {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                g_st.spawnerScroll += (delta > 0) ? -2 : 2;
                int maxS = g_spawnerTotal - FFRS_MAX_SPAWNER_ROWS;
                if (maxS < 0) maxS = 0;
                if (g_st.spawnerScroll < 0) g_st.spawnerScroll = 0;
                if (g_st.spawnerScroll > maxS) g_st.spawnerScroll = maxS;
                FfrsPaintLayered();
            }
            return 0;
        }
        case WM_CHAR: {
            if (g_viewMode == FFRS_VIEW_TABLET && g_tab == FFRS_TAB_SPAWNER && g_searchFocused) {
                wchar_t ch = FfrsDecodeCharW(hwnd, wp);
                size_t len = wcslen(g_st.searchQuery);
                if (ch == 8) { /* Backspace */
                    if (len > 0) { g_st.searchQuery[len - 1] = 0; g_st.spawnerScroll = 0; g_spawnerDirty = true; }
                } else if (ch >= 32 && len < 44) {
                    g_st.searchQuery[len] = ch; g_st.searchQuery[len + 1] = 0; g_st.spawnerScroll = 0; g_spawnerDirty = true;
                }
                FfrsPaintLayered();
            }
            return 0;
        }
        case WM_TIMER: {
            DWORD now = GetTickCount();
            float dt = (g_lastTickMs > 0 && now >= g_lastTickMs) ? ((float)(now - g_lastTickMs) * 0.001f) : 0.033f;
            g_lastTickMs = now;
            if (dt > 0.1f) dt = 0.033f;

            FfrsEnsureGameHwndHooked();
            if (!g_ue.ready) {
                uint32_t backoff = FfrsUeInitBackoffMs(g_ueInitFailures);
                if (FfrsShouldAttemptUeInit(g_ue.ready, (uint32_t)now, g_lastUeInitAttemptMs, backoff)) {
                    g_lastUeInitAttemptMs = now ? (uint32_t)now : 1u;
                    if (UeInit()) {
                        g_ueInitFailures = 0;
                        g_st.ueReady = true;
                        FfrsOnUeReady();
                    } else {
                        g_ueInitFailures++;
                    }
                }
            }
            if (g_ue.ready) FfrsOnPeriodicTick(g_viewMode != FFRS_VIEW_CLOSED);

            if (g_viewMode != FFRS_VIEW_CLOSED) {
                if (!IsGameWindowFocused()) {
                    ShowWindow(g_ovlHwnd, SW_HIDE);
                } else {
                    if (!IsWindowVisible(g_ovlHwnd)) ShowWindow(g_ovlHwnd, SW_SHOWNOACTIVATE);
                    if (NeoruFsConsumeResyncTick(&g_fsGuard)) FfrsSyncPosition();
                    g_crystalPulse += dt * 2.2f;
                    g_reveal.Step(dt);
                    g_particles.Step(dt, true);
                    FfrsPaintLayered();
                }
            }
            return 0;
        }
        case WM_NEORU_TOGGLE_VIEW: {
            FfrsViewMode want = (FfrsViewMode)wp;
            FfrsSetViewMode(g_viewMode == want ? FFRS_VIEW_CLOSED : want);
            return 0;
        }
        case WM_NEORU_HOTKEY_CMD: {
            int idx = (int)wp;
            if (idx == 99) {
                FfrsResetAllFlags(&g_st);
                FfrsDispatchGameThread(FFRS_CMD_PANIC_RESET, 0);
                FfrsSaveIniIfEnabled();
            } else if (idx >= 0 && idx < 8) {
                FfrsToggleBattleSeal(idx);
            }
            if (g_viewMode != FFRS_VIEW_CLOSED) FfrsPaintLayered();
            return 0;
        }
        case WM_NEORU_NAV_KEY: {
            int k = (int)wp;
            if (g_viewMode == FFRS_VIEW_CLOSED) return 0;
            if (k == VK_ESCAPE) {
                if (g_searchFocused) { g_searchFocused = false; }
                else { FfrsSetViewMode(FFRS_VIEW_CLOSED); }
                return 0;
            }
            if (g_viewMode == FFRS_VIEW_TABLET && !g_searchFocused) {
                if (k == VK_TAB) { g_tab = (FfrsTabId)(((int)g_tab + 1) % FFRS_TAB_COUNT); g_selRow = 0; }
                else if (k == VK_UP) {
                    if (g_tab == FFRS_TAB_SPAWNER) { if (g_st.spawnerScroll > 0) g_st.spawnerScroll--; }
                    else g_selRow = (g_selRow + 7) % 8;
                } else if (k == VK_DOWN) {
                    if (g_tab == FFRS_TAB_SPAWNER) {
                        int maxS = g_spawnerTotal - FFRS_MAX_SPAWNER_ROWS;
                        if (g_st.spawnerScroll < maxS) g_st.spawnerScroll++;
                    } else g_selRow = (g_selRow + 1) % 8;
                } else if (k == VK_RETURN && g_tab != FFRS_TAB_SPAWNER && g_tab != FFRS_TAB_ABOUT) {
                    FfrsTriggerStandardRow(g_tab, g_selRow);
                }
            }
            FfrsPaintLayered();
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static DWORD WINAPI FfrsInputThread(LPVOID lp) {
    (void)lp;
    EnsureXInput();
    bool prevF1 = false, prevF2 = false, prevAlt0 = false, prevAlt[8] = {0}, prevNav[5] = {0};
    uint16_t prevPad = 0;
    const int navVk[5] = { VK_UP, VK_DOWN, VK_TAB, VK_RETURN, VK_ESCAPE };

    while (true) {
        Sleep(30);
        if (!g_ovlHwnd) continue;
        if (!IsGameWindowFocused()) continue;

        bool f1 = (GetAsyncKeyState(VK_F1) & 0x8000) != 0;
        bool f2 = (GetAsyncKeyState(VK_F2) & 0x8000) != 0;
        if (f1 && !prevF1) PostMessageW(g_ovlHwnd, WM_NEORU_TOGGLE_VIEW, FFRS_VIEW_TABLET, 0);
        if (f2 && !prevF2) PostMessageW(g_ovlHwnd, WM_NEORU_TOGGLE_VIEW, FFRS_VIEW_DOCK, 0);
        prevF1 = f1; prevF2 = f2;

        bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        bool a0 = alt && ((GetAsyncKeyState('0') & 0x8000) != 0);
        if (a0 && !prevAlt0) PostMessageW(g_ovlHwnd, WM_NEORU_HOTKEY_CMD, 99, 0);
        prevAlt0 = a0;

        for (int i = 0; i < 8; i++) {
            bool down = alt && ((GetAsyncKeyState('1' + i) & 0x8000) != 0);
            if (down && !prevAlt[i]) PostMessageW(g_ovlHwnd, WM_NEORU_HOTKEY_CMD, (WPARAM)i, 0);
            prevAlt[i] = down;
        }

        if (g_viewMode != FFRS_VIEW_CLOSED) {
            for (int i = 0; i < 5; i++) {
                bool down = (GetAsyncKeyState(navVk[i]) & 0x8000) != 0;
                if (down && !prevNav[i]) PostMessageW(g_ovlHwnd, WM_NEORU_NAV_KEY, (WPARAM)navVk[i], 0);
                prevNav[i] = down;
            }
        }

        if (g_xinputGetState) {
            UeXInputState xst;
            if (g_xinputGetState(0, &xst) == 0) {
                uint16_t b = xst.Gamepad.wButtons;
                bool l3r3 = (b & 0x0040) && (b & 0x0080);
                bool prevL3R3 = (prevPad & 0x0040) && (prevPad & 0x0080);
                if (l3r3 && !prevL3R3) PostMessageW(g_ovlHwnd, WM_NEORU_TOGGLE_VIEW, FFRS_VIEW_TABLET, 0);
                if (g_viewMode != FFRS_VIEW_CLOSED) {
                    if ((b & 0x0001) && !(prevPad & 0x0001)) PostMessageW(g_ovlHwnd, WM_NEORU_NAV_KEY, VK_UP, 0);
                    if ((b & 0x0002) && !(prevPad & 0x0002)) PostMessageW(g_ovlHwnd, WM_NEORU_NAV_KEY, VK_DOWN, 0);
                    if (((b & 0x0100) && !(prevPad & 0x0100)) || ((b & 0x0200) && !(prevPad & 0x0200)))
                        PostMessageW(g_ovlHwnd, WM_NEORU_NAV_KEY, VK_TAB, 0);
                    if ((b & 0x1000) && !(prevPad & 0x1000)) PostMessageW(g_ovlHwnd, WM_NEORU_NAV_KEY, VK_RETURN, 0);
                    if ((b & 0x2000) && !(prevPad & 0x2000)) PostMessageW(g_ovlHwnd, WM_NEORU_NAV_KEY, VK_ESCAPE, 0);
                }
                prevPad = b;
            }
        }
    }
    return 0;
}

static DWORD WINAPI FfrsUiThread(LPVOID lp) {
    (void)lp;
    Sleep(1800);
    NeoruFsGuardInit(&g_fsGuard);
    g_perf.BeginSession();
    FfrsOnInit();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = FfrsOvlWndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"NeoruFfrsCrystalTablet";
    RegisterClassExW(&wc);

    g_ovlHwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"FFRS Crystal Tablet",
        WS_POPUP, 100, 100, FFRS_TABLET_W, FFRS_TABLET_H,
        NULL, NULL, wc.hInstance, NULL
    );
    if (!g_ovlHwnd) return 0;

    SetTimer(g_ovlHwnd, 1, 500, NULL);
    CreateThread(NULL, 0, FfrsInputThread, NULL, 0, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

static void FfrsStartRuntime(void) {
    CreateThread(NULL, 0, FfrsUiThread, NULL, 0, NULL);
}

#endif /* FFRS_CRYSTAL_UI_H */
