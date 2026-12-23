#include "ffrs_crystal_ui.h"

/* =========================================================================
 * FINAL FANTASY RESONANCE (Steam AppID 3259780, UE 5.4)
 * Native winhttp.dll Proxy + Live UE5.4 Reflection Mod-Menu Engine
 * Denuvo-safe: ZERO .text patching, all UObject calls run on UE5 game thread.
 * ========================================================================= */

static HMODULE g_selfMod = NULL;
static wchar_t g_iniPath[MAX_PATH] = {0};
static wchar_t g_dumpPath[MAX_PATH] = {0};
static wchar_t g_saveDir[MAX_PATH] = {0};

static const char* const kQaDumpClasses[] = {
    "CPP_BFL_SaveData",
    "CPP_BFL_SaveDataPlayer",
    "CPP_BFL_SaveDataInventory",
    "CPP_BFL_SaveDataUnit",
    "CPP_BFL_SaveDataParty",
    "CPP_BFL_SaveDataDLC",
    "CPP_BFL_Vision",
    "CPP_BFL_Battle",
    "CPP_BFL_Btl_Result",
    "CPP_BFL_Encount",
    "CPP_BFL_Item",
    "CPP_BtlGameSpeedManager",
    "CPP_BtlUnitManager",
    "CPP_BtlUnit",
    "CPP_BtlUnitParameter",
    "CPP_BtlManager",
    "WorldSettings"
};

#define FFRS_ARR_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* =========================================================================
 * Safe Property Read / Write Helpers
 * ========================================================================= */
static bool FfrsReadI32(uint8_t* obj, const char* prop, int32_t* out) {
    int off = UeFindPropOffset(obj, prop);
    if (off < 0 || !IsReadablePtr(obj + off, 4)) return false;
    *out = *(int32_t*)(obj + off);
    return true;
}

static bool FfrsWriteI32(uint8_t* obj, const char* prop, int32_t val) {
    int off = UeFindPropOffset(obj, prop);
    if (off < 0 || !IsWritablePtr(obj + off, 4)) return false;
    *(int32_t*)(obj + off) = val;
    return true;
}

static bool FfrsReadF32(uint8_t* obj, const char* prop, float* out) {
    int off = UeFindPropOffset(obj, prop);
    if (off < 0 || !IsReadablePtr(obj + off, 4)) return false;
    *out = *(float*)(obj + off);
    return true;
}

static bool FfrsWriteF32(uint8_t* obj, const char* prop, float val) {
    int off = UeFindPropOffset(obj, prop);
    if (off < 0 || !IsWritablePtr(obj + off, 4)) return false;
    *(float*)(obj + off) = val;
    return true;
}

static bool FfrsWriteU8(uint8_t* obj, const char* prop, uint8_t val) {
    int off = UeFindPropOffset(obj, prop);
    if (off < 0 || !IsWritablePtr(obj + off, 1)) return false;
    *(uint8_t*)(obj + off) = val;
    return true;
}

/* =========================================================================
 * Cached Blueprint Function Library (BFL) Lookup + FField Param Packing
 * ========================================================================= */
typedef struct FfrsParamSlot {
    char name[64];
    char type[48];
    uint32_t offset;
} FfrsParamSlot;

#define FFRS_BFL_CACHE_CAP 48
typedef struct FfrsBflCacheEntry {
    const char* clsName;
    const char* fnName;
    uint8_t* cdo;
    uint8_t* fn;
    FfrsParamSlot slots[12];
    int nSlots;
    uint32_t lastMissMs;
} FfrsBflCacheEntry;

static FfrsBflCacheEntry g_bflCache[FFRS_BFL_CACHE_CAP] = {};
static int g_bflCacheCount = 0;

static int FfrsEnumFuncParams(uint8_t* fnObj, FfrsParamSlot* out, int maxOut) {
    if (!g_ue.ready || !IsReadablePtr(fnObj, 0x68) || !out || maxOut <= 0) return 0;
    uint8_t* fp = *(uint8_t**)(fnObj + g_ue.childPropOff);
    int n = 0;
    for (int i = 0; i < 32 && n < maxOut && IsReadablePtr(fp, 0x60); i++) {
        char pn[64] = {0}, tn[48] = {0};
        if (UeReadFName(*(uint32_t*)(fp + g_ue.ffieldNameOff), pn, sizeof(pn)) && pn[0]) {
            uint8_t* fc = *(uint8_t**)(fp + 0x08);
            if (IsReadablePtr(fc, 8)) UeReadFName(*(uint32_t*)(fc + 0x00), tn, sizeof(tn));
            strncpy(out[n].name, pn, 63);
            out[n].name[63] = 0;
            strncpy(out[n].type, tn, 47);
            out[n].type[47] = 0;
            out[n].offset = *(uint32_t*)(fp + g_ue.fpropOffsetOff);
            n++;
        }
        fp = *(uint8_t**)(fp + g_ue.ffieldNextOff);
    }
    return n;
}

static FfrsBflCacheEntry* FfrsGetBflSlot(const char* clsName, const char* fnName) {
    for (int i = 0; i < g_bflCacheCount; i++) {
        if (strcmp(g_bflCache[i].clsName, clsName) == 0 && strcmp(g_bflCache[i].fnName, fnName) == 0) {
            return &g_bflCache[i];
        }
    }
    if (g_bflCacheCount >= FFRS_BFL_CACHE_CAP) return NULL;
    FfrsBflCacheEntry* e = &g_bflCache[g_bflCacheCount++];
    memset(e, 0, sizeof(*e));
    e->clsName = clsName;
    e->fnName = fnName;
    return e;
}

static bool FfrsResolveFnCached(
    const char* clsName,
    const char* fnName,
    uint8_t** outFn,
    const FfrsParamSlot** outSlots,
    int* outNSlots
) {
    *outFn = NULL;
    if (outSlots) *outSlots = NULL;
    if (outNSlots) *outNSlots = 0;
    FfrsBflCacheEntry* e = FfrsGetBflSlot(clsName, fnName);
    if (!e) {
        uint8_t* fn = UeFindFunction(clsName, fnName);
        if (!fn) return false;
        *outFn = fn;
        return true;
    }
    uint32_t now = (uint32_t)GetTickCount();
    if (e->fn && UeIsFunctionLiveOfOuter(e->fn, clsName, fnName)) {
        *outFn = e->fn;
        if (outSlots) *outSlots = e->slots;
        if (outNSlots) *outNSlots = e->nSlots;
        return true;
    }
    if (e->lastMissMs != 0u && !FfrsIsCachedPtrExpired(now, e->lastMissMs, 2500u)) {
        return false;
    }
    e->fn = UeFindFunction(clsName, fnName);
    if (!e->fn) {
        e->nSlots = 0;
        e->lastMissMs = now ? now : 1u;
        return false;
    }
    e->lastMissMs = 0u;
    e->nSlots = FfrsEnumFuncParams(e->fn, e->slots, 12);
    *outFn = e->fn;
    if (outSlots) *outSlots = e->slots;
    if (outNSlots) *outNSlots = e->nSlots;
    return true;
}

static bool FfrsResolveBflCached(
    const char* clsName,
    const char* fnName,
    uint8_t** outCdo,
    uint8_t** outFn,
    const FfrsParamSlot** outSlots,
    int* outNSlots
) {
    *outCdo = NULL;
    *outFn = NULL;
    if (!FfrsResolveFnCached(clsName, fnName, outFn, outSlots, outNSlots)) return false;
    FfrsBflCacheEntry* e = FfrsGetBflSlot(clsName, fnName);
    if (!e) {
        *outCdo = UeFindCDO(clsName);
        return *outCdo != NULL;
    }
    if (e->cdo && UeIsObjLiveOfClass(e->cdo, clsName)) {
        *outCdo = e->cdo;
        return true;
    }
    uint32_t now = (uint32_t)GetTickCount();
    if (e->lastMissMs != 0u && !FfrsIsCachedPtrExpired(now, e->lastMissMs, 2500u)) {
        return false;
    }
    e->cdo = UeFindCDO(clsName);
    if (!e->cdo) {
        e->lastMissMs = now ? now : 1u;
        return false;
    }
    e->lastMissMs = 0u;
    *outCdo = e->cdo;
    return true;
}

static bool FfrsSetWorldCtxIfNeeded(uint8_t* params, const FfrsParamSlot* slots, int nSlots) {
    void* world = (g_ue.gWorldPtr && IsReadablePtr(g_ue.gWorldPtr, 8)) ? *g_ue.gWorldPtr : NULL;
    if (!world) return false;
    for (int i = 0; i < nSlots; i++) {
        if (strstr(slots[i].name, "WorldContext") != NULL ||
            strcmp(slots[i].type, "ObjectProperty") == 0) {
            if (slots[i].offset + 8 <= 256) {
                *(void**)(params + slots[i].offset) = world;
                return true;
            }
        }
    }
    return false;
}

static bool FfrsCallBflRaw(const char* clsName, const char* fnName, void* paramsBuf) {
    uint8_t* cdo = NULL;
    uint8_t* fn = NULL;
    if (!FfrsResolveBflCached(clsName, fnName, &cdo, &fn, NULL, NULL)) return false;
    return UeCallProcessEvent(cdo, fn, paramsBuf);
}

static bool FfrsCallObjNoArgsI32(void* obj, const char* clsName, const char* fnName, int32_t* outRet) {
    uint8_t* fn = NULL;
    if (!obj || !FfrsResolveFnCached(clsName, fnName, &fn, NULL, NULL)) return false;
    uint8_t buf[64];
    memset(buf, 0, sizeof(buf));
    if (!UeCallProcessEvent(obj, fn, buf)) return false;
    if (outRet) *outRet = *(int32_t*)(buf + 0);
    return true;
}

static bool FfrsCallBflInt3(const char* clsName, const char* fnName, int32_t v0, int32_t v1, int32_t v2, int32_t* outRet) {
    uint8_t* cdo = NULL;
    uint8_t* fn = NULL;
    if (!FfrsResolveBflCached(clsName, fnName, &cdo, &fn, NULL, NULL)) return false;
    uint8_t buf[128];
    memset(buf, 0, sizeof(buf));
    *(int32_t*)(buf + 0x00) = v0;
    *(int32_t*)(buf + 0x04) = v1;
    *(int32_t*)(buf + 0x08) = v2;
    if (!UeCallProcessEvent(cdo, fn, buf)) return false;
    if (outRet) *outRet = *(int32_t*)(buf + 0x0C);
    return true;
}

static bool FfrsCallBflIntBool(const char* clsName, const char* fnName, int32_t v0, uint8_t b1) {
    uint8_t buf[64];
    memset(buf, 0, sizeof(buf));
    *(int32_t*)(buf + 0x00) = v0;
    *(uint8_t*)(buf + 0x04) = b1;
    return FfrsCallBflRaw(clsName, fnName, buf);
}

static bool FfrsCallBflInt1(const char* clsName, const char* fnName, int32_t val, int32_t* outRet) {
    uint8_t* cdo = NULL;
    uint8_t* fn = NULL;
    const FfrsParamSlot* slots = NULL;
    int ns = 0;
    if (!FfrsResolveBflCached(clsName, fnName, &cdo, &fn, &slots, &ns)) return false;
    FfrsParamSlot localSlots[12];
    if (!slots) { ns = FfrsEnumFuncParams(fn, localSlots, 12); slots = localSlots; }

    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    FfrsSetWorldCtxIfNeeded(buf, slots, ns);

    int retOff = -1;
    bool setArg = false;
    for (int i = 0; i < ns; i++) {
        if (strcmp(slots[i].name, "ReturnValue") == 0) {
            retOff = (int)slots[i].offset;
        } else if (!setArg && (strcmp(slots[i].type, "IntProperty") == 0 ||
                               strcmp(slots[i].type, "Int64Property") == 0 ||
                               strcmp(slots[i].type, "UInt32Property") == 0)) {
            if (slots[i].offset + 4 <= sizeof(buf)) {
                *(int32_t*)(buf + slots[i].offset) = val;
                setArg = true;
            }
        } else if (!setArg && strcmp(slots[i].type, "BoolProperty") == 0) {
            if (slots[i].offset + 1 <= sizeof(buf)) {
                *(uint8_t*)(buf + slots[i].offset) = (val != 0) ? 1 : 0;
                setArg = true;
            }
        }
    }
    if (!UeCallProcessEvent(cdo, fn, buf)) return false;
    if (outRet && retOff >= 0 && retOff + 4 <= (int)sizeof(buf)) {
        *outRet = *(int32_t*)(buf + retOff);
    }
    return true;
}

static bool FfrsCallBflInt2(const char* clsName, const char* fnName, int32_t v0, int32_t v1, int32_t* outRet) {
    uint8_t* cdo = NULL;
    uint8_t* fn = NULL;
    const FfrsParamSlot* slots = NULL;
    int ns = 0;
    if (!FfrsResolveBflCached(clsName, fnName, &cdo, &fn, &slots, &ns)) return false;
    FfrsParamSlot localSlots[12];
    if (!slots) { ns = FfrsEnumFuncParams(fn, localSlots, 12); slots = localSlots; }

    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    FfrsSetWorldCtxIfNeeded(buf, slots, ns);

    int retOff = -1;
    int intIdx = 0;
    int32_t vals[2] = { v0, v1 };
    for (int i = 0; i < ns; i++) {
        if (strcmp(slots[i].name, "ReturnValue") == 0) {
            retOff = (int)slots[i].offset;
        } else if (intIdx < 2 && (strcmp(slots[i].type, "IntProperty") == 0 ||
                                  strcmp(slots[i].type, "Int64Property") == 0 ||
                                  strcmp(slots[i].type, "EnumProperty") == 0 ||
                                  strcmp(slots[i].type, "ByteProperty") == 0)) {
            if (slots[i].offset + 4 <= sizeof(buf)) {
                *(int32_t*)(buf + slots[i].offset) = vals[intIdx++];
            }
        }
    }
    if (!UeCallProcessEvent(cdo, fn, buf)) return false;
    if (outRet && retOff >= 0 && retOff + 4 <= (int)sizeof(buf)) {
        *outRet = *(int32_t*)(buf + retOff);
    }
    return true;
}

static bool FfrsCallBflNoArgs(const char* clsName, const char* fnName, int32_t* outRet) {
    uint8_t* cdo = NULL;
    uint8_t* fn = NULL;
    const FfrsParamSlot* slots = NULL;
    int ns = 0;
    if (!FfrsResolveBflCached(clsName, fnName, &cdo, &fn, &slots, &ns)) return false;
    FfrsParamSlot localSlots[12];
    if (!slots) { ns = FfrsEnumFuncParams(fn, localSlots, 12); slots = localSlots; }

    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    FfrsSetWorldCtxIfNeeded(buf, slots, ns);
    int retOff = -1;
    for (int i = 0; i < ns; i++) {
        if (strcmp(slots[i].name, "ReturnValue") == 0) retOff = (int)slots[i].offset;
    }
    if (!UeCallProcessEvent(cdo, fn, buf)) return false;
    if (outRet && retOff >= 0 && retOff + 4 <= (int)sizeof(buf)) {
        *outRet = *(int32_t*)(buf + retOff);
    }
    return true;
}

/* =========================================================================
 * Paths, INI Persistence (opt-in) & Offline Save Backup Manager
 * ========================================================================= */
static void FfrsInitPaths(void) {
    if (g_iniPath[0]) return;
    wchar_t buf[MAX_PATH] = {0};
    if (GetModuleFileNameW(g_selfMod, buf, MAX_PATH) > 0) {
        wchar_t* slash = wcsrchr(buf, L'\\');
        if (slash) {
            *(slash + 1) = 0;
            wcsncpy(g_iniPath, buf, MAX_PATH - 1);
            wcsncat(g_iniPath, L"ffrs_mod.ini", MAX_PATH - wcslen(g_iniPath) - 1);
            wcsncpy(g_dumpPath, buf, MAX_PATH - 1);
            wcsncat(g_dumpPath, L"ffrs_ue5_reflection.json", MAX_PATH - wcslen(g_dumpPath) - 1);
        }
    }
}

static bool FfrsDirHasSavFiles(const wchar_t* dir) {
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH - 1, L"%ls\\*.sav", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return true;
}

static void FfrsLocateSaveDir(void) {
    if (g_saveDir[0] && FfrsDirHasSavFiles(g_saveDir)) return;
    g_saveDir[0] = 0;

    wchar_t userProf[MAX_PATH] = {0};
    wchar_t localApp[MAX_PATH] = {0};
    GetEnvironmentVariableW(L"USERPROFILE", userProf, MAX_PATH);
    GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH);

    const wchar_t* roots[4] = {
        L"\\FFRS\\Steam",
        L"\\FFRS\\Saved\\SaveGames",
        L"\\Documents\\My Games\\FINAL FANTASY RESONANCE\\Steam",
        L"\\Documents\\My Games\\FINAL FANTASY RESONANCE"
    };

    for (int r = 0; r < 4; r++) {
        wchar_t base[MAX_PATH] = {0};
        _snwprintf(base, MAX_PATH - 1, L"%ls%ls", (r < 2) ? localApp : userProf, roots[r]);
        if (FfrsDirHasSavFiles(base)) {
            wcsncpy(g_saveDir, base, MAX_PATH - 1);
            return;
        }
        /* Check SteamID subdirectories */
        wchar_t pat[MAX_PATH];
        _snwprintf(pat, MAX_PATH - 1, L"%ls\\*", base);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0 &&
                    wcscmp(fd.cFileName, L"NeoruBackups") != 0) {
                    wchar_t sub[MAX_PATH];
                    _snwprintf(sub, MAX_PATH - 1, L"%ls\\%ls", base, fd.cFileName);
                    if (FfrsDirHasSavFiles(sub)) {
                        wcsncpy(g_saveDir, sub, MAX_PATH - 1);
                        FindClose(h);
                        return;
                    }
                    wchar_t sub2[MAX_PATH];
                    _snwprintf(sub2, MAX_PATH - 1, L"%ls\\SaveGames", sub);
                    if (FfrsDirHasSavFiles(sub2)) {
                        wcsncpy(g_saveDir, sub2, MAX_PATH - 1);
                        FindClose(h);
                        return;
                    }
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
}

static void FfrsScanBackups(void) {
    FfrsLocateSaveDir();
    g_st.backupCount = 0;
    g_st.lastBackupLabel[0] = 0;
    if (!g_saveDir[0]) return;

    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH - 1, L"%ls\\NeoruBackups\\backup_*", g_saveDir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    wchar_t newest[64] = {0};
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            g_st.backupCount++;
            if (wcscmp(fd.cFileName, newest) > 0) {
                wcsncpy(newest, fd.cFileName, 63);
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (newest[0]) {
        wcsncpy(g_st.lastBackupLabel, newest + 7, 47); /* strip "backup_" */
    }
}

static bool FfrsJoinPathW(wchar_t* dst, size_t cap, const wchar_t* dir, const wchar_t* leaf) {
    if (!dst || cap == 0 || !dir || !leaf) return false;
    int n = _snwprintf(dst, cap, L"%ls\\%ls", dir, leaf);
    if (n <= 0 || (size_t)n >= cap) {
        dst[0] = 0;
        return false;
    }
    return true;
}

static void FfrsRemoveIncompleteBackupDir(const wchar_t* dir) {
    wchar_t pat[MAX_PATH];
    if (FfrsJoinPathW(pat, MAX_PATH, dir, L"*.sav")) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    wchar_t p[MAX_PATH];
                    if (FfrsJoinPathW(p, MAX_PATH, dir, fd.cFileName)) DeleteFileW(p);
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    RemoveDirectoryW(dir);
}

static bool FfrsFileIsReadable(const wchar_t* path) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

static bool FfrsBackupSavesNow(void) {
    FfrsLocateSaveDir();
    if (!g_saveDir[0]) {
        FfrsSetStatus(L"Папка сейвов не найдена. Сохранитесь в игре хотя бы один раз.",
                      L"Save folder not found. Save once in-game first.");
        return false;
    }
    wchar_t bkRoot[MAX_PATH];
    if (!FfrsJoinPathW(bkRoot, MAX_PATH, g_saveDir, L"NeoruBackups")) {
        FfrsSetStatus(L"Путь к папке бэкапов слишком длинный.", L"Backup folder path is too long.");
        return false;
    }
    if (!CreateDirectoryW(bkRoot, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        FfrsSetStatus(L"Не удалось создать папку NeoruBackups.", L"Failed to create NeoruBackups folder.");
        return false;
    }

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t stamp[48];
    _snwprintf(stamp, 47, L"backup_%04u%02u%02u_%02u%02u%02u",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    stamp[47] = 0;

    wchar_t dstDir[MAX_PATH];
    if (!FfrsJoinPathW(dstDir, MAX_PATH, bkRoot, stamp) || !CreateDirectoryW(dstDir, NULL)) {
        FfrsSetStatus(L"Не удалось создать каталог резервной копии.", L"Failed to create backup directory.");
        return false;
    }

    wchar_t pat[MAX_PATH];
    if (!FfrsJoinPathW(pat, MAX_PATH, g_saveDir, L"*.sav")) {
        RemoveDirectoryW(dstDir);
        FfrsSetStatus(L"Путь к сейвам слишком длинный.", L"Save path is too long.");
        return false;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    int attempted = 0;
    int copied = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                attempted++;
                wchar_t src[MAX_PATH], dst[MAX_PATH];
                if (FfrsJoinPathW(src, MAX_PATH, g_saveDir, fd.cFileName) &&
                    FfrsJoinPathW(dst, MAX_PATH, dstDir, fd.cFileName) &&
                    CopyFileW(src, dst, FALSE)) {
                    copied++;
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }

    FfrsCopyBatchStatus status = FfrsEvaluateCopyBatch(attempted, copied);
    if (status == FFRS_COPY_OK) {
        FfrsScanBackups();
        FfrsSetStatus(L"Резервная копия сейвов успешно создана.", L"Save backup created successfully.");
        return true;
    }
    FfrsRemoveIncompleteBackupDir(dstDir);
    FfrsScanBackups();
    if (status == FFRS_COPY_NONE) {
        FfrsSetStatus(L"Файлы *.sav не найдены для резервной копии.", L"No *.sav files found to back up.");
    } else {
        FfrsSetStatus(L"Не удалось скопировать все файлы сейвов. Неполный бэкап удалён.",
                      L"Failed to copy all save files. Incomplete backup removed.");
    }
    return false;
}

static bool FfrsRestoreLatestBackup(void) {
    FfrsScanBackups();
    if (!g_saveDir[0] || !g_st.lastBackupLabel[0]) {
        FfrsSetStatus(L"Резервные копии сейвов пока отсутствуют.", L"No save backups found yet.");
        return false;
    }
    wchar_t bkFolder[128];
    _snwprintf(bkFolder, 127, L"NeoruBackups\\backup_%ls", g_st.lastBackupLabel);
    bkFolder[127] = 0;
    wchar_t srcDir[MAX_PATH], pat[MAX_PATH];
    if (!FfrsJoinPathW(srcDir, MAX_PATH, g_saveDir, bkFolder) ||
        !FfrsJoinPathW(pat, MAX_PATH, srcDir, L"*.sav")) {
        FfrsSetStatus(L"Путь к бэкапу слишком длинный.", L"Backup path is too long.");
        return false;
    }

    /* Fail closed before overwriting any live save if any backup file is unreadable. */
    int preChecked = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                wchar_t src[MAX_PATH];
                if (!FfrsJoinPathW(src, MAX_PATH, srcDir, fd.cFileName) || !FfrsFileIsReadable(src)) {
                    FindClose(h);
                    FfrsSetStatus(L"Файл в бэкапе недоступен. Восстановление отменено.",
                                  L"A backup file is unreadable. Restore cancelled.");
                    return false;
                }
                preChecked++;
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (preChecked == 0) {
        FfrsSetStatus(L"В последнем бэкапе нет файлов *.sav.", L"Latest backup contains no *.sav files.");
        return false;
    }

    int attempted = 0;
    int restored = 0;
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                attempted++;
                wchar_t src[MAX_PATH], dst[MAX_PATH];
                if (FfrsJoinPathW(src, MAX_PATH, srcDir, fd.cFileName) &&
                    FfrsJoinPathW(dst, MAX_PATH, g_saveDir, fd.cFileName) &&
                    CopyFileW(src, dst, FALSE)) {
                    restored++;
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (FfrsCopyBatchSucceeded(attempted, restored)) {
        FfrsSetStatus(L"Последний бэкап сейвов восстановлен. Загрузите слот в игре.",
                      L"Latest save backup restored. Load your slot in-game.");
        return true;
    }
    FfrsSetStatus(L"Восстановлены не все файлы бэкапа. Закройте меню сохранений и повторите.",
                  L"Not all backup files could be restored. Close the save menu and retry.");
    return false;
}

static void FfrsSaveIniForce(void) {
    FfrsInitPaths();
    if (!g_iniPath[0]) return;
    wchar_t b[16];
    WritePrivateProfileStringW(L"Toggles", L"GodMode", g_st.godMode ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Toggles", L"InfMp", g_st.infMp ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Toggles", L"InstantStagger", g_st.instantStagger ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Toggles", L"FullLimitBurst", g_st.fullLimitBurst ? L"1" : L"0", g_iniPath);
    _snwprintf(b, 15, L"%d", g_st.dmgMultIdx);
    WritePrivateProfileStringW(L"Toggles", L"DmgMultIdx", b, g_iniPath);
    _snwprintf(b, 15, L"%d", g_st.expMrpMultIdx);
    WritePrivateProfileStringW(L"Toggles", L"ExpMrpMultIdx", b, g_iniPath);
    WritePrivateProfileStringW(L"Toggles", L"DropSteal100", g_st.dropSteal100 ? L"1" : L"0", g_iniPath);
    _snwprintf(b, 15, L"%d", g_st.speedIdx);
    WritePrivateProfileStringW(L"Toggles", L"SpeedIdx", b, g_iniPath);
    WritePrivateProfileStringW(L"Toggles", L"NoEncounters", g_st.noEncounters ? L"1" : L"0", g_iniPath);
    _snwprintf(b, 15, L"%d", g_st.gilMultIdx);
    WritePrivateProfileStringW(L"Toggles", L"GilMultIdx", b, g_iniPath);
    WritePrivateProfileStringW(L"Settings", L"Autosave", g_st.autosaveIni ? L"1" : L"0", g_iniPath);
    WritePrivateProfileStringW(L"Settings", L"LangEn", NeoruIsEn() ? L"1" : L"0", g_iniPath);
    FfrsSetStatus(L"Настройки записаны в ffrs_mod.ini.", L"Settings written to ffrs_mod.ini.");
}

static void FfrsSaveIniIfEnabled(void) {
    if (g_st.autosaveIni) FfrsSaveIniForce();
}

static void FfrsLoadIni(void) {
    FfrsInitPaths();
    if (!g_iniPath[0] || GetFileAttributesW(g_iniPath) == INVALID_FILE_ATTRIBUTES) return;
    g_st.godMode        = GetPrivateProfileIntW(L"Toggles", L"GodMode", 0, g_iniPath) != 0;
    g_st.infMp          = GetPrivateProfileIntW(L"Toggles", L"InfMp", 0, g_iniPath) != 0;
    g_st.instantStagger = GetPrivateProfileIntW(L"Toggles", L"InstantStagger", 0, g_iniPath) != 0;
    g_st.fullLimitBurst = GetPrivateProfileIntW(L"Toggles", L"FullLimitBurst", 0, g_iniPath) != 0;
    g_st.dmgMultIdx     = (int)(GetPrivateProfileIntW(L"Toggles", L"DmgMultIdx", 0, g_iniPath) % 5);
    g_st.expMrpMultIdx  = (int)(GetPrivateProfileIntW(L"Toggles", L"ExpMrpMultIdx", 0, g_iniPath) % 4);
    g_st.dropSteal100   = GetPrivateProfileIntW(L"Toggles", L"DropSteal100", 0, g_iniPath) != 0;
    g_st.speedIdx       = (int)(GetPrivateProfileIntW(L"Toggles", L"SpeedIdx", 0, g_iniPath) % 4);
    g_st.noEncounters   = GetPrivateProfileIntW(L"Toggles", L"NoEncounters", 0, g_iniPath) != 0;
    g_st.gilMultIdx     = (int)(GetPrivateProfileIntW(L"Toggles", L"GilMultIdx", 0, g_iniPath) % 4);
    g_st.autosaveIni    = GetPrivateProfileIntW(L"Settings", L"Autosave", 0, g_iniPath) != 0;
    if (GetPrivateProfileIntW(L"Settings", L"LangEn", 0, g_iniPath) != 0) NeoruSetLangEn(1);
}

static void FfrsOpenUrlSafe(const wchar_t* url) {
    if (url && url[0]) ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
}

/* =========================================================================
 * Live UE5.6 Battle, World, Party & Spawner Logic (Game Thread Only!)
 * ========================================================================= */
static uint8_t* g_cachedWs[24] = {};
static int g_cachedWsCount = 0;
static const char* g_cachedWsClass = "CPP_MuchaWorldSetting";
static uint32_t g_cachedWsScanMs = 0;
static int g_cachedTimeDilationOff = -1;
static uint8_t* g_cachedSpdMgr = NULL;
static uint32_t g_cachedSpdMgrScanMs = 0;
static bool g_speedAppliedNonDefault = false;

static uint8_t* g_cachedUnits[32] = {};
static int g_cachedUnitsCount = 0;
static uint32_t g_cachedUnitsScanMs = 0;
static int32_t g_cachedPartyIds[FFRS_MAX_PARTY_HUD] = {0};
static int g_cachedPartyCount = 0;
static uint32_t g_cachedPartyScanMs = 0;
static bool g_btlAppliedNonDefault = false;
static uint32_t g_lastPeriodicDispatchMs = 0;

static void FfrsRefreshCachedWorldSettings(bool force) {
    uint32_t now = (uint32_t)GetTickCount();
    int alive = 0;
    for (int i = 0; i < g_cachedWsCount; i++) {
        if (UeIsObjLiveOfClass(g_cachedWs[i], g_cachedWsClass)) {
            g_cachedWs[alive++] = g_cachedWs[i];
        }
    }
    g_cachedWsCount = alive;
    if (force || (g_cachedWsCount == 0 && FfrsIsCachedPtrExpired(now, g_cachedWsScanMs, 2500u))) {
        g_cachedWsScanMs = now ? now : 1u;
        g_cachedWsClass = "CPP_MuchaWorldSetting";
        g_cachedWsCount = UeFindAllLiveObjects(g_cachedWsClass, g_cachedWs, 24);
        if (g_cachedWsCount == 0) {
            g_cachedWsClass = "WorldSettings";
            g_cachedWsCount = UeFindAllLiveObjects(g_cachedWsClass, g_cachedWs, 24);
        }
        g_cachedTimeDilationOff = -1;
    }
}

static void FfrsApplyWorldTimeDilation(bool forceReset) {
    if (g_st.speedIdx == 0 && !g_speedAppliedNonDefault && !forceReset) return;
    bool forceScan = forceReset || (g_st.speedIdx > 0 && !g_speedAppliedNonDefault);
    float targetSpd = FfrsSpeedFloat(g_st.speedIdx);
    FfrsRefreshCachedWorldSettings(forceScan && g_cachedWsCount == 0);
    for (int i = 0; i < g_cachedWsCount; i++) {
        uint8_t* ws = g_cachedWs[i];
        if (g_cachedTimeDilationOff < 0) {
            g_cachedTimeDilationOff = UeFindPropOffset(ws, "TimeDilation");
        }
        if (g_cachedTimeDilationOff >= 0 && IsWritablePtr(ws + g_cachedTimeDilationOff, 4)) {
            float cur = *(float*)(ws + g_cachedTimeDilationOff);
            if (cur > 0.05f && cur < 20.0f) {
                *(float*)(ws + g_cachedTimeDilationOff) = targetSpd;
            }
        }
    }
    uint32_t now = (uint32_t)GetTickCount();
    if (!UeIsObjLiveOfClass(g_cachedSpdMgr, "CPP_BtlGameSpeedManager")) {
        g_cachedSpdMgr = NULL;
        if (forceScan || FfrsIsCachedPtrExpired(now, g_cachedSpdMgrScanMs, 2500u)) {
            g_cachedSpdMgrScanMs = now ? now : 1u;
            g_cachedSpdMgr = UeFindLiveObject("CPP_BtlGameSpeedManager");
        }
    }
    if (g_cachedSpdMgr) {
        uint8_t* fn = NULL;
        const FfrsParamSlot* slots = NULL;
        int ns = 0;
        if (FfrsResolveFnCached("CPP_BtlGameSpeedManager", "SetSequenceGameSpeed", &fn, &slots, &ns)) {
            FfrsParamSlot localSlots[4];
            if (!slots) { ns = FfrsEnumFuncParams(fn, localSlots, 4); slots = localSlots; }
            uint8_t buf[64];
            memset(buf, 0, sizeof(buf));
            for (int i = 0; i < ns; i++) {
                if (strcmp(slots[i].type, "FloatProperty") == 0 && slots[i].offset + 4 <= sizeof(buf)) {
                    *(float*)(buf + slots[i].offset) = targetSpd;
                }
            }
            UeCallProcessEvent(g_cachedSpdMgr, fn, buf);
        }
    }
    g_speedAppliedNonDefault = (g_st.speedIdx > 0);
}

static void FfrsCollectPartyUnitIds(int32_t outIds[FFRS_MAX_PARTY_HUD], int* outCnt) {
    *outCnt = 0;
    for (int slot = 0; slot < FFRS_MAX_PARTY_HUD; slot++) {
        int32_t uid = 0;
        if (FfrsCallBflInt1("CPP_BFL_SaveDataParty", "GetPartyUnitIdFromIndex", slot, &uid) && uid > 0) {
            outIds[*outCnt] = uid;
            (*outCnt)++;
        }
    }
    g_cachedPartyCount = *outCnt;
    for (int i = 0; i < *outCnt; i++) g_cachedPartyIds[i] = outIds[i];
    uint32_t now = (uint32_t)GetTickCount();
    g_cachedPartyScanMs = now ? now : 1u;
}

static const wchar_t* FfrsNameByUnitId(int32_t uid, int slotFallback, bool isEn) {
    /* Standard FFRS playable IDs: fallback cleanly to slot index */
    if (uid == 10001 || uid == 1) return isEn ? L"Rain" : L"Рейн";
    if (uid == 10002 || uid == 2) return isEn ? L"Lasswell" : L"Лассвелл";
    if (uid == 10003 || uid == 3) return isEn ? L"Fina" : L"Фина";
    if (uid == 10004 || uid == 4) return isEn ? L"Lid" : L"Лид";
    if (uid == 10005 || uid == 5) return isEn ? L"Nichol" : L"Николь";
    if (uid == 10006 || uid == 6) return isEn ? L"Jake" : L"Джейк";
    if (uid == 10007 || uid == 7) return isEn ? L"Sakura" : L"Сакура";
    return FfrsUnitDisplayName(slotFallback, isEn);
}

/* Verified UE 5.6.1 CPP_BtlUnitParameter live offsets (zero .text patching, Denuvo-safe) */
#define FFRS_BTL_OFF_UID       0xF8
#define FFRS_BTL_OFF_LEVEL     0x100
#define FFRS_BTL_OFF_RELATION  0x10A /* uint8: 1 = Ally, 2 = Enemy */
#define FFRS_BTL_OFF_CUR_HP    0x10C
#define FFRS_BTL_OFF_CUR_MP    0x110
#define FFRS_BTL_OFF_CUR_BREAK 0x114
#define FFRS_BTL_OFF_BASE_HP   0x120
#define FFRS_BTL_OFF_MAX_MP    0x124
#define FFRS_BTL_OFF_ATK       0x12C
#define FFRS_BTL_OFF_MAG       0x134
#define FFRS_BTL_OFF_EXP       0x21C
#define FFRS_BTL_OFF_GIL       0x220
#define FFRS_BTL_OFF_DROP      0x230

typedef struct FfrsBattleUnitBaseline {
    uint8_t* ptr;
    int32_t internalIndex;
    int32_t peakHp;
    int32_t maxMp;
    int32_t baseAtk;
    int32_t baseMag;
    int32_t baseExp;
    int32_t baseGil;
    int32_t baseDrop;
} FfrsBattleUnitBaseline;

static FfrsBattleUnitBaseline g_btlBases[32] = {};
static int g_btlBaseCount = 0;

static uint8_t* g_mrpRowPtr = NULL;
static float g_origMrpRate = 1.0f;
static bool g_mrpRateCaptured = false;

static void FfrsRestoreDifficultyMrpRate(void) {
    if (g_mrpRateCaptured && g_mrpRowPtr && IsWritablePtr(g_mrpRowPtr + 0x28, 4)) {
        *(float*)(g_mrpRowPtr + 0x28) = g_origMrpRate;
    }
    g_mrpRateCaptured = false;
    g_mrpRowPtr = NULL;
}

static void FfrsApplyDifficultyMrpRate(float mult) {
    if (!g_ue.diffRowSlotPtr || !IsReadablePtr(g_ue.diffRowSlotPtr, 8)) return;
    if (mult <= 1.01f) {
        FfrsRestoreDifficultyMrpRate();
        return;
    }
    uint8_t* row = *g_ue.diffRowSlotPtr;
    if (!row) {
        FfrsCallBflNoArgs("CPP_BFL_SaveDataPlayer", "GetCurDifficultyMRPointRate", NULL);
        row = *g_ue.diffRowSlotPtr;
    }
    if (!row || !IsWritablePtr(row + 0x28, 4)) return;
    if (!g_mrpRateCaptured || g_mrpRowPtr != row) {
        if (g_mrpRateCaptured && g_mrpRowPtr && IsWritablePtr(g_mrpRowPtr + 0x28, 4)) {
            *(float*)(g_mrpRowPtr + 0x28) = g_origMrpRate;
        }
        float cur = *(float*)(row + 0x28);
        if (cur < 0.05f || cur > 100.0f) return;
        g_mrpRowPtr = row;
        g_origMrpRate = cur;
        g_mrpRateCaptured = true;
    }
    *(float*)(row + 0x28) = FfrsComputeScaledMrpRate(g_origMrpRate, mult);
}

static FfrsBattleUnitBaseline* FfrsGetOrRecordBattleBase(uint8_t* u) {
    if (!IsReadablePtr(u, 0x260)) return NULL;
    int32_t idx = *(int32_t*)(u + 0x0C);
    FfrsBattleUnitBaseline* b = NULL;
    for (int i = 0; i < g_btlBaseCount; i++) {
        if (g_btlBases[i].ptr == u) {
            if (g_btlBases[i].internalIndex == idx) return &g_btlBases[i];
            b = &g_btlBases[i];
            break;
        }
    }
    if (!b) {
        if (g_btlBaseCount >= 32) return NULL;
        b = &g_btlBases[g_btlBaseCount++];
    }
    b->ptr = u;
    b->internalIndex = idx;
    b->peakHp = *(int32_t*)(u + FFRS_BTL_OFF_CUR_HP);
    b->maxMp = *(int32_t*)(u + FFRS_BTL_OFF_MAX_MP);
    b->baseAtk = *(int32_t*)(u + FFRS_BTL_OFF_ATK);
    b->baseMag = *(int32_t*)(u + FFRS_BTL_OFF_MAG);
    b->baseExp = *(int32_t*)(u + FFRS_BTL_OFF_EXP);
    b->baseGil = *(int32_t*)(u + FFRS_BTL_OFF_GIL);
    b->baseDrop = *(int32_t*)(u + FFRS_BTL_OFF_DROP);
    return b;
}

static int FfrsRefreshBattleUnitsCache(bool force, bool activeFeatures) {
    uint32_t now = (uint32_t)GetTickCount();
    int alive = 0;
    for (int i = 0; i < g_cachedUnitsCount; i++) {
        if (UeIsObjLiveOfClass(g_cachedUnits[i], "CPP_BtlUnitParameter") && IsWritablePtr(g_cachedUnits[i], 0x260)) {
            g_cachedUnits[alive++] = g_cachedUnits[i];
        }
    }
    bool lostUnit = (alive < g_cachedUnitsCount);
    g_cachedUnitsCount = alive;
    if (lostUnit) {
        int keep = 0;
        for (int i = 0; i < g_btlBaseCount; i++) {
            if (UeIsObjLiveOfClass(g_btlBases[i].ptr, "CPP_BtlUnitParameter")) {
                g_btlBases[keep++] = g_btlBases[i];
            }
        }
        g_btlBaseCount = keep;
    }
    uint32_t ttl = activeFeatures ? 1000u : 2000u;
    if (force || lostUnit || FfrsIsCachedPtrExpired(now, g_cachedUnitsScanMs, ttl)) {
        g_cachedUnitsScanMs = now ? now : 1u;
        g_cachedUnitsCount = UeFindAllLiveObjects("CPP_BtlUnitParameter", g_cachedUnits, 32);
    }
    return g_cachedUnitsCount;
}

static bool FfrsHasPendingRestore(void) {
    return g_speedAppliedNonDefault || g_btlAppliedNonDefault || g_mrpRateCaptured;
}

static void FfrsApplyBattleLiveTick(bool includeHud, bool force) {
    bool battleActive = FfrsHasActiveBattleFeatures(&g_st);
    if (!includeHud && !battleActive && !g_btlAppliedNonDefault && !g_mrpRateCaptured && !force) {
        return;
    }

    int nUnits = FfrsRefreshBattleUnitsCache(force, battleActive);
    g_st.inBattle = (nUnits > 0);
    if (nUnits <= 0 || (!battleActive && !g_btlAppliedNonDefault)) {
        g_btlBaseCount = 0;
        if (!battleActive) g_btlAppliedNonDefault = false;
    }

    int32_t partyIds[FFRS_MAX_PARTY_HUD] = {0};
    int nParty = 0;
    bool needParty = includeHud || (g_st.inBattle && (g_st.fullLimitBurst || g_st.dmgMultIdx == 4 || g_btlAppliedNonDefault));
    if (needParty) {
        uint32_t now = (uint32_t)GetTickCount();
        if (includeHud || force || g_cachedPartyCount == 0 || FfrsIsCachedPtrExpired(now, g_cachedPartyScanMs, 1500u)) {
            FfrsCollectPartyUnitIds(partyIds, &nParty);
        } else {
            nParty = g_cachedPartyCount;
            for (int i = 0; i < nParty; i++) partyIds[i] = g_cachedPartyIds[i];
        }
        g_st.inWorld = (nParty > 0);
    }

    /* Populate live HUD from SaveDataParty + SaveDataUnit only when UI is open or user triggered action. */
    if (includeHud) {
        for (int i = 0; i < FFRS_MAX_PARTY_HUD; i++) {
            if (i < nParty) {
                int32_t uid = partyIds[i];
                int32_t hp = 0, mp = 0, mhp = 0, mmp = 0, lb = 0;
                FfrsCallBflInt1("CPP_BFL_SaveDataUnit", "GetSaveDataUnitHitPoint", uid, &hp);
                FfrsCallBflInt1("CPP_BFL_SaveDataUnit", "GetSaveDataUnitMagicPoint", uid, &mp);
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "GetBaseParameter", uid, 0, &mhp);
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "GetBaseParameter", uid, 1, &mmp);
                if (mhp < hp) mhp = hp;
                if (mhp <= 0) mhp = 100;
                if (mmp < mp) mmp = mp;

                FfrsUnitHud* h = &g_st.party[i];
                if (h->unitId != uid) h->level = 1;
                h->valid = true;
                h->unitId = uid;
                wcsncpy(h->name, FfrsNameByUnitId(uid, i, NeoruIsEn() != 0), 39);
                if (h->level <= 0) h->level = 1;
                h->hp = hp; h->maxHp = mhp;
                h->mp = mp; h->maxMp = mmp;
                h->lbPct = g_st.fullLimitBurst ? 200 : lb;
            } else {
                g_st.party[i].valid = false;
            }
        }
    }

    if (g_st.inBattle && (g_st.dmgMultIdx == 4 || g_st.fullLimitBurst || g_btlAppliedNonDefault)) {
        for (int i = 0; i < nParty; i++) {
            FfrsCallBflIntBool("CPP_BFL_Battle", "EnableMaxDamage", partyIds[i], (g_st.dmgMultIdx == 4) ? 1 : 0);
            if (g_st.fullLimitBurst) {
                FfrsCallBflInt2("CPP_BFL_Battle", "SetBattleUnitLimitBurstPoint", partyIds[i], 200, NULL);
            }
        }
    }

    /* Keep DifficultyTable MRPointRate (+0x28) synced through battle & post-battle result screen */
    if (g_st.expMrpMultIdx > 0 || g_mrpRateCaptured) {
        FfrsApplyDifficultyMrpRate(FfrsExpMultFloat(g_st.expMrpMultIdx));
    }

    if (nUnits <= 0 || (!battleActive && !g_btlAppliedNonDefault && !includeHud)) return;

    /* Live in-battle CPP_BtlUnitParameter enforcement (God Mode, Inf MP, Instant Stagger, Dmg/EXP/Gil/MRP/Drop) */
    int allyHudIdx = 0;
    for (int i = 0; i < nUnits; i++) {
        uint8_t* u = g_cachedUnits[i];
        if (!IsWritablePtr(u, 0x260)) continue;
        FfrsBattleUnitBaseline* b = FfrsGetOrRecordBattleBase(u);
        if (!b) continue;

        uint8_t rel = *(uint8_t*)(u + FFRS_BTL_OFF_RELATION);
        int32_t curHp = *(int32_t*)(u + FFRS_BTL_OFF_CUR_HP);
        int32_t curMp = *(int32_t*)(u + FFRS_BTL_OFF_CUR_MP);
        int32_t lv = *(int32_t*)(u + FFRS_BTL_OFF_LEVEL);

        if (rel == 1) { /* Ally */
            if (curHp > b->peakHp) b->peakHp = curHp;
            if (g_st.godMode && curHp > 0 && curHp < b->peakHp) {
                *(int32_t*)(u + FFRS_BTL_OFF_CUR_HP) = b->peakHp;
                curHp = b->peakHp;
            }
            if (g_st.infMp && b->maxMp > 0 && curMp < b->maxMp) {
                *(int32_t*)(u + FFRS_BTL_OFF_CUR_MP) = b->maxMp;
                curMp = b->maxMp;
            }
            if (g_st.dmgMultIdx >= 1 || g_btlAppliedNonDefault) {
                float dMult = (g_st.dmgMultIdx >= 1 && g_st.dmgMultIdx <= 3) ? FfrsDmgMultFloat(g_st.dmgMultIdx) : 1.0f;
                *(int32_t*)(u + FFRS_BTL_OFF_ATK) = (int32_t)((float)b->baseAtk * dMult + 0.5f);
                *(int32_t*)(u + FFRS_BTL_OFF_MAG) = (int32_t)((float)b->baseMag * dMult + 0.5f);
            }

            if (includeHud && allyHudIdx < FFRS_MAX_PARTY_HUD) {
                FfrsUnitHud* h = &g_st.party[allyHudIdx];
                h->valid = true;
                h->level = (lv > 0 && lv < 999) ? lv : h->level;
                h->hp = curHp;
                if (b->peakHp > h->maxHp) h->maxHp = b->peakHp;
                h->mp = curMp;
                h->maxMp = b->maxMp;
                h->lbPct = g_st.fullLimitBurst ? 200 : h->lbPct;
                allyHudIdx++;
            }
        } else if (rel == 2) { /* Enemy */
            if (g_st.instantStagger && curHp > 0) {
                int32_t curBrk = *(int32_t*)(u + FFRS_BTL_OFF_CUR_BREAK);
                if (curBrk > 1) *(int32_t*)(u + FFRS_BTL_OFF_CUR_BREAK) = 1;
            }
            if (g_st.expMrpMultIdx > 0 || g_st.gilMultIdx > 0 || g_st.dropSteal100 || g_btlAppliedNonDefault) {
                float eMult = FfrsExpMultFloat(g_st.expMrpMultIdx);
                float gMult = FfrsExpMultFloat(g_st.gilMultIdx);
                *(int32_t*)(u + FFRS_BTL_OFF_EXP) = (int32_t)((float)b->baseExp * eMult + 0.5f);
                *(int32_t*)(u + FFRS_BTL_OFF_GIL) = (int32_t)((float)b->baseGil * gMult + 0.5f);
                *(int32_t*)(u + FFRS_BTL_OFF_DROP) = g_st.dropSteal100 ? 100 : b->baseDrop;
            }
        }
    }
    g_btlAppliedNonDefault = battleActive;
}

static void FfrsMaybeDumpQaReflection(void) {
    if (g_st.qaDumped) return;
    wchar_t envBuf[16] = {0};
    if (GetEnvironmentVariableW(L"FFRS_QA_DUMP", envBuf, 16) > 0 && envBuf[0] == L'1') {
        FfrsInitPaths();
        UeDumpReflectionWithParams(g_dumpPath, kQaDumpClasses, FFRS_ARR_LEN(kQaDumpClasses));
        g_st.qaDumped = true;
    }
}

static void FfrsRefreshTelemetryGameThread(bool includeHud, bool force, bool forceSpeedReset) {
    if (includeHud) {
        int32_t gil = 0;
        if (FfrsCallBflNoArgs("CPP_BFL_SaveDataPlayer", "GetCurrentMoney", &gil)) {
            if (gil >= 0 && gil <= 999999999) g_st.gil = gil;
        }
    }
    FfrsApplyBattleLiveTick(includeHud, force);
    FfrsApplyWorldTimeDilation(forceSpeedReset);
}

static void FfrsOnGameThreadCmd(int cmdId, int arg) {
    if (!g_ue.ready && cmdId != FFRS_CMD_BACKUP_SAVE && cmdId != FFRS_CMD_RESTORE_SAVE) return;

    switch ((FfrsCmdId)cmdId) {
        case FFRS_CMD_REFRESH_TELEM:
            FfrsRefreshTelemetryGameThread(arg == 0, false, false);
            break;

        case FFRS_CMD_APPLY_ALL:
            FfrsRefreshTelemetryGameThread(true, true, false);
            break;

        case FFRS_CMD_PANIC_RESET: {
            FfrsResetAllFlags(&g_st);
            int32_t pids[FFRS_MAX_PARTY_HUD] = {0}; int np = 0;
            FfrsCollectPartyUnitIds(pids, &np);
            for (int i = 0; i < np; i++) FfrsCallBflIntBool("CPP_BFL_Battle", "EnableMaxDamage", pids[i], 0);
            FfrsApplyBattleLiveTick(true, true);
            FfrsApplyWorldTimeDilation(true);
            FfrsRestoreDifficultyMrpRate();
            g_btlBaseCount = 0;
            g_btlAppliedNonDefault = false;
            g_speedAppliedNonDefault = false;
            FfrsSetStatus(L"Все функции мода сброшены к штатным значениям.",
                          L"All mod toggles reset to vanilla defaults.");
            break;
        }

        case FFRS_CMD_ADD_GIL:
            if (FfrsCallBflIntBool("CPP_BFL_SaveDataPlayer", "AddCurrentMoney", arg, 0)) {
                FfrsRefreshTelemetryGameThread(true, false, false);
                FfrsSetStatus(L"Гил начислен на счёт отряда.", L"Gil added to party balance.");
            } else {
                FfrsSetStatus(L"Загрузите сохранение, чтобы начислить Гил.", L"Load a save first to add Gil.");
            }
            break;

        case FFRS_CMD_SET_GIL_MAX: {
            uint8_t buf[32] = {0};
            *(int32_t*)(buf + 0) = 9999999;
            buf[4] = 1; buf[5] = 0;
            if (FfrsCallBflRaw("CPP_BFL_SaveDataPlayer", "SetCurrentMoney", buf)) {
                FfrsRefreshTelemetryGameThread(true, false, false);
                FfrsSetStatus(L"Счёт отряда установлен на 9 999 999 Гил.", L"Party Gil set to 9,999,999.");
            }
            break;
        }

        case FFRS_CMD_HEAL_PARTY: {
            for (int i = 0; i < g_btlBaseCount; i++) {
                uint8_t* u = g_btlBases[i].ptr;
                if (UeIsObjLiveOfClass(u, "CPP_BtlUnitParameter") && IsWritablePtr(u, 0x260) &&
                    *(int32_t*)(u + 0x0C) == g_btlBases[i].internalIndex &&
                    *(uint8_t*)(u + FFRS_BTL_OFF_RELATION) == 1) {
                    if (g_btlBases[i].peakHp > 0) *(int32_t*)(u + FFRS_BTL_OFF_CUR_HP) = g_btlBases[i].peakHp;
                    if (g_btlBases[i].maxMp > 0) *(int32_t*)(u + FFRS_BTL_OFF_CUR_MP) = g_btlBases[i].maxMp;
                }
            }
            int32_t pids[FFRS_MAX_PARTY_HUD] = {0}; int np = 0;
            FfrsCollectPartyUnitIds(pids, &np);
            for (int i = 0; i < np; i++) {
                int32_t mhp = 0, mmp = 0;
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "GetBaseParameter", pids[i], 0, &mhp);
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "GetBaseParameter", pids[i], 1, &mmp);
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "SetSaveDataUnitHitPoint", pids[i], (mhp > 0 ? mhp : 9999), NULL);
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "SetSaveDataUnitMagicPoint", pids[i], (mmp > 0 ? mmp : 999), NULL);
            }
            FfrsRefreshTelemetryGameThread(true, false, false);
            FfrsSetStatus(L"HP и MP отряда восстановлены.", L"Party HP & MP restored.");
            break;
        }

        case FFRS_CMD_SPAWN_ITEM: {
            int32_t itemId = arg & 0xFFFFF;
            int32_t qty = (arg >> 20) & 0xFFF;
            if (qty <= 0) qty = 1;
            if (FfrsCallBflInt2("CPP_BFL_SaveDataInventory", "AddInventory", itemId, qty, NULL)) {
                FfrsSetStatus(L"Предмет выдан в инвентарь.", L"Item added to inventory.");
            } else {
                FfrsSetStatus(L"Не удалось выдать предмет (загрузите сейв).", L"Failed to spawn item (load a save).");
            }
            break;
        }

        case FFRS_CMD_UNLOCK_VISION: {
            bool ok = FfrsCallBflInt2("CPP_BFL_SaveDataInventory", "AddInventory", arg, 1, NULL);
            FfrsCallBflInt2("CPP_BFL_Vision", "SetAwakeningMasteryPoint", arg, 1000, NULL);
            if (ok) FfrsSetStatus(L"Видение добавлено в коллекцию.", L"Vision unlocked.");
            else FfrsSetStatus(L"Загрузите сейв для открытия Видения.", L"Load a save to unlock Visions.");
            break;
        }

        case FFRS_CMD_UNLOCK_ALL_VISIONS: {
            int okCnt = 0;
            for (int i = 0; i < FFRS_VISION_COUNT; i++) {
                if (FfrsCallBflInt2("CPP_BFL_SaveDataInventory", "AddInventory", kFfrsVisions[i].id, 1, NULL)) okCnt++;
            }
            FfrsSetStatus(okCnt > 0 ? L"Все 26 Видений добавлены в коллекцию." : L"Загрузите сохранение в игре.",
                          okCnt > 0 ? L"All 26 Visions unlocked." : L"Load a save in-game first.");
            break;
        }

        case FFRS_CMD_ADD_VISION_MRP: {
            int32_t pids[FFRS_MAX_PARTY_HUD] = {0}; int np = 0;
            FfrsCollectPartyUnitIds(pids, &np);
            for (int u = 0; u < np; u++) {
                for (int i = 0; i < FFRS_VISION_COUNT; i++) {
                    FfrsCallBflInt3("CPP_BFL_Vision", "SetSynchroMasteryPoint", kFfrsVisions[i].id, pids[u], arg, NULL);
                }
            }
            FfrsSetStatus(L"Очки мастерства Видений (MRP) начислены.", L"Vision Mastery Points (MRP) granted.");
            break;
        }

        case FFRS_CMD_AWAKEN_VISIONS: {
            for (int i = 0; i < FFRS_VISION_COUNT; i++) {
                FfrsCallBflInt2("CPP_BFL_Vision", "SetAwakeningMasteryPoint", kFfrsVisions[i].id, 99999, NULL);
            }
            FfrsSetStatus(L"Пробуждение открытых Видений повышено.", L"Unlocked Visions awakened.");
            break;
        }

        case FFRS_CMD_ADD_EXP: {
            int32_t pids[FFRS_MAX_PARTY_HUD] = {0}; int np = 0;
            FfrsCollectPartyUnitIds(pids, &np);
            for (int i = 0; i < np; i++) {
                if (arg >= 0 && arg < np && i != arg) continue;
                int32_t curExp = 0;
                FfrsCallBflInt1("CPP_BFL_SaveDataUnit", "GetSaveDataUnitExperience", pids[i], &curExp);
                FfrsCallBflInt2("CPP_BFL_SaveDataUnit", "SetSaveDataUnitExperience", pids[i], curExp + 50000, NULL);
            }
            FfrsRefreshTelemetryGameThread(true, false, false);
            FfrsSetStatus(L"Опыт (+50 000) начислен.", L"+50,000 EXP granted.");
            break;
        }

        case FFRS_CMD_BOOST_STATS: {
            int32_t pids[FFRS_MAX_PARTY_HUD] = {0}; int np = 0;
            FfrsCollectPartyUnitIds(pids, &np);
            for (int i = 0; i < np; i++) {
                if (arg >= 0 && arg < np && i != arg) continue;
                for (int pt = 2; pt <= 6; pt++) {
                    FfrsCallBflInt3("CPP_BFL_SaveDataUnit", "AddBaseParameter", pids[i], pt, 25, NULL);
                }
            }
            FfrsSetStatus(L"Базовые параметры усилены (+25).", L"Base parameters boosted (+25).");
            break;
        }

        case FFRS_CMD_BOOST_HP: {
            int32_t pids[FFRS_MAX_PARTY_HUD] = {0}; int np = 0;
            FfrsCollectPartyUnitIds(pids, &np);
            for (int i = 0; i < np; i++) {
                if (arg >= 0 && arg < np && i != arg) continue;
                FfrsCallBflInt3("CPP_BFL_SaveDataUnit", "AddBaseParameter", pids[i], 0, 500, NULL);
            }
            FfrsRefreshTelemetryGameThread(true, false, false);
            FfrsSetStatus(L"Макс. HP усилен (+500 HP).", L"Max HP boosted (+500 HP).");
            break;
        }

        case FFRS_CMD_ANALYZE_ALL:
            for (int s = 1; s <= 400; s++) FfrsCallBflIntBool("CPP_BFL_SaveDataUnit", "SetAnalyze", s, 1);
            FfrsSetStatus(L"Сведения анализа бестиария обновлены.", L"Bestiary Libra data updated.");
            break;

        case FFRS_CMD_WIN_BATTLE:
            if (g_st.inBattle) {
                uint8_t dummy[16] = {0};
                FfrsCallBflRaw("CPP_BFL_Battle", "EndBattle", dummy);
                FfrsSetStatus(L"Победа в бою активирована.", L"Instant battle victory triggered.");
            } else {
                FfrsSetStatus(L"Сейчас вы не находитесь в бою.", L"Not currently in battle.");
            }
            break;

        case FFRS_CMD_UNLOCK_DLC:
            for (int d = 0; d < 8; d++) {
                FfrsCallBflIntBool("CPP_BFL_SaveDataDLC", "SetDLCSaveDataState", d, 1);
            }
            FfrsSetStatus(L"Бонусные DLC-награды разблокированы.", L"Bonus DLC rewards unlocked.");
            break;

        case FFRS_CMD_STARTER_KIT: {
            static const int32_t kKit[] = { 1, 2, 3, 4, 8, 14, 22, 23, 500 };
            for (int i = 0; i < FFRS_ARR_LEN(kKit); i++) {
                FfrsCallBflInt2("CPP_BFL_SaveDataInventory", "AddInventory", kKit[i], 20, NULL);
            }
            FfrsSetStatus(L"Стартовый набор расходников (x20) выдан.", L"Starter consumable kit (x20) added.");
            break;
        }

        case FFRS_CMD_MAGICITE_PACK: {
            for (int i = 0; i < FFRS_ITEM_COUNT; i++) {
                if (strstr(kFfrsItems[i].en, "Magicite") != NULL) {
                    FfrsCallBflInt2("CPP_BFL_SaveDataInventory", "AddInventory", kFfrsItems[i].id, 50, NULL);
                }
            }
            FfrsSetStatus(L"Набор Магицита (x50) выдан.", L"Magicite pack (x50) added.");
            break;
        }

        case FFRS_CMD_BACKUP_SAVE:
            FfrsBackupSavesNow();
            break;

        case FFRS_CMD_RESTORE_SAVE:
            FfrsRestoreLatestBackup();
            break;

        default:
            break;
    }
}

static void FfrsOnInit(void) {
    FfrsLoadIni();
    FfrsScanBackups();
}

static void FfrsOnUeReady(void) {
    FfrsMaybeDumpQaReflection();
}

static void FfrsOnPeriodicTick(bool viewOpen) {
    bool hasActive = FfrsHasActiveContinuousFeatures(&g_st);
    bool hasPendingRestore = FfrsHasPendingRestore();
    uint32_t interval = FfrsPeriodicIntervalMs(viewOpen, hasActive, hasPendingRestore, g_st.inBattle);
    uint32_t now = (uint32_t)GetTickCount();
    if (!FfrsShouldRunTimerWork(now, g_lastPeriodicDispatchMs, interval)) return;
    g_lastPeriodicDispatchMs = now ? now : 1u;
    FfrsDispatchGameThread(FFRS_CMD_REFRESH_TELEM, viewOpen ? 0 : 1);
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_selfMod = hinst;
        DisableThreadLibraryCalls(hinst);
        FfrsStartRuntime();
    } else if (reason == DLL_PROCESS_DETACH) {
        FfrsRestoreDifficultyMrpRate();
        FfrsUiDetachOnProcessExit();
    }
    return TRUE;
}
