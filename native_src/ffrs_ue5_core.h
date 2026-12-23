#ifndef FFRS_UE5_CORE_H
#define FFRS_UE5_CORE_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "ffrs_runtime_guards.h"

/* =========================================================================
 * 1. System32\winhttp.dll 92-export transparent proxy
 * ========================================================================= */
#define NUM_WH_EXPORTS 92
FARPROC g_whProcs[NUM_WH_EXPORTS] = {0};
static HMODULE g_realWinHttp = NULL;
static INIT_ONCE g_whInitOnce = INIT_ONCE_STATIC_INIT;

static const char* const kWhExportNames[NUM_WH_EXPORTS] = {
    "DllCanUnloadNow","DllGetClassObject","Private1","SvchostPushServiceGlobals",
    "WinHttpAddRequestHeaders","WinHttpAddRequestHeadersEx","WinHttpAutoProxySvcMain",
    "WinHttpCheckPlatform","WinHttpCloseHandle","WinHttpConnect",
    "WinHttpConnectionDeletePolicyEntries","WinHttpConnectionDeletePolicyEntriesByAppSid",
    "WinHttpConnectionDeleteProxyInfo","WinHttpConnectionFreeNameList",
    "WinHttpConnectionFreeProxyInfo","WinHttpConnectionFreeProxyList",
    "WinHttpConnectionGetNameList","WinHttpConnectionGetProxyInfo",
    "WinHttpConnectionGetProxyList","WinHttpConnectionOnlyConvert",
    "WinHttpConnectionOnlyReceive","WinHttpConnectionOnlySend",
    "WinHttpConnectionSetPolicyEntries","WinHttpConnectionSetProxyInfo",
    "WinHttpConnectionUpdateIfIndexTable","WinHttpCrackUrl",
    "WinHttpCreateProxyList","WinHttpCreateProxyManager",
    "WinHttpCreateProxyResolver","WinHttpCreateProxyResult",
    "WinHttpCreateUiCompatibleProxyString","WinHttpCreateUrl",
    "WinHttpDetectAutoProxyConfigUrl","WinHttpFreeProxyResult",
    "WinHttpFreeProxyResultEx","WinHttpFreeProxySettings",
    "WinHttpFreeProxySettingsEx","WinHttpFreeQueryConnectionGroupResult",
    "WinHttpGetDefaultProxyConfiguration","WinHttpGetIEProxyConfigForCurrentUser",
    "WinHttpGetProxyForUrl","WinHttpGetProxyForUrlEx","WinHttpGetProxyForUrlEx2",
    "WinHttpGetProxyForUrlHvsi","WinHttpGetProxyResult","WinHttpGetProxyResultEx",
    "WinHttpGetProxySettingsEx","WinHttpGetProxySettingsResultEx",
    "WinHttpGetProxySettingsVersion","WinHttpGetTunnelSocket","WinHttpOpen",
    "WinHttpOpenRequest","WinHttpPacJsWorkerMain","WinHttpProbeConnectivity",
    "WinHttpProtocolCompleteUpgrade","WinHttpProtocolReceive","WinHttpProtocolSend",
    "WinHttpQueryAuthSchemes","WinHttpQueryConnectionGroup","WinHttpQueryDataAvailable",
    "WinHttpQueryHeaders","WinHttpQueryHeadersEx","WinHttpQueryOption",
    "WinHttpReadData","WinHttpReadDataEx","WinHttpReadProxySettings",
    "WinHttpReadProxySettingsHvsi","WinHttpReceiveResponse","WinHttpRefreshProxySettings",
    "WinHttpRegisterProxyChangeNotification","WinHttpResetAutoProxy",
    "WinHttpResolverGetProxyForUrl","WinHttpSaveProxyCredentials",
    "WinHttpSendRequest","WinHttpSetCredentials","WinHttpSetDefaultProxyConfiguration",
    "WinHttpSetOption","WinHttpSetProxySettingsPerUser","WinHttpSetSecureLegacyServersAppCompat",
    "WinHttpSetStatusCallback","WinHttpSetTimeouts","WinHttpTimeFromSystemTime",
    "WinHttpTimeToSystemTime","WinHttpUnregisterProxyChangeNotification",
    "WinHttpWebSocketClose","WinHttpWebSocketCompleteUpgrade",
    "WinHttpWebSocketQueryCloseStatus","WinHttpWebSocketReceive","WinHttpWebSocketSend",
    "WinHttpWebSocketShutdown","WinHttpWriteData","WinHttpWriteProxySettings"
};

static BOOL CALLBACK InitRealWinHttpOnce(PINIT_ONCE o, PVOID p, PVOID* c) {
    (void)o; (void)p; (void)c;
    wchar_t sysDir[MAX_PATH];
    UINT n = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 16) return FALSE;
    wcscat(sysDir, L"\\winhttp.dll");
    g_realWinHttp = LoadLibraryW(sysDir);
    if (g_realWinHttp) {
        for (int i = 0; i < NUM_WH_EXPORTS; i++) {
            g_whProcs[i] = GetProcAddress(g_realWinHttp, kWhExportNames[i]);
        }
    }
    return g_realWinHttp != NULL;
}

#ifdef __cplusplus
extern "C"
#endif
FARPROC ResolveWinHttpProc(int idx) {
    if (idx < 0 || idx >= NUM_WH_EXPORTS) return NULL;
    InitOnceExecuteOnce(&g_whInitOnce, InitRealWinHttpOnce, NULL, NULL);
    return g_whProcs[idx];
}

/* =========================================================================
 * 2. Dynamic XInput loader (L3+R3 / D-pad / LB-RB / A-B)
 * ========================================================================= */
typedef struct UeXInputGamepad {
    uint16_t wButtons;
    uint8_t bLeftTrigger;
    uint8_t bRightTrigger;
    int16_t sThumbLX, sThumbLY, sThumbRX, sThumbRY;
} UeXInputGamepad;

typedef struct UeXInputState {
    uint32_t dwPacketNumber;
    UeXInputGamepad Gamepad;
} UeXInputState;

typedef DWORD (WINAPI *PFN_XInputGetState)(DWORD, UeXInputState*);
static PFN_XInputGetState g_xinputGetState = NULL;
static bool g_xinputTried = false;

static void EnsureXInput(void) {
    if (g_xinputTried) return;
    g_xinputTried = true;
    const wchar_t* dlls[3] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    for (int i = 0; i < 3; i++) {
        HMODULE h = LoadLibraryW(dlls[i]);
        if (h) {
            g_xinputGetState = (PFN_XInputGetState)(void*)GetProcAddress(h, "XInputGetState");
            if (g_xinputGetState) return;
        }
    }
}

/* =========================================================================
 * 3. Safe memory helpers & UE 5.6 Live Reflection (Denuvo-safe, 0 .text patch)
 * ========================================================================= */
static bool IsReadablePtr(const void* p, size_t sz) {
    if (!p || (uintptr_t)p < 0x10000ULL || (uintptr_t)p > 0x00007FFFFFFFFFFFULL) return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT) return false;
    DWORD prot = mbi.Protect & 0xFF;
    if (prot == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD)) return false;
    uintptr_t rBase = (uintptr_t)mbi.BaseAddress;
    return FfrsUeRegionCovers(rBase, rBase + mbi.RegionSize, p, sz);
}

static bool IsWritablePtr(const void* p, size_t sz) {
    if (!p || (uintptr_t)p < 0x10000ULL || (uintptr_t)p > 0x00007FFFFFFFFFFFULL) return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT) return false;
    DWORD prot = mbi.Protect & 0xFF;
    bool wr = (prot == PAGE_READWRITE || prot == PAGE_EXECUTE_READWRITE ||
               prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_WRITECOPY);
    if (!wr || (mbi.Protect & PAGE_GUARD)) return false;
    uintptr_t rBase = (uintptr_t)mbi.BaseAddress;
    return FfrsUeRegionCovers(rBase, rBase + mbi.RegionSize, p, sz);
}

static inline bool FastPtrOk(const void* p) {
    uintptr_t a = (uintptr_t)p;
    return a >= 0x10000ULL && a <= 0x00007FFFFFFFFFFFULL && (a & 3ULL) == 0;
}

static uint8_t* ScanPattern(uint8_t* base, size_t size, const uint8_t* pat, const char* mask, size_t len) {
    if (!base || size < len) return NULL;
    size_t limit = size - len;
    uint8_t first = pat[0];
    for (size_t i = 0; i <= limit; i++) {
        if (mask[0] == 'x' && base[i] != first) continue;
        bool ok = true;
        for (size_t j = 1; j < len; j++) {
            if (mask[j] == 'x' && base[i + j] != pat[j]) { ok = false; break; }
        }
        if (ok) return base + i;
    }
    return NULL;
}

typedef void (*PFN_ProcessEvent)(void* obj, void* fn, void* params);

typedef struct Ue5Runtime {
    bool ready;
    uint8_t* exeBase;
    size_t exeSize;
    uint8_t* codeBase;
    size_t codeSize;
    uint8_t* namePoolBlocks;
    void** gWorldPtr;
    uint8_t* objArrBase;
    int numElOff;
    int itemStride;
    int itemObjOff;
    int childPropOff;
    int ffieldNextOff;
    int ffieldNameOff;
    int fpropOffsetOff;
    int processEventIdx;
    uint8_t** diffRowSlotPtr;
} Ue5Runtime;

static Ue5Runtime g_ue = {};
static int g_peRetryCooldown = 0;

typedef struct UeMemCache {
    uintptr_t base;
    uintptr_t end;
} UeMemCache;

typedef struct UeNameBlkCache {
    uint32_t block;
    uint8_t* blkPtr;
    UeMemCache ptrRegion;
    UeMemCache blkRegion;
} UeNameBlkCache;

static inline bool UeCachedReadable(UeMemCache* c, const void* p, size_t sz) {
    if (!p || (uintptr_t)p < 0x10000ULL || (uintptr_t)p > 0x00007FFFFFFFFFFFULL) return false;
    if (c && FfrsUeRegionCovers(c->base, c->end, p, sz)) return true;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT) return false;
    DWORD prot = mbi.Protect & 0xFF;
    if (prot == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD)) return false;
    uintptr_t rBase = (uintptr_t)mbi.BaseAddress;
    uintptr_t rEnd = rBase + mbi.RegionSize;
    if (c) { c->base = rBase; c->end = rEnd; }
    return FfrsUeRegionCovers(rBase, rEnd, p, sz);
}

static bool UeReadFNameCached(uint32_t compIdx, char* out, size_t outCap, UeNameBlkCache* nc) {
    if (!out || outCap < 2) return false;
    out[0] = 0;
    if (!g_ue.namePoolBlocks) return false;
    uint32_t block = compIdx >> 16;
    uint32_t offset = (compIdx & 0xFFFF) * 2u;
    if (block >= 8192u || offset > FFRS_UE_NAMEPOOL_BLOCK_BYTES - 4u) return false;
    uint8_t* blk = NULL;
    if (nc && nc->blkPtr && nc->block == block) {
        blk = nc->blkPtr;
    } else {
        uint8_t** blocks = (uint8_t**)g_ue.namePoolBlocks;
        if (!UeCachedReadable(nc ? &nc->ptrRegion : NULL, &blocks[block], 8)) return false;
        blk = blocks[block];
        if (!FastPtrOk(blk)) return false;
        if (nc) {
            nc->block = block;
            nc->blkPtr = blk;
            nc->blkRegion.base = 0;
            nc->blkRegion.end = 0;
        }
    }
    UeMemCache* br = nc ? &nc->blkRegion : NULL;
    if (!UeCachedReadable(br, blk + offset, 4)) return false;
    uint16_t hdr = *(const uint16_t*)(blk + offset);
    bool isWide = (hdr & 1) != 0;
    uint32_t len = (hdr >> 6);
    uint32_t byteLen = isWide ? (len * 2u) : len;
    if (!FfrsUeNamePoolBoundsOk(block, offset, byteLen)) return false;
    if (!UeCachedReadable(br, blk + offset + 2, byteLen)) return false;
    size_t n = len < outCap - 1 ? len : outCap - 1;
    if (isWide) {
        const uint16_t* w = (const uint16_t*)(blk + offset + 2);
        for (size_t i = 0; i < n; i++) out[i] = (w[i] < 128) ? (char)w[i] : '?';
    } else {
        memcpy(out, blk + offset + 2, n);
    }
    out[n] = 0;
    return true;
}

static bool UeReadFName(uint32_t compIdx, char* out, size_t outCap) {
    return UeReadFNameCached(compIdx, out, outCap, NULL);
}

static bool UeReadFNameFast(uint32_t compIdx, char* out, size_t outCap) {
    return UeReadFNameCached(compIdx, out, outCap, NULL);
}

static bool UeIsObjLiveOfClass(const void* obj, const char* expectedClassName) {
    if (!g_ue.ready || !obj || !expectedClassName || !expectedClassName[0]) return false;
    if (!FastPtrOk(obj) || !IsReadablePtr(obj, 0x20)) return false;
    if (!FfrsUeObjectFlagsLive(*(const uint32_t*)((const uint8_t*)obj + 0x08))) return false;
    const uint8_t* cls = *(const uint8_t* const*)((const uint8_t*)obj + 0x10);
    if (!FastPtrOk(cls) || !IsReadablePtr(cls, 0x20)) return false;
    char cnm[128];
    if (!UeReadFName(*(const uint32_t*)(cls + 0x18), cnm, sizeof(cnm))) return false;
    return strcmp(cnm, expectedClassName) == 0;
}

static bool UeIsFunctionLiveOfOuter(const void* fnObj, const char* outerClassName, const char* funcName) {
    if (!UeIsObjLiveOfClass(fnObj, "Function")) return false;
    if (!IsReadablePtr(fnObj, 0x28)) return false;
    char fnm[128];
    if (!UeReadFName(*(const uint32_t*)((const uint8_t*)fnObj + 0x18), fnm, sizeof(fnm))) return false;
    if (strcmp(fnm, funcName) != 0) return false;
    const uint8_t* outer = *(const uint8_t* const*)((const uint8_t*)fnObj + 0x20);
    if (!FastPtrOk(outer) || !IsReadablePtr(outer, 0x20)) return false;
    char onm[128];
    if (!UeReadFName(*(const uint32_t*)(outer + 0x18), onm, sizeof(onm))) return false;
    return strcmp(onm, outerClassName) == 0;
}

static bool UeGetObjName(const void* obj, char* out, size_t cap) {
    out[0] = 0;
    if (!IsReadablePtr(obj, 0x20)) return false;
    return UeReadFName(*(const uint32_t*)((const uint8_t*)obj + 0x18), out, cap);
}

static bool UeGetClassName(const void* obj, char* out, size_t cap) {
    out[0] = 0;
    if (!IsReadablePtr(obj, 0x20)) return false;
    const void* cls = *(const void* const*)((const uint8_t*)obj + 0x10);
    return UeGetObjName(cls, out, cap);
}

static void UeFindPrimaryCodeSection(uint8_t* base, IMAGE_NT_HEADERS* nt, uint8_t** outBase, size_t* outSize) {
    *outBase = base;
    *outSize = nt->OptionalHeader.SizeOfImage;
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    WORD nsec = nt->FileHeader.NumberOfSections;
    /* Prefer .debug$P (Denuvo-packed UE5 main .text) or largest non-.rodata executable section */
    for (WORD i = 0; i < nsec; i++) {
        if (memcmp(sec[i].Name, ".debug$P", 8) == 0 && sec[i].Misc.VirtualSize > 0x100000) {
            *outBase = base + sec[i].VirtualAddress;
            *outSize = sec[i].Misc.VirtualSize;
            return;
        }
    }
    for (WORD i = 0; i < nsec; i++) {
        if (memcmp(sec[i].Name, ".text", 5) == 0 && sec[i].Misc.VirtualSize > 0x100000) {
            *outBase = base + sec[i].VirtualAddress;
            *outSize = sec[i].Misc.VirtualSize;
            return;
        }
    }
}

static bool UeProbeObjectVtableForProcessEvent(const void* probeObj) {
    if (!probeObj || !IsReadablePtr(probeObj, 0x20)) return false;
    if (!FfrsUeObjectFlagsLive(*(const uint32_t*)((const uint8_t*)probeObj + 0x08))) return false;
    void** vtbl = *(void***)probeObj;
    if (!IsReadablePtr(vtbl, 92 * 8)) return false;
    for (int idx = 64; idx < 90; idx++) {
        uint8_t* fn = (uint8_t*)vtbl[idx];
        if (!FfrsUePtrInCodeSection(fn, g_ue.codeBase, g_ue.codeSize)) continue;
        if (!IsReadablePtr(fn, 240)) continue;
        if (FfrsUeBodyMatchesProcessEvent(fn, 240)) {
            g_ue.processEventIdx = idx;
            return true;
        }
    }
    return false;
}

static bool UeEnsureProcessEventIdx(void) {
    if (g_ue.processEventIdx >= 0) return true;
    if (g_peRetryCooldown > 0) { g_peRetryCooldown--; return false; }
    void* worldObj = (g_ue.gWorldPtr && IsReadablePtr(g_ue.gWorldPtr, 8)) ? *g_ue.gWorldPtr : NULL;
    if (worldObj && UeProbeObjectVtableForProcessEvent(worldObj)) return true;
    if (!g_ue.objArrBase || g_ue.itemStride <= 0) { g_peRetryCooldown = 12; return false; }
    uint8_t** chunks = *(uint8_t***)(g_ue.objArrBase + 0x00);
    if (IsReadablePtr(chunks, 8) && IsReadablePtr(chunks[0], 24 * (size_t)g_ue.itemStride)) {
        for (int k = 0; k < 24; k++) {
            uint8_t* cand = *(uint8_t**)(chunks[0] + (size_t)k * (size_t)g_ue.itemStride + (size_t)g_ue.itemObjOff);
            if (UeProbeObjectVtableForProcessEvent(cand)) return true;
        }
    }
    g_peRetryCooldown = 12;
    return false;
}

static bool UeInit(void) {
    if (g_ue.ready) return true;
    HMODULE hExe = GetModuleHandleA(NULL);
    if (!hExe) return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)hExe;
    if (!IsReadablePtr(dos, sizeof(*dos)) || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((uint8_t*)hExe + dos->e_lfanew);
    if (!IsReadablePtr(nt, sizeof(*nt)) || nt->Signature != IMAGE_NT_SIGNATURE) return false;
    g_ue.exeBase = (uint8_t*)hExe;
    g_ue.exeSize = nt->OptionalHeader.SizeOfImage;
    g_peRetryCooldown = 0;
    UeFindPrimaryCodeSection(g_ue.exeBase, nt, &g_ue.codeBase, &g_ue.codeSize);

    /* 1. FNamePool (scan fast inside primary code section only) */
    const uint8_t pNameA[] = {0x74,0x09,0x48,0x8D,0x15,0,0,0,0,0xEB,0x16};
    const char* mNameA = "xxxxx????xx";
    uint8_t* cur = g_ue.codeBase;
    uint8_t* end = g_ue.codeBase + g_ue.codeSize;
    while (cur + 32 < end && !g_ue.namePoolBlocks) {
        uint8_t* hit = ScanPattern(cur, (size_t)(end - cur), pNameA, mNameA, sizeof(pNameA));
        if (!hit) break;
        int32_t disp = *(int32_t*)(hit + 5);
        uint8_t* cand = hit + 9 + disp;
        g_ue.namePoolBlocks = cand + 0x10;
        char t0[32];
        if (UeReadFName(0, t0, sizeof(t0)) && strcmp(t0, "None") == 0) break;
        g_ue.namePoolBlocks = NULL;
        cur = hit + 1;
    }
    if (!g_ue.namePoolBlocks) {
        const uint8_t pNameB[] = {0x48,0x8D,0x0D,0,0,0,0,0xE8,0,0,0,0,0xC6,0x05,0,0,0,0,0x01};
        const char* mNameB = "xxx????x????xx????x";
        cur = g_ue.codeBase;
        while (cur + 32 < end && !g_ue.namePoolBlocks) {
            uint8_t* hit = ScanPattern(cur, (size_t)(end - cur), pNameB, mNameB, sizeof(pNameB));
            if (!hit) break;
            int32_t disp = *(int32_t*)(hit + 3);
            uint8_t* cand = hit + 7 + disp;
            g_ue.namePoolBlocks = cand + 0x10;
            char t0[32];
            if (UeReadFName(0, t0, sizeof(t0)) && strcmp(t0, "None") == 0) break;
            g_ue.namePoolBlocks = NULL;
            cur = hit + 1;
        }
    }
    if (!g_ue.namePoolBlocks) return false;

    /* 2. GWorld (scan pattern & verify class == "World" if already loaded) */
    const uint8_t pWorld2[] = {0x48,0x8B,0x05,0,0,0,0,0x48,0x85,0xC0,0x74,0,0x48,0x8B,0x80};
    const char* mWorld2 = "xxx????xxxx?xxx";
    cur = g_ue.codeBase;
    while (cur + 32 < end && !g_ue.gWorldPtr) {
        uint8_t* hit = ScanPattern(cur, (size_t)(end - cur), pWorld2, mWorld2, sizeof(pWorld2));
        if (!hit) break;
        int32_t disp = *(int32_t*)(hit + 3);
        void** cand = (void**)(hit + 7 + disp);
        if (IsReadablePtr(cand, 8) && *cand) {
            char cn[32];
            if (UeGetClassName(*cand, cn, sizeof(cn)) && strcmp(cn, "World") == 0) {
                g_ue.gWorldPtr = cand;
                break;
            }
        }
        cur = hit + 1;
    }

    /* 3. GUObjectArray.ObjObjects.Objects */
    const uint8_t pObj[] = {0x48,0x8B,0x05,0,0,0,0,0x48,0x8B,0x0C,0xC8};
    const char* mObj = "xxx????xxxx";
    cur = g_ue.codeBase;
    uint8_t* seen[16] = {0};
    int nSeen = 0;
    while (cur + 32 < end && !g_ue.objArrBase) {
        uint8_t* hit = ScanPattern(cur, (size_t)(end - cur), pObj, mObj, sizeof(pObj));
        if (!hit) break;
        int32_t disp = *(int32_t*)(hit + 3);
        uint8_t* cand = hit + 7 + disp;
        bool dup = false;
        for (int s = 0; s < nSeen; s++) if (seen[s] == cand) { dup = true; break; }
        if (!dup && nSeen < 16 && IsReadablePtr(cand, 0x30)) {
            seen[nSeen++] = cand;
            uint8_t** chunks = *(uint8_t***)(cand + 0x00);
            if (IsReadablePtr(chunks, 8) && IsReadablePtr(chunks[0], 600)) {
                int numOff = -1;
                int offs[4] = {0x14, 0x08, 0x0C, 0x18};
                for (int k = 0; k < 4; k++) {
                    int32_t v = *(int32_t*)(cand + offs[k]);
                    if (v >= 2000 && v <= 4000000 && (v % 65536) != 0) { numOff = offs[k]; break; }
                }
                if (numOff >= 0) {
                    const int st[4] = {24, 24, 16, 16};
                    const int oo[4] = {0, 8, 0, 8};
                    int bestV = 0, bestI = -1;
                    for (int c = 0; c < 4; c++) {
                        int vld = 0;
                        for (int k = 0; k < 24; k++) {
                            uint8_t* o = *(uint8_t**)(chunks[0] + (size_t)k * (size_t)st[c] + (size_t)oo[c]);
                            char nm[64];
                            if (UeGetObjName(o, nm, sizeof(nm)) && nm[0]) vld++;
                        }
                        if (vld > bestV) { bestV = vld; bestI = c; }
                    }
                    if (bestI >= 0 && bestV >= 12) {
                        g_ue.objArrBase = cand;
                        g_ue.numElOff = numOff;
                        g_ue.itemStride = st[bestI];
                        g_ue.itemObjOff = oo[bestI];
                        break;
                    }
                }
            }
        }
        cur = hit + 1;
    }
    if (!g_ue.objArrBase) return false;

    /* 4. ProcessEvent vtable index (strict dynamic verification, fail-closed if unresolved) */
    g_ue.processEventIdx = -1;
    UeEnsureProcessEventIdx();

    /* 5. FField layout defaults (UE 5.6) + auto-verify on WorldSettings::TimeDilation */
    g_ue.childPropOff = 0x50;
    g_ue.ffieldNextOff = 0x18;
    g_ue.ffieldNameOff = 0x20;
    g_ue.fpropOffsetOff = 0x44;

    uint8_t** chunks = *(uint8_t***)(g_ue.objArrBase + 0x00);
    int32_t numEl = *(int32_t*)(g_ue.objArrBase + g_ue.numElOff);
    if (IsReadablePtr(chunks, 8) && numEl > 0 && numEl <= 4000000) {
        int32_t lastChunk = (numEl - 1) >> 16;
        bool foundWs = false;
        for (int32_t ci = 0; ci <= lastChunk && !foundWs; ci++) {
            if (!IsReadablePtr(&chunks[ci], 8)) continue;
            uint8_t* ch = chunks[ci];
            int32_t hi = (ci == lastChunk) ? ((numEl - 1) & 0xFFFF) : 65535;
            if (!IsReadablePtr(ch, (size_t)(hi + 1) * (size_t)g_ue.itemStride)) continue;
            for (int32_t j = 0; j <= hi; j++) {
                uint8_t* obj = *(uint8_t**)(ch + (size_t)j * (size_t)g_ue.itemStride + (size_t)g_ue.itemObjOff);
                if (!FastPtrOk(obj)) continue;
                char nm[64], cnm[64];
                if (UeGetObjName(obj, nm, sizeof(nm)) && strcmp(nm, "WorldSettings") == 0 &&
                    UeGetClassName(obj, cnm, sizeof(cnm)) && strcmp(cnm, "Class") == 0) {
                    bool found = false;
                    for (int co = 0x48; co <= 0x60 && !found; co += 8) {
                        if (!IsReadablePtr(obj + co, 8)) continue;
                        uint8_t* fp = *(uint8_t**)(obj + co);
                        int nC[3] = {0x18, 0x20, 0x10}, nmC[3] = {0x20, 0x28, 0x18};
                        for (int c = 0; c < 3 && !found; c++) {
                            uint8_t* p = fp;
                            for (int s = 0; s < 160 && IsReadablePtr(p, 0x60); s++) {
                                char pn[64];
                                if (UeReadFName(*(uint32_t*)(p + nmC[c]), pn, sizeof(pn)) && strcmp(pn, "TimeDilation") == 0) {
                                    g_ue.childPropOff = co; g_ue.ffieldNextOff = nC[c]; g_ue.ffieldNameOff = nmC[c];
                                    for (int oo = 0x3C; oo <= 0x58; oo += 4) {
                                        uint32_t v = *(uint32_t*)(p + oo);
                                        if (v >= 0x250 && v <= 0x650 && (v & 3) == 0) {
                                            g_ue.fpropOffsetOff = oo; found = true; break;
                                        }
                                    }
                                    break;
                                }
                                p = *(uint8_t**)(p + nC[c]);
                            }
                        }
                    }
                    foundWs = true;
                    break;
                }
            }
        }
    }

    /* 6. g_CurDifficultyRow slot via unique GetCurDifficultyMRPointRate AOB (+0x28 = MRPointRate) */
    {
        const uint8_t pMrp[] = {
            0x48,0x83,0xEC,0x28, 0x48,0x8B,0x05,0,0,0,0,
            0x48,0x85,0xC0, 0x75,0x17, 0xE8,0,0,0,0,
            0x48,0x85,0xC0, 0x75,0x0D, 0xF3,0x0F,0x10,0x05,0,0,0,0,
            0x48,0x83,0xC4,0x28, 0xC3, 0xF3,0x0F,0x10,0x40,0x28
        };
        const char* mMrp = "xxxxxxx????xxxxxx????xxxxxxxxx????xxxxxxxxxx";
        uint8_t* hit = ScanPattern(g_ue.codeBase, g_ue.codeSize, pMrp, mMrp, sizeof(pMrp));
        if (hit) {
            int32_t disp = *(int32_t*)(hit + 7);
            uint8_t** cand = (uint8_t**)(hit + 11 + disp);
            if (IsReadablePtr(cand, 8)) {
                g_ue.diffRowSlotPtr = cand;
            }
        }
    }

    g_ue.ready = true;
    return true;
}

static int32_t UeGetNumObjects(void) {
    if (!g_ue.ready || !IsReadablePtr(g_ue.objArrBase, 0x20)) return 0;
    int32_t n = *(int32_t*)(g_ue.objArrBase + g_ue.numElOff);
    return (n > 0 && n <= 4000000) ? n : 0;
}

static uint8_t* UeFindObjectByClassAndPrefix(const char* className, bool wantCdo) {
    if (!g_ue.ready) return NULL;
    int32_t n = UeGetNumObjects();
    if (n <= 0) return NULL;
    uint8_t** chunks = *(uint8_t***)(g_ue.objArrBase + 0x00);
    if (!IsReadablePtr(chunks, 8)) return NULL;

    int32_t lastChunk = (n - 1) >> 16;
    UeNameBlkCache nc = { 0xFFFFFFFFu, NULL, {0, 0}, {0, 0} };
    UeMemCache objMem = {0, 0}, clsMem = {0, 0};
    for (int32_t ci = lastChunk; ci >= 0; ci--) {
        if (!IsReadablePtr(&chunks[ci], 8)) continue;
        uint8_t* ch = chunks[ci];
        int32_t hi = (ci == lastChunk) ? ((n - 1) & 0xFFFF) : 65535;
        if (!IsReadablePtr(ch, (size_t)(hi + 1) * (size_t)g_ue.itemStride)) continue;
        for (int32_t j = hi; j >= 0; j--) {
            uint8_t* obj = *(uint8_t**)(ch + (size_t)j * (size_t)g_ue.itemStride + (size_t)g_ue.itemObjOff);
            if (!FastPtrOk(obj) || !UeCachedReadable(&objMem, obj, 0x28)) continue;
            if (!FfrsUeObjectFlagsLive(*(const uint32_t*)(obj + 0x08))) continue;
            uint8_t* cls = *(uint8_t**)(obj + 0x10);
            if (!FastPtrOk(cls) || !UeCachedReadable(&clsMem, cls, 0x20)) continue;
            char cnm[128];
            if (!UeReadFNameCached(*(const uint32_t*)(cls + 0x18), cnm, sizeof(cnm), &nc)) continue;
            if (strcmp(cnm, className) != 0) continue;
            char onm[128];
            if (!UeReadFNameCached(*(const uint32_t*)(obj + 0x18), onm, sizeof(onm), &nc)) continue;
            bool isCdo = (strncmp(onm, "Default__", 9) == 0);
            if (wantCdo != isCdo) continue;
            return obj;
        }
    }
    return NULL;
}

static uint8_t* UeFindLiveObject(const char* className) {
    return UeFindObjectByClassAndPrefix(className, false);
}

static uint8_t* UeFindCDO(const char* className) {
    return UeFindObjectByClassAndPrefix(className, true);
}

static int UeFindAllLiveObjects(const char* className, uint8_t** outArr, int maxOut) {
    if (!g_ue.ready || !outArr || maxOut <= 0) return 0;
    int32_t n = UeGetNumObjects();
    if (n <= 0) return 0;
    uint8_t** chunks = *(uint8_t***)(g_ue.objArrBase + 0x00);
    if (!IsReadablePtr(chunks, 8)) return 0;
    int found = 0;
    int32_t lastChunk = (n - 1) >> 16;
    UeNameBlkCache nc = { 0xFFFFFFFFu, NULL, {0, 0}, {0, 0} };
    UeMemCache objMem = {0, 0}, clsMem = {0, 0};
    for (int32_t ci = lastChunk; ci >= 0 && found < maxOut; ci--) {
        if (!IsReadablePtr(&chunks[ci], 8)) continue;
        uint8_t* ch = chunks[ci];
        int32_t hi = (ci == lastChunk) ? ((n - 1) & 0xFFFF) : 65535;
        if (!IsReadablePtr(ch, (size_t)(hi + 1) * (size_t)g_ue.itemStride)) continue;
        for (int32_t j = hi; j >= 0 && found < maxOut; j--) {
            uint8_t* obj = *(uint8_t**)(ch + (size_t)j * (size_t)g_ue.itemStride + (size_t)g_ue.itemObjOff);
            if (!FastPtrOk(obj) || !UeCachedReadable(&objMem, obj, 0x28)) continue;
            if (!FfrsUeObjectFlagsLive(*(const uint32_t*)(obj + 0x08))) continue;
            uint8_t* cls = *(uint8_t**)(obj + 0x10);
            if (!FastPtrOk(cls) || !UeCachedReadable(&clsMem, cls, 0x20)) continue;
            char cnm[128];
            if (!UeReadFNameCached(*(const uint32_t*)(cls + 0x18), cnm, sizeof(cnm), &nc)) continue;
            if (strcmp(cnm, className) != 0) continue;
            char onm[128];
            if (!UeReadFNameCached(*(const uint32_t*)(obj + 0x18), onm, sizeof(onm), &nc)) continue;
            if (strncmp(onm, "Default__", 9) == 0) continue;
            outArr[found++] = obj;
        }
    }
    return found;
}

static int UeFindPropOffset(uint8_t* obj, const char* propName) {
    if (!g_ue.ready || !IsReadablePtr(obj, 0x20)) return -1;
    uint8_t* cls = *(uint8_t**)(obj + 0x10);
    int depth = 0;
    while (IsReadablePtr(cls, 0x68) && depth < 10) {
        uint8_t* fp = *(uint8_t**)(cls + g_ue.childPropOff);
        int cnt = 0;
        while (IsReadablePtr(fp, 0x60) && cnt < 400) {
            char pn[128];
            if (UeReadFName(*(uint32_t*)(fp + g_ue.ffieldNameOff), pn, sizeof(pn)) &&
                strcmp(pn, propName) == 0) {
                return (int)(*(uint32_t*)(fp + g_ue.fpropOffsetOff));
            }
            fp = *(uint8_t**)(fp + g_ue.ffieldNextOff);
            cnt++;
        }
        cls = *(uint8_t**)(cls + 0x40);
        depth++;
    }
    return -1;
}

static int UeFindFuncParamOffset(uint8_t* fnObj, const char* paramName) {
    if (!g_ue.ready || !IsReadablePtr(fnObj, 0x68)) return -1;
    uint8_t* fp = *(uint8_t**)(fnObj + g_ue.childPropOff);
    int cnt = 0;
    while (IsReadablePtr(fp, 0x60) && cnt < 64) {
        char pn[128];
        if (UeReadFName(*(uint32_t*)(fp + g_ue.ffieldNameOff), pn, sizeof(pn)) &&
            strcmp(pn, paramName) == 0) {
            return (int)(*(uint32_t*)(fp + g_ue.fpropOffsetOff));
        }
        fp = *(uint8_t**)(fp + g_ue.ffieldNextOff);
        cnt++;
    }
    return -1;
}

static uint8_t* UeFindFunction(const char* outerClassName, const char* funcName) {
    if (!g_ue.ready) return NULL;
    int32_t n = UeGetNumObjects();
    if (n <= 0) return NULL;
    uint8_t** chunks = *(uint8_t***)(g_ue.objArrBase + 0x00);
    if (!IsReadablePtr(chunks, 8)) return NULL;

    int32_t lastChunk = (n - 1) >> 16;
    UeNameBlkCache nc = { 0xFFFFFFFFu, NULL, {0, 0}, {0, 0} };
    UeMemCache objMem = {0, 0}, clsMem = {0, 0}, outMem = {0, 0};
    for (int32_t ci = 0; ci <= lastChunk; ci++) {
        if (!IsReadablePtr(&chunks[ci], 8)) continue;
        uint8_t* ch = chunks[ci];
        int32_t hi = (ci == lastChunk) ? ((n - 1) & 0xFFFF) : 65535;
        if (!IsReadablePtr(ch, (size_t)(hi + 1) * (size_t)g_ue.itemStride)) continue;
        for (int32_t j = 0; j <= hi; j++) {
            uint8_t* obj = *(uint8_t**)(ch + (size_t)j * (size_t)g_ue.itemStride + (size_t)g_ue.itemObjOff);
            if (!FastPtrOk(obj) || !UeCachedReadable(&objMem, obj, 0x28)) continue;
            if (!FfrsUeObjectFlagsLive(*(const uint32_t*)(obj + 0x08))) continue;
            uint8_t* cls = *(uint8_t**)(obj + 0x10);
            if (!FastPtrOk(cls) || !UeCachedReadable(&clsMem, cls, 0x20)) continue;
            char cnm[64];
            if (!UeReadFNameCached(*(const uint32_t*)(cls + 0x18), cnm, sizeof(cnm), &nc) || strcmp(cnm, "Function") != 0) continue;
            char fnm[128];
            if (!UeReadFNameCached(*(const uint32_t*)(obj + 0x18), fnm, sizeof(fnm), &nc) || strcmp(fnm, funcName) != 0) continue;
            uint8_t* outer = *(uint8_t**)(obj + 0x20);
            if (!FastPtrOk(outer) || !UeCachedReadable(&outMem, outer, 0x20)) continue;
            char onm[128];
            if (UeReadFNameCached(*(const uint32_t*)(outer + 0x18), onm, sizeof(onm), &nc) && strcmp(onm, outerClassName) == 0) {
                return obj;
            }
        }
    }
    return NULL;
}

static bool UeCallProcessEvent(void* obj, void* fn, void* params) {
    if (!g_ue.ready || !obj || !fn) return false;
    if (!UeEnsureProcessEventIdx()) return false;
    if (!IsReadablePtr(obj, 0x20) || !IsReadablePtr(fn, 0x20)) return false;
    if (!FfrsUeObjectFlagsLive(*(const uint32_t*)((const uint8_t*)obj + 0x08))) return false;
    if (!FfrsUeObjectFlagsLive(*(const uint32_t*)((const uint8_t*)fn + 0x08))) return false;
    void** vtbl = *(void***)obj;
    if (!IsReadablePtr(&vtbl[g_ue.processEventIdx], 8)) return false;
    PFN_ProcessEvent pe = (PFN_ProcessEvent)vtbl[g_ue.processEventIdx];
    if (!FfrsUePtrInCodeSection((const void*)pe, g_ue.codeBase, g_ue.codeSize)) return false;
    if (!IsReadablePtr((const void*)pe, 8)) return false;
    pe(obj, fn, params);
    return true;
}

/* Opt-in reflection dumper (active ONLY when FFRS_QA_DUMP=1 is set in env) */
static void UeDumpReflectionWithParams(const wchar_t* outPath, const char* const* classNames, int classCount) {
    if (!g_ue.ready || !outPath || !outPath[0]) return;
    FILE* f = _wfopen(outPath, L"wb");
    if (!f) return;
    fprintf(f, "{\n  \"engine\": \"UE5.6\",\n  \"processEventIdx\": %d,\n  \"childPropOff\": %d,\n  \"ffieldNextOff\": %d,\n  \"ffieldNameOff\": %d,\n  \"fpropOffsetOff\": %d,\n  \"numObjects\": %d,\n  \"classes\": {\n",
            g_ue.processEventIdx, g_ue.childPropOff, g_ue.ffieldNextOff, g_ue.ffieldNameOff, g_ue.fpropOffsetOff, UeGetNumObjects());
    fflush(f);

    int32_t n = UeGetNumObjects();
    uint8_t** chunks = *(uint8_t***)(g_ue.objArrBase + 0x00);
    int32_t lastChunk = (n > 0) ? ((n - 1) >> 16) : -1;

    for (int c = 0; c < classCount; c++) {
        uint8_t* liveObj = UeFindLiveObject(classNames[c]);
        uint8_t* cdoObj = UeFindCDO(classNames[c]);
        uint8_t* probe = liveObj ? liveObj : cdoObj;
        fprintf(f, "    \"%s\": {\n      \"live\": %s,\n      \"cdo\": %s,\n      \"props\": [",
                classNames[c], liveObj ? "true" : "false", cdoObj ? "true" : "false");
        if (probe && IsReadablePtr(probe, 0x20)) {
            uint8_t* cls = *(uint8_t**)(probe + 0x10);
            int emitted = 0;
            for (int depth = 0; depth < 3 && IsReadablePtr(cls, 0x68); depth++) {
                uint8_t* fp = *(uint8_t**)(cls + g_ue.childPropOff);
                for (int cnt = 0; cnt < 200 && IsReadablePtr(fp, 0x60); cnt++) {
                    char pn[128] = {0}, tn[64] = {0};
                    if (UeReadFName(*(uint32_t*)(fp + g_ue.ffieldNameOff), pn, sizeof(pn))) {
                        uint8_t* fc = *(uint8_t**)(fp + 0x08);
                        if (IsReadablePtr(fc, 8)) UeReadFName(*(uint32_t*)(fc + 0x00), tn, sizeof(tn));
                        uint32_t off = *(uint32_t*)(fp + g_ue.fpropOffsetOff);
                        fprintf(f, "%s{\"name\":\"%s\",\"type\":\"%s\",\"off\":%u}", emitted++ ? "," : "", pn, tn, off);
                    }
                    fp = *(uint8_t**)(fp + g_ue.ffieldNextOff);
                }
                cls = *(uint8_t**)(cls + 0x40);
            }
        }
        fprintf(f, "],\n      \"funcs\": [");
        int fem = 0;
        if (IsReadablePtr(chunks, 8) && n > 0) {
            for (int32_t ci = 0; ci <= lastChunk; ci++) {
                if (!IsReadablePtr(&chunks[ci], 8)) continue;
                uint8_t* ch = chunks[ci];
                int32_t hi = (ci == lastChunk) ? ((n - 1) & 0xFFFF) : 65535;
                if (!IsReadablePtr(ch, (size_t)(hi + 1) * (size_t)g_ue.itemStride)) continue;
                for (int32_t j = 0; j <= hi; j++) {
                    uint8_t* o = *(uint8_t**)(ch + (size_t)j * (size_t)g_ue.itemStride + (size_t)g_ue.itemObjOff);
                    if (!FastPtrOk(o) || !IsReadablePtr(o, 0x28)) continue;
                    if (!FfrsUeObjectFlagsLive(*(uint32_t*)(o + 0x08))) continue;
                    uint8_t* cl = *(uint8_t**)(o + 0x10);
                    if (!FastPtrOk(cl) || !IsReadablePtr(cl, 0x20)) continue;
                    char cn[64];
                    if (!UeReadFName(*(uint32_t*)(cl + 0x18), cn, sizeof(cn)) || strcmp(cn, "Function") != 0) continue;
                    uint8_t* outer = *(uint8_t**)(o + 0x20);
                    if (!FastPtrOk(outer) || !IsReadablePtr(outer, 0x20)) continue;
                    char on[128];
                    if (!UeReadFName(*(uint32_t*)(outer + 0x18), on, sizeof(on)) || strcmp(on, classNames[c]) != 0) continue;
                    char fn[128];
                    if (!UeReadFName(*(uint32_t*)(o + 0x18), fn, sizeof(fn))) continue;
                    fprintf(f, "%s{\"name\":\"%s\",\"params\":[", fem++ ? "," : "", fn);
                    uint8_t* fp = IsReadablePtr(o, 0x68) ? *(uint8_t**)(o + g_ue.childPropOff) : NULL;
                    int pem = 0;
                    for (int pc = 0; pc < 32 && IsReadablePtr(fp, 0x60); pc++) {
                        char pn[128] = {0}, tn[64] = {0};
                        if (UeReadFName(*(uint32_t*)(fp + g_ue.ffieldNameOff), pn, sizeof(pn))) {
                            uint8_t* fc = *(uint8_t**)(fp + 0x08);
                            if (IsReadablePtr(fc, 8)) UeReadFName(*(uint32_t*)(fc + 0x00), tn, sizeof(tn));
                            uint32_t off = *(uint32_t*)(fp + g_ue.fpropOffsetOff);
                            fprintf(f, "%s{\"n\":\"%s\",\"t\":\"%s\",\"o\":%u}", pem++ ? "," : "", pn, tn, off);
                        }
                        fp = *(uint8_t**)(fp + g_ue.ffieldNextOff);
                    }
                    fprintf(f, "]}");
                }
            }
        }
        fprintf(f, "]\n    }%s\n", (c + 1 < classCount) ? "," : "");
        fflush(f);
    }
    fprintf(f, "  }\n}\n");
    fclose(f);
}

#endif
