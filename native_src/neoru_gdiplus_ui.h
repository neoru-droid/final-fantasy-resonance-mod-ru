#ifndef NEORU_GDIPLUS_UI_H
#define NEORU_GDIPLUS_UI_H

/*
 * neoru_gdiplus_ui.h - Reusable self-contained Windows GDI+ flat API UI header.
 *
 * Features:
 * - Zero link-time dependency on gdiplus.lib or shlwapi.lib (dynamic GetProcAddress).
 * - Compile-time EN-only string stripping via NEORU_EN_ONLY / NEORU_L(ru, en).
 * - GenericTypographic cloned StringFormats (sfLeft/sfCenter/sfRight/sfLeftWrap/sfCenterWrap)
 *   with NoWrap | MeasureTrailingSpaces (0x1000 | 0x0800) to avoid GDI+ spacing jitter.
 * - TextRenderingHintAntiAlias (4) + TextContrast (2) configured automatically on graphics.
 * - Single shared PrivateFontCollection per instance to avoid GDI+ multi-collection cache bugs.
 * - High-craft UI primitives: NeoruDrawRectBtn, NeoruDrawTextShadow, NeoruGpDecodePng,
 *   and NeoruGpEnsurePargbSurface (32bpp PARGB top-down DIB for UpdateLayeredWindow and raw dumps).
 */

#include <windows.h>
#include <objidl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef NEORU_EN_ONLY
#define NEORU_EN_ONLY 0
#endif

#if NEORU_EN_ONLY
#ifndef NEORU_CUSTOM_LANG
static inline int NeoruIsEn(void) { return 1; }
static inline void NeoruSetLangEn(int isEn) { (void)isEn; }
#endif
#define NEORU_L(ru, en) (en)
#else
#ifndef NEORU_CUSTOM_LANG
static inline int *NeoruLangStatePtr(void) {
    static int s_langEn = 0;
    return &s_langEn;
}
static inline int NeoruIsEn(void) { return *NeoruLangStatePtr(); }
static inline void NeoruSetLangEn(int isEn) { *NeoruLangStatePtr() = isEn ? 1 : 0; }
#else
int NeoruIsEn(void);
#endif
#define NEORU_L(ru, en) (NeoruIsEn() ? (en) : (ru))
#endif

/* Standard Boosty-first About-tab overlay URLs (slug must be a wide string literal, e.g. L"lost-bitcoin") */
#define NEORU_OVERLAY_SITE_URL_RU_W(slug) \
    L"https://neoru-droid.com/games/" slug L"/?utm_source=overlay&utm_campaign=" slug
#define NEORU_OVERLAY_SITE_URL_EN_W(slug) \
    L"https://neoru-droid.com/en/games/" slug L"/?utm_source=overlay&utm_campaign=" slug
#define NEORU_OVERLAY_BOOSTY_URL_W(slug) \
    L"https://boosty.to/cd_tixo?utm_source=overlay&utm_campaign=" slug

/* GDI+ constants */
#define GP_PIXEL_FORMAT_32BPP_PARGB 0x000E200B
#define NEORU_SMOOTHING_NONE 3
#define NEORU_SMOOTHING_ANTIALIAS 4
#define NEORU_TEXT_HINT_ANTIALIAS 4
#define NEORU_TEXT_CONTRAST_DEFAULT 2u
#define NEORU_INTERP_HQ_BICUBIC 7
#define NEORU_COMP_QUALITY_HQ 2
#define NEORU_UNIT_PIXEL 2
#define NEORU_FONT_REGULAR 0
#define NEORU_FONT_BOLD 1
#define NEORU_FONT_ITALIC 2
#define NEORU_ALIGN_NEAR 0
#define NEORU_ALIGN_CENTER 1
#define NEORU_ALIGN_FAR 2
#define NEORU_TRIM_WORD 2
#define NEORU_TRIM_ELLIPSIS_CHAR 3
#define NEORU_SF_MEASURE_TRAILING 0x0800
#define NEORU_SF_NO_WRAP 0x1000
#define NEORU_SF_SINGLE_LINE (NEORU_SF_NO_WRAP | NEORU_SF_MEASURE_TRAILING)
#define NEORU_GRADIENT_HORIZONTAL 0
#define NEORU_GRADIENT_VERTICAL 1
#define NEORU_WRAP_TILE_FLIP_XY 3
#define NEORU_MAX_SURFACE_DIM 16384

#define NEORU_ARGB(a, r, g, b) \
    ((((uint32_t)(a) & 0xFFu) << 24) | \
     (((uint32_t)(r) & 0xFFu) << 16) | \
     (((uint32_t)(g) & 0xFFu) << 8)  | \
     ((uint32_t)(b) & 0xFFu))

typedef struct NeoruRectF {
    float X;
    float Y;
    float Width;
    float Height;
} NeoruRectF;

typedef struct NeoruGpStartupInput {
    uint32_t GdiplusVersion;
    void *DebugEventCallback;
    BOOL SuppressBackgroundThread;
    BOOL SuppressExternalCodecs;
} NeoruGpStartupInput;

/* Flat GDI+ and Shlwapi function pointer types */
typedef int (WINAPI *NeoruGdiplusStartupFn)(ULONG_PTR *, const NeoruGpStartupInput *, void *);
typedef void (WINAPI *NeoruGdiplusShutdownFn)(ULONG_PTR);

typedef int (WINAPI *NeoruGdipCreateFromHDCFn)(HDC, void **);
typedef int (WINAPI *NeoruGdipGetImageGraphicsContextFn)(void *, void **);
typedef int (WINAPI *NeoruGdipDeleteGraphicsFn)(void *);
typedef int (WINAPI *NeoruGdipSetSmoothingModeFn)(void *, int);
typedef int (WINAPI *NeoruGdipGetSmoothingModeFn)(void *, int *);
typedef int (WINAPI *NeoruGdipSetTextRenderingHintFn)(void *, int);
typedef int (WINAPI *NeoruGdipSetTextContrastFn)(void *, UINT);
typedef int (WINAPI *NeoruGdipSetInterpolationModeFn)(void *, int);
typedef int (WINAPI *NeoruGdipSetPixelOffsetModeFn)(void *, int);
typedef int (WINAPI *NeoruGdipSetCompositingQualityFn)(void *, int);
typedef int (WINAPI *NeoruGdipGraphicsClearFn)(void *, uint32_t);

typedef int (WINAPI *NeoruGdipStringFormatGetGenericTypographicFn)(void **);
typedef int (WINAPI *NeoruGdipCloneStringFormatFn)(const void *, void **);
typedef int (WINAPI *NeoruGdipSetStringFormatAlignFn)(void *, int);
typedef int (WINAPI *NeoruGdipSetStringFormatLineAlignFn)(void *, int);
typedef int (WINAPI *NeoruGdipSetStringFormatFlagsFn)(void *, int);
typedef int (WINAPI *NeoruGdipSetStringFormatTrimmingFn)(void *, int);
typedef int (WINAPI *NeoruGdipDeleteStringFormatFn)(void *);

typedef int (WINAPI *NeoruGdipNewPrivateFontCollectionFn)(void **);
typedef int (WINAPI *NeoruGdipDeletePrivateFontCollectionFn)(void **);
typedef int (WINAPI *NeoruGdipPrivateAddMemoryFontFn)(void *, const void *, int);
typedef int (WINAPI *NeoruGdipGetFontCollectionFamilyCountFn)(void *, int *);
typedef int (WINAPI *NeoruGdipGetFontCollectionFamilyListFn)(void *, int, void **, int *);
typedef int (WINAPI *NeoruGdipCreateFontFamilyFromNameFn)(const WCHAR *, void *, void **);
typedef int (WINAPI *NeoruGdipDeleteFontFamilyFn)(void *);
typedef int (WINAPI *NeoruGdipCreateFontFn)(const void *, float, int, int, void **);
typedef int (WINAPI *NeoruGdipDeleteFontFn)(void *);

typedef int (WINAPI *NeoruGdipCreateSolidFillFn)(uint32_t, void **);
typedef int (WINAPI *NeoruGdipCreateLineBrushFromRectFn)(
    const NeoruRectF *, uint32_t, uint32_t, int, int, void **
);
typedef int (WINAPI *NeoruGdipDeleteBrushFn)(void *);
typedef int (WINAPI *NeoruGdipCreatePen1Fn)(uint32_t, float, int, void **);
typedef int (WINAPI *NeoruGdipDeletePenFn)(void *);

typedef int (WINAPI *NeoruGdipFillRectangleFn)(void *, void *, float, float, float, float);
typedef int (WINAPI *NeoruGdipDrawRectangleFn)(void *, void *, float, float, float, float);
typedef int (WINAPI *NeoruGdipDrawLineFn)(void *, void *, float, float, float, float);
typedef int (WINAPI *NeoruGdipFillEllipseFn)(void *, void *, float, float, float, float);
typedef int (WINAPI *NeoruGdipDrawEllipseFn)(void *, void *, float, float, float, float);

typedef int (WINAPI *NeoruGdipCreatePathFn)(int, void **);
typedef int (WINAPI *NeoruGdipDeletePathFn)(void *);
typedef int (WINAPI *NeoruGdipAddPathArcFn)(void *, float, float, float, float, float, float);
typedef int (WINAPI *NeoruGdipClosePathFigureFn)(void *);
typedef int (WINAPI *NeoruGdipFillPathFn)(void *, void *, void *);
typedef int (WINAPI *NeoruGdipDrawPathFn)(void *, void *, void *);

typedef int (WINAPI *NeoruGdipDrawStringFn)(
    void *, const WCHAR *, int, const void *, const NeoruRectF *, const void *, const void *
);
typedef int (WINAPI *NeoruGdipMeasureStringFn)(
    void *, const WCHAR *, int, const void *, const NeoruRectF *, const void *,
    NeoruRectF *, int *, int *
);

typedef int (WINAPI *NeoruGdipCreateBitmapFromScan0Fn)(int, int, int, int, BYTE *, void **);
typedef int (WINAPI *NeoruGdipLoadImageFromStreamFn)(IStream *, void **);
typedef int (WINAPI *NeoruGdipDrawImageRectFn)(void *, void *, float, float, float, float);
typedef int (WINAPI *NeoruGdipDrawImageRectIFn)(void *, void *, int, int, int, int);
typedef int (WINAPI *NeoruGdipGetImageWidthFn)(void *, UINT *);
typedef int (WINAPI *NeoruGdipGetImageHeightFn)(void *, UINT *);
typedef int (WINAPI *NeoruGdipDisposeImageFn)(void *);

typedef IStream *(WINAPI *NeoruSHCreateMemStreamFn)(const BYTE *, UINT);

/* Single process-wide refcounted GdiplusStartup token marker */
#define NEORU_GP_SHARED_TOKEN 1

typedef struct NeoruPargbSurface {
    HDC hdc;
    HBITMAP hbmp;
    HGDIOBJ oldBmp;
    void *bits;
    void *bitmap;
    void *graphics;
    int width;
    int height;
    int stride;
} NeoruPargbSurface;

typedef struct NeoruGp {
    HMODULE hGdiplus;
    HMODULE hShlwapi;
    ULONG_PTR token;
    int initialized;
    int ownsRuntimeRef;

    /* Lifecycle */
    NeoruGdiplusStartupFn Startup;
    NeoruGdiplusShutdownFn Shutdown;

    /* Graphics */
    NeoruGdipCreateFromHDCFn CreateFromHDC;
    NeoruGdipGetImageGraphicsContextFn GetImageGraphicsContext;
    NeoruGdipDeleteGraphicsFn DeleteGraphics;
    NeoruGdipSetSmoothingModeFn SetSmoothingMode;
    NeoruGdipGetSmoothingModeFn GetSmoothingMode;
    NeoruGdipSetTextRenderingHintFn SetTextRenderingHint;
    NeoruGdipSetTextContrastFn SetTextContrast;
    NeoruGdipSetInterpolationModeFn SetInterpolationMode;
    NeoruGdipSetPixelOffsetModeFn SetPixelOffsetMode;
    NeoruGdipSetCompositingQualityFn SetCompositingQuality;
    NeoruGdipGraphicsClearFn GraphicsClear;

    /* String formats */
    NeoruGdipStringFormatGetGenericTypographicFn StringFormatGetGenericTypographic;
    NeoruGdipCloneStringFormatFn CloneStringFormat;
    NeoruGdipSetStringFormatAlignFn SetStringFormatAlign;
    NeoruGdipSetStringFormatLineAlignFn SetStringFormatLineAlign;
    NeoruGdipSetStringFormatFlagsFn SetStringFormatFlags;
    NeoruGdipSetStringFormatTrimmingFn SetStringFormatTrimming;
    NeoruGdipDeleteStringFormatFn DeleteStringFormat;

    /* Fonts and single PrivateFontCollection */
    NeoruGdipNewPrivateFontCollectionFn NewPrivateFontCollection;
    NeoruGdipDeletePrivateFontCollectionFn DeletePrivateFontCollection;
    NeoruGdipPrivateAddMemoryFontFn PrivateAddMemoryFont;
    NeoruGdipGetFontCollectionFamilyCountFn GetFontCollectionFamilyCount;
    NeoruGdipGetFontCollectionFamilyListFn GetFontCollectionFamilyList;
    NeoruGdipCreateFontFamilyFromNameFn CreateFontFamilyFromName;
    NeoruGdipDeleteFontFamilyFn DeleteFontFamily;
    NeoruGdipCreateFontFn CreateFont;
    NeoruGdipDeleteFontFn DeleteFont;

    /* Brushes, pens, shapes, paths, text */
    NeoruGdipCreateSolidFillFn CreateSolidFill;
    NeoruGdipCreateLineBrushFromRectFn CreateLineBrushFromRect;
    NeoruGdipDeleteBrushFn DeleteBrush;
    NeoruGdipCreatePen1Fn CreatePen1;
    NeoruGdipDeletePenFn DeletePen;
    NeoruGdipFillRectangleFn FillRectangle;
    NeoruGdipDrawRectangleFn DrawRectangle;
    NeoruGdipDrawLineFn DrawLine;
    NeoruGdipFillEllipseFn FillEllipse;
    NeoruGdipDrawEllipseFn DrawEllipse;
    NeoruGdipCreatePathFn CreatePath;
    NeoruGdipDeletePathFn DeletePath;
    NeoruGdipAddPathArcFn AddPathArc;
    NeoruGdipClosePathFigureFn ClosePathFigure;
    NeoruGdipFillPathFn FillPath;
    NeoruGdipDrawPathFn DrawPath;
    NeoruGdipDrawStringFn DrawString;
    NeoruGdipMeasureStringFn MeasureString;

    /* Bitmaps and PNG streams */
    NeoruGdipCreateBitmapFromScan0Fn CreateBitmapFromScan0;
    NeoruGdipLoadImageFromStreamFn LoadImageFromStream;
    NeoruGdipDrawImageRectFn DrawImageRect;
    NeoruGdipDrawImageRectIFn DrawImageRectI;
    NeoruGdipGetImageWidthFn GetImageWidth;
    NeoruGdipGetImageHeightFn GetImageHeight;
    NeoruGdipDisposeImageFn DisposeImage;
    NeoruSHCreateMemStreamFn SHCreateMemStream;

    /* Shared process-wide private font collection and prebuilt typographic formats */
    void *pfc;
    void *sfLeft;
    void *sfCenter;
    void *sfRight;
    void *sfLeftWrap;
    void *sfCenterWrap;

    /* Reusable 32bpp PARGB surface for UpdateLayeredWindow and offline preview */
    NeoruPargbSurface surface;
} NeoruGp;

static inline int NeoruLoadProc(HMODULE mod, const char *name, void *outFnPtr) {
    FARPROC sym;
    if (!mod || !name || !outFnPtr) return 0;
    sym = GetProcAddress(mod, name);
    if (!sym) return 0;
    memcpy(outFnPtr, &sym, sizeof(sym));
    return 1;
}

static inline void NeoruReleaseStream(IStream *stream) {
    if (!stream) return;
#ifdef __cplusplus
    stream->Release();
#else
    stream->lpVtbl->Release(stream);
#endif
}

static inline void NeoruGpConfigureGraphics(const NeoruGp *gp, void *g) {
    if (!gp || !g) return;
    gp->SetSmoothingMode(g, NEORU_SMOOTHING_ANTIALIAS);
    gp->SetTextRenderingHint(g, NEORU_TEXT_HINT_ANTIALIAS);
    gp->SetTextContrast(g, NEORU_TEXT_CONTRAST_DEFAULT);
    gp->SetInterpolationMode(g, NEORU_INTERP_HQ_BICUBIC);
    gp->SetCompositingQuality(g, NEORU_COMP_QUALITY_HQ);
}

static inline void *NeoruGpCloneTypographicFormat(
    const NeoruGp *gp,
    const void *baseFmt,
    int align,
    int lineAlign,
    int flags,
    int trimming
) {
    void *fmt = NULL;
    if (!gp || !baseFmt) return NULL;
    if (gp->CloneStringFormat(baseFmt, &fmt) != 0 || !fmt) return NULL;
    gp->SetStringFormatAlign(fmt, align);
    gp->SetStringFormatLineAlign(fmt, lineAlign);
    gp->SetStringFormatFlags(fmt, flags);
    gp->SetStringFormatTrimming(fmt, trimming);
    return fmt;
}

static inline void NeoruGpDestroyPargbSurface(NeoruGp *gp) {
    NeoruPargbSurface *s;
    if (!gp) return;
    s = &gp->surface;
    if (s->graphics && gp->DeleteGraphics) {
        gp->DeleteGraphics(s->graphics);
    }
    if (s->bitmap && gp->DisposeImage) {
        gp->DisposeImage(s->bitmap);
    }
    if (s->hdc && s->oldBmp) {
        SelectObject(s->hdc, s->oldBmp);
    }
    if (s->hbmp) {
        DeleteObject(s->hbmp);
    }
    if (s->hdc) {
        DeleteDC(s->hdc);
    }
    memset(s, 0, sizeof(*s));
}

typedef struct NeoruGpProcessRuntime {
    volatile LONG lock;
    LONG refCount;
    HMODULE hGdiplus;
    HMODULE hShlwapi;
    ULONG_PTR token;
    NeoruGdiplusStartupFn Startup;
    NeoruGdiplusShutdownFn Shutdown;
} NeoruGpProcessRuntime;

static inline NeoruGpProcessRuntime *NeoruGpRuntimeState(void) {
    static NeoruGpProcessRuntime s_rt;
    return &s_rt;
}

static inline void NeoruGpLockRuntime(NeoruGpProcessRuntime *rt) {
    while (InterlockedCompareExchange(&rt->lock, 1, 0) != 0) {
        Sleep(0);
    }
}

static inline void NeoruGpUnlockRuntime(NeoruGpProcessRuntime *rt) {
    InterlockedExchange(&rt->lock, 0);
}

static inline int NeoruGpIsValidSteamIdValueW(const WCHAR *raw, DWORD len, DWORD cap) {
    DWORD start = 0;
    DWORD end;
    DWORD i;
    int hasNonZero = 0;
    if (!raw || len == 0 || len >= cap) return 0;
    end = len;
    while (start < end && (raw[start] == L' ' || raw[start] == L'\t' || raw[start] == L'\r' || raw[start] == L'\n')) {
        start++;
    }
    while (end > start && (raw[end - 1] == L' ' || raw[end - 1] == L'\t' || raw[end - 1] == L'\r' || raw[end - 1] == L'\n')) {
        end--;
    }
    if (start == end) return 0;
    for (i = start; i < end; ++i) {
        WCHAR c = raw[i];
        if (c < L'0' || c > L'9') return 0;
        if (c != L'0') hasNonZero = 1;
    }
    return hasNonZero;
}

static inline int NeoruGpIsSteamLaunchPresent(void) {
    WCHAR buf[32];
    DWORD n = GetEnvironmentVariableW(L"SteamAppId", buf, 32);
    if (NeoruGpIsValidSteamIdValueW(buf, n, 32)) return 1;
    n = GetEnvironmentVariableW(L"SteamGameId", buf, 32);
    if (NeoruGpIsValidSteamIdValueW(buf, n, 32)) return 1;
    return 0;
}

static inline int NeoruGpAcquireRuntime(NeoruGp *gp) {
    NeoruGpProcessRuntime *rt = NeoruGpRuntimeState();
    NeoruGpStartupInput si;
    HMODULE hGp = NULL;
    HMODULE hSh = NULL;
    NeoruGdiplusStartupFn startupFn = NULL;
    NeoruGdiplusShutdownFn shutdownFn = NULL;
    ULONG_PTR token = 0;

    NeoruGpLockRuntime(rt);
    if (rt->refCount == 0) {
        hGp = LoadLibraryW(L"gdiplus.dll");
        hSh = LoadLibraryW(L"shlwapi.dll");
        if (!hGp || !hSh ||
            !NeoruLoadProc(hGp, "GdiplusStartup", &startupFn) ||
            !NeoruLoadProc(hGp, "GdiplusShutdown", &shutdownFn)) {
            NeoruGpUnlockRuntime(rt);
            if (hSh) FreeLibrary(hSh);
            if (hGp) FreeLibrary(hGp);
            return 0;
        }
        memset(&si, 0, sizeof(si));
        si.GdiplusVersion = 1;
        if (startupFn(&token, &si, NULL) != 0) {
            NeoruGpUnlockRuntime(rt);
            FreeLibrary(hSh);
            FreeLibrary(hGp);
            return 0;
        }
        rt->hGdiplus = hGp;
        rt->hShlwapi = hSh;
        rt->token = token;
        rt->Startup = startupFn;
        rt->Shutdown = shutdownFn;
    }
    rt->refCount += 1;
    gp->hGdiplus = rt->hGdiplus;
    gp->hShlwapi = rt->hShlwapi;
    gp->token = rt->token;
    gp->Startup = rt->Startup;
    gp->Shutdown = rt->Shutdown;
    gp->ownsRuntimeRef = 1;
    NeoruGpUnlockRuntime(rt);
    return 1;
}

static inline void NeoruGpReleaseRuntime(NeoruGp *gp) {
    NeoruGpProcessRuntime *rt;
    NeoruGdiplusShutdownFn shutdownFn = NULL;
    ULONG_PTR token = 0;
    HMODULE hGp = NULL;
    HMODULE hSh = NULL;
    if (!gp || !gp->ownsRuntimeRef) return;
    gp->ownsRuntimeRef = 0;
    rt = NeoruGpRuntimeState();
    NeoruGpLockRuntime(rt);
    if (rt->refCount > 0) {
        rt->refCount -= 1;
        if (rt->refCount == 0) {
            shutdownFn = rt->Shutdown;
            token = rt->token;
            hGp = rt->hGdiplus;
            hSh = rt->hShlwapi;
            rt->Shutdown = NULL;
            rt->Startup = NULL;
            rt->token = 0;
            rt->hGdiplus = NULL;
            rt->hShlwapi = NULL;
        }
    }
    NeoruGpUnlockRuntime(rt);
    if (token && shutdownFn) shutdownFn(token);
    if (hSh) FreeLibrary(hSh);
    if (hGp) FreeLibrary(hGp);
}

static inline void NeoruGpResetRuntimeOnProcessExit(void) {
    NeoruGpProcessRuntime *rt = NeoruGpRuntimeState();
    rt->refCount = 0;
    rt->token = 0;
    rt->hGdiplus = NULL;
    rt->hShlwapi = NULL;
    rt->Startup = NULL;
    rt->Shutdown = NULL;
    rt->lock = 0;
}

static inline void NeoruGpDetachOnProcessExit(NeoruGp *gp) {
    NeoruGpProcessRuntime *rt = NeoruGpRuntimeState();
    if (!gp) return;
    if (gp->ownsRuntimeRef && rt->refCount > 0) {
        rt->refCount -= 1;
    }
    if (rt->refCount == 0) {
        NeoruGpResetRuntimeOnProcessExit();
    }
    gp->initialized = 0;
    gp->ownsRuntimeRef = 0;
    gp->token = 0;
    gp->hGdiplus = NULL;
    gp->hShlwapi = NULL;
    gp->Startup = NULL;
    gp->Shutdown = NULL;
    gp->pfc = NULL;
    gp->sfLeft = NULL;
    gp->sfCenter = NULL;
    gp->sfRight = NULL;
    gp->sfLeftWrap = NULL;
    gp->sfCenterWrap = NULL;
    gp->surface.hdc = NULL;
    gp->surface.hbmp = NULL;
    gp->surface.oldBmp = NULL;
    gp->surface.bits = NULL;
    gp->surface.bitmap = NULL;
    gp->surface.graphics = NULL;
    gp->surface.width = 0;
    gp->surface.height = 0;
    gp->surface.stride = 0;
}

static inline void NeoruGpShutdown(NeoruGp *gp) {
    if (!gp) return;
    NeoruGpDestroyPargbSurface(gp);
    if (gp->DeleteStringFormat) {
        if (gp->sfLeft) gp->DeleteStringFormat(gp->sfLeft);
        if (gp->sfCenter) gp->DeleteStringFormat(gp->sfCenter);
        if (gp->sfRight) gp->DeleteStringFormat(gp->sfRight);
        if (gp->sfLeftWrap) gp->DeleteStringFormat(gp->sfLeftWrap);
        if (gp->sfCenterWrap) gp->DeleteStringFormat(gp->sfCenterWrap);
    }
    if (gp->pfc && gp->DeletePrivateFontCollection) {
        gp->DeletePrivateFontCollection(&gp->pfc);
    }
    NeoruGpReleaseRuntime(gp);
    memset(gp, 0, sizeof(*gp));
}

static inline int NeoruGpLoadProcs(NeoruGp *gp) {
    HMODULE m = gp->hGdiplus;
    int ok = 1;
    ok &= NeoruLoadProc(m, "GdiplusStartup", &gp->Startup);
    ok &= NeoruLoadProc(m, "GdiplusShutdown", &gp->Shutdown);
    ok &= NeoruLoadProc(m, "GdipCreateFromHDC", &gp->CreateFromHDC);
    ok &= NeoruLoadProc(m, "GdipGetImageGraphicsContext", &gp->GetImageGraphicsContext);
    ok &= NeoruLoadProc(m, "GdipDeleteGraphics", &gp->DeleteGraphics);
    ok &= NeoruLoadProc(m, "GdipSetSmoothingMode", &gp->SetSmoothingMode);
    ok &= NeoruLoadProc(m, "GdipGetSmoothingMode", &gp->GetSmoothingMode);
    ok &= NeoruLoadProc(m, "GdipSetTextRenderingHint", &gp->SetTextRenderingHint);
    ok &= NeoruLoadProc(m, "GdipSetTextContrast", &gp->SetTextContrast);
    ok &= NeoruLoadProc(m, "GdipSetInterpolationMode", &gp->SetInterpolationMode);
    ok &= NeoruLoadProc(m, "GdipSetPixelOffsetMode", &gp->SetPixelOffsetMode);
    ok &= NeoruLoadProc(m, "GdipSetCompositingQuality", &gp->SetCompositingQuality);
    ok &= NeoruLoadProc(m, "GdipGraphicsClear", &gp->GraphicsClear);

    ok &= NeoruLoadProc(m, "GdipStringFormatGetGenericTypographic", &gp->StringFormatGetGenericTypographic);
    ok &= NeoruLoadProc(m, "GdipCloneStringFormat", &gp->CloneStringFormat);
    ok &= NeoruLoadProc(m, "GdipSetStringFormatAlign", &gp->SetStringFormatAlign);
    ok &= NeoruLoadProc(m, "GdipSetStringFormatLineAlign", &gp->SetStringFormatLineAlign);
    ok &= NeoruLoadProc(m, "GdipSetStringFormatFlags", &gp->SetStringFormatFlags);
    ok &= NeoruLoadProc(m, "GdipSetStringFormatTrimming", &gp->SetStringFormatTrimming);
    ok &= NeoruLoadProc(m, "GdipDeleteStringFormat", &gp->DeleteStringFormat);

    ok &= NeoruLoadProc(m, "GdipNewPrivateFontCollection", &gp->NewPrivateFontCollection);
    ok &= NeoruLoadProc(m, "GdipDeletePrivateFontCollection", &gp->DeletePrivateFontCollection);
    ok &= NeoruLoadProc(m, "GdipPrivateAddMemoryFont", &gp->PrivateAddMemoryFont);
    ok &= NeoruLoadProc(m, "GdipGetFontCollectionFamilyCount", &gp->GetFontCollectionFamilyCount);
    ok &= NeoruLoadProc(m, "GdipGetFontCollectionFamilyList", &gp->GetFontCollectionFamilyList);
    ok &= NeoruLoadProc(m, "GdipCreateFontFamilyFromName", &gp->CreateFontFamilyFromName);
    ok &= NeoruLoadProc(m, "GdipDeleteFontFamily", &gp->DeleteFontFamily);
    ok &= NeoruLoadProc(m, "GdipCreateFont", &gp->CreateFont);
    ok &= NeoruLoadProc(m, "GdipDeleteFont", &gp->DeleteFont);

    ok &= NeoruLoadProc(m, "GdipCreateSolidFill", &gp->CreateSolidFill);
    ok &= NeoruLoadProc(m, "GdipCreateLineBrushFromRect", &gp->CreateLineBrushFromRect);
    ok &= NeoruLoadProc(m, "GdipDeleteBrush", &gp->DeleteBrush);
    ok &= NeoruLoadProc(m, "GdipCreatePen1", &gp->CreatePen1);
    ok &= NeoruLoadProc(m, "GdipDeletePen", &gp->DeletePen);
    ok &= NeoruLoadProc(m, "GdipFillRectangle", &gp->FillRectangle);
    ok &= NeoruLoadProc(m, "GdipDrawRectangle", &gp->DrawRectangle);
    ok &= NeoruLoadProc(m, "GdipDrawLine", &gp->DrawLine);
    ok &= NeoruLoadProc(m, "GdipFillEllipse", &gp->FillEllipse);
    ok &= NeoruLoadProc(m, "GdipDrawEllipse", &gp->DrawEllipse);
    ok &= NeoruLoadProc(m, "GdipCreatePath", &gp->CreatePath);
    ok &= NeoruLoadProc(m, "GdipDeletePath", &gp->DeletePath);
    ok &= NeoruLoadProc(m, "GdipAddPathArc", &gp->AddPathArc);
    ok &= NeoruLoadProc(m, "GdipClosePathFigure", &gp->ClosePathFigure);
    ok &= NeoruLoadProc(m, "GdipFillPath", &gp->FillPath);
    ok &= NeoruLoadProc(m, "GdipDrawPath", &gp->DrawPath);
    ok &= NeoruLoadProc(m, "GdipDrawString", &gp->DrawString);
    ok &= NeoruLoadProc(m, "GdipMeasureString", &gp->MeasureString);

    ok &= NeoruLoadProc(m, "GdipCreateBitmapFromScan0", &gp->CreateBitmapFromScan0);
    ok &= NeoruLoadProc(m, "GdipLoadImageFromStream", &gp->LoadImageFromStream);
    ok &= NeoruLoadProc(m, "GdipDrawImageRect", &gp->DrawImageRect);
    ok &= NeoruLoadProc(m, "GdipDrawImageRectI", &gp->DrawImageRectI);
    ok &= NeoruLoadProc(m, "GdipGetImageWidth", &gp->GetImageWidth);
    ok &= NeoruLoadProc(m, "GdipGetImageHeight", &gp->GetImageHeight);
    ok &= NeoruLoadProc(m, "GdipDisposeImage", &gp->DisposeImage);

    ok &= NeoruLoadProc(gp->hShlwapi, "SHCreateMemStream", &gp->SHCreateMemStream);
    return ok;
}

static inline int NeoruGpInitStringFormats(NeoruGp *gp) {
    void *baseFmt = NULL;
    if (gp->StringFormatGetGenericTypographic(&baseFmt) != 0 || !baseFmt) {
        return 0;
    }
    gp->sfLeft = NeoruGpCloneTypographicFormat(
        gp, baseFmt, NEORU_ALIGN_NEAR, NEORU_ALIGN_CENTER,
        NEORU_SF_SINGLE_LINE, NEORU_TRIM_ELLIPSIS_CHAR
    );
    gp->sfCenter = NeoruGpCloneTypographicFormat(
        gp, baseFmt, NEORU_ALIGN_CENTER, NEORU_ALIGN_CENTER,
        NEORU_SF_SINGLE_LINE, NEORU_TRIM_ELLIPSIS_CHAR
    );
    gp->sfRight = NeoruGpCloneTypographicFormat(
        gp, baseFmt, NEORU_ALIGN_FAR, NEORU_ALIGN_CENTER,
        NEORU_SF_SINGLE_LINE, NEORU_TRIM_ELLIPSIS_CHAR
    );
    gp->sfLeftWrap = NeoruGpCloneTypographicFormat(
        gp, baseFmt, NEORU_ALIGN_NEAR, NEORU_ALIGN_NEAR,
        NEORU_SF_MEASURE_TRAILING, NEORU_TRIM_WORD
    );
    gp->sfCenterWrap = NeoruGpCloneTypographicFormat(
        gp, baseFmt, NEORU_ALIGN_CENTER, NEORU_ALIGN_CENTER,
        NEORU_SF_MEASURE_TRAILING, NEORU_TRIM_WORD
    );
    gp->DeleteStringFormat(baseFmt);
    return gp->sfLeft && gp->sfCenter && gp->sfRight && gp->sfLeftWrap && gp->sfCenterWrap;
}

static inline int NeoruGpInit(NeoruGp *gp) {
    if (!gp) return 0;
    memset(gp, 0, sizeof(*gp));

    if (!NeoruGpAcquireRuntime(gp)) {
        return 0;
    }

    if (!NeoruGpLoadProcs(gp)) {
        NeoruGpShutdown(gp);
        return 0;
    }

    if (gp->NewPrivateFontCollection(&gp->pfc) != 0 || !gp->pfc) {
        NeoruGpShutdown(gp);
        return 0;
    }

    if (!NeoruGpInitStringFormats(gp)) {
        NeoruGpShutdown(gp);
        return 0;
    }

    gp->initialized = 1;
    return 1;
}

static inline int NeoruGpAddMemoryFont(NeoruGp *gp, const void *ttfBytes, int ttfSize) {
    if (!gp || !gp->initialized || !gp->pfc || !ttfBytes || ttfSize <= 0) {
        return 0;
    }
    return gp->PrivateAddMemoryFont(gp->pfc, ttfBytes, ttfSize) == 0;
}

static inline void *NeoruGpCreateFont(
    const NeoruGp *gp,
    const WCHAR *familyName,
    float emSize,
    int style,
    int usePrivate
) {
    void *family = NULL;
    void *font = NULL;
    void *collection;
    if (!gp || !gp->initialized || !familyName || emSize <= 0.0f) {
        return NULL;
    }
    collection = usePrivate ? gp->pfc : NULL;
    if (gp->CreateFontFamilyFromName(familyName, collection, &family) != 0 || !family) {
        return NULL;
    }
    if (gp->CreateFont(family, emSize, style, NEORU_UNIT_PIXEL, &font) != 0) {
        font = NULL;
    }
    gp->DeleteFontFamily(family);
    return font;
}

static inline void NeoruGpDeleteFont(const NeoruGp *gp, void *font) {
    if (gp && gp->DeleteFont && font) {
        gp->DeleteFont(font);
    }
}

static inline void NeoruGpDisposeImage(const NeoruGp *gp, void *img) {
    if (gp && gp->DisposeImage && img) {
        gp->DisposeImage(img);
    }
}

static inline void *NeoruGpDecodePng(const NeoruGp *gp, const void *bytes, size_t len) {
    IStream *stream;
    void *img = NULL;
    int st;
    if (!gp || !gp->initialized || !bytes || len == 0 || len > 0xFFFFFFFFu) {
        return NULL;
    }
    stream = gp->SHCreateMemStream((const BYTE *)bytes, (UINT)len);
    if (!stream) {
        return NULL;
    }
    st = gp->LoadImageFromStream(stream, &img);
    NeoruReleaseStream(stream);
    if (st != 0) {
        if (img) gp->DisposeImage(img);
        return NULL;
    }
    return img;
}

static inline NeoruPargbSurface *NeoruGpEnsurePargbSurface(NeoruGp *gp, int w, int h) {
    BITMAPINFO bmi;
    NeoruPargbSurface *s;
    if (!gp || !gp->initialized || w <= 0 || h <= 0 ||
        w > NEORU_MAX_SURFACE_DIM || h > NEORU_MAX_SURFACE_DIM) {
        return NULL;
    }
    s = &gp->surface;
    if (s->width == w && s->height == h && s->graphics && s->hdc && s->bits) {
        return s;
    }

    NeoruGpDestroyPargbSurface(gp);

    s->hdc = CreateCompatibleDC(NULL);
    if (!s->hdc) {
        return NULL;
    }

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = (DWORD)sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    s->hbmp = CreateDIBSection(s->hdc, &bmi, DIB_RGB_COLORS, &s->bits, NULL, 0);
    if (!s->hbmp || !s->bits) {
        NeoruGpDestroyPargbSurface(gp);
        return NULL;
    }

    s->oldBmp = SelectObject(s->hdc, s->hbmp);
    s->width = w;
    s->height = h;
    s->stride = w * 4;
    memset(s->bits, 0, (size_t)s->stride * (size_t)h);

    if (gp->CreateBitmapFromScan0(
            w, h, s->stride, GP_PIXEL_FORMAT_32BPP_PARGB, (BYTE *)s->bits, &s->bitmap
        ) != 0 || !s->bitmap) {
        NeoruGpDestroyPargbSurface(gp);
        return NULL;
    }

    if (gp->GetImageGraphicsContext(s->bitmap, &s->graphics) != 0 || !s->graphics) {
        NeoruGpDestroyPargbSurface(gp);
        return NULL;
    }

    NeoruGpConfigureGraphics(gp, s->graphics);
    return s;
}

static inline void NeoruGpClearSurface(const NeoruGp *gp, uint32_t argb) {
    if (gp && gp->initialized && gp->surface.graphics) {
        gp->GraphicsClear(gp->surface.graphics, argb);
    }
}

static inline void NeoruDrawRectBtn(
    const NeoruGp *gp,
    void *g,
    float x,
    float y,
    float w,
    float h,
    uint32_t topCol,
    uint32_t botCol,
    uint32_t borderCol,
    float borderW
) {
    NeoruRectF fillRect;
    void *brush = NULL;
    void *hiPen = NULL;
    void *shPen = NULL;
    void *bdPen = NULL;

    if (!gp || !gp->initialized || !g || w <= 2.0f || h <= 2.0f) {
        return;
    }

    gp->SetSmoothingMode(g, NEORU_SMOOTHING_NONE);

    fillRect.X = x + 1.0f;
    fillRect.Y = y + 1.0f;
    fillRect.Width = w - 2.0f;
    fillRect.Height = h - 2.0f;

    if (gp->CreateLineBrushFromRect(
            &fillRect, topCol, botCol, NEORU_GRADIENT_VERTICAL,
            NEORU_WRAP_TILE_FLIP_XY, &brush
        ) == 0 && brush) {
        gp->FillRectangle(g, brush, fillRect.X, fillRect.Y, fillRect.Width, fillRect.Height);
        gp->DeleteBrush(brush);
    }

    if (gp->CreatePen1(NEORU_ARGB(40, 255, 255, 255), 1.0f, NEORU_UNIT_PIXEL, &hiPen) == 0 && hiPen) {
        gp->DrawLine(g, hiPen, x + 1.0f, y + 1.0f, x + w - 2.0f, y + 1.0f);
        gp->DeletePen(hiPen);
    }

    if (gp->CreatePen1(NEORU_ARGB(64, 0, 0, 0), 1.0f, NEORU_UNIT_PIXEL, &shPen) == 0 && shPen) {
        gp->DrawLine(g, shPen, x + 1.0f, y + h - 2.0f, x + w - 2.0f, y + h - 2.0f);
        gp->DeletePen(shPen);
    }

    if (borderW > 0.0f && (borderCol >> 24) != 0u) {
        if (gp->CreatePen1(borderCol, borderW, NEORU_UNIT_PIXEL, &bdPen) == 0 && bdPen) {
            gp->DrawRectangle(g, bdPen, x, y, w - 1.0f, h - 1.0f);
            gp->DeletePen(bdPen);
        }
    }

    gp->SetSmoothingMode(g, NEORU_SMOOTHING_ANTIALIAS);
}

static inline void NeoruDrawTextShadow(
    const NeoruGp *gp,
    void *g,
    float x,
    float y,
    float w,
    float h,
    const WCHAR *txt,
    uint32_t fgCol,
    uint32_t shadowCol,
    void *font,
    void *sf
) {
    NeoruRectF rc;
    void *fmt;
    void *brush = NULL;

    if (!gp || !gp->initialized || !g || !txt || !txt[0] || !font) {
        return;
    }

    fmt = sf ? sf : gp->sfLeft;

    if ((shadowCol >> 24) != 0u) {
        rc.X = x + 1.0f;
        rc.Y = y + 1.0f;
        rc.Width = w;
        rc.Height = h;
        if (gp->CreateSolidFill(shadowCol, &brush) == 0 && brush) {
            gp->DrawString(g, txt, -1, font, &rc, fmt, brush);
            gp->DeleteBrush(brush);
            brush = NULL;
        }
    }

    rc.X = x;
    rc.Y = y;
    rc.Width = w;
    rc.Height = h;
    if (gp->CreateSolidFill(fgCol, &brush) == 0 && brush) {
        gp->DrawString(g, txt, -1, font, &rc, fmt, brush);
        gp->DeleteBrush(brush);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* NEORU_GDIPLUS_UI_H */
