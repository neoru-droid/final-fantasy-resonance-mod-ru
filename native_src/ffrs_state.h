#ifndef FFRS_STATE_H
#define FFRS_STATE_H

#include <stdint.h>
#include <stdbool.h>
#include <wchar.h>
#include <string.h>
#include <ctype.h>
#include "ffrs_catalog.h"

#define FFRS_MOD_VERSION_W L"1.0.2"
#define FFRS_MAX_PARTY_HUD 4
#define FFRS_MAX_SPAWNER_ROWS 7

typedef enum FfrsViewMode {
    FFRS_VIEW_CLOSED = 0,
    FFRS_VIEW_TABLET = 1, /* F1: Full Crystal Tablet */
    FFRS_VIEW_DOCK   = 2  /* F2: Compact Right-Edge Battle Dock */
} FfrsViewMode;

typedef enum FfrsTabId {
    FFRS_TAB_BATTLE  = 0,
    FFRS_TAB_PARTY   = 1,
    FFRS_TAB_SPAWNER = 2,
    FFRS_TAB_WORLD   = 3,
    FFRS_TAB_ABOUT   = 4,
    FFRS_TAB_COUNT   = 5
} FfrsTabId;

typedef enum FfrsCmdId {
    FFRS_CMD_NONE = 0,
    FFRS_CMD_APPLY_ALL = 1,
    FFRS_CMD_ADD_GIL = 2,          /* arg = amount */
    FFRS_CMD_SET_GIL_MAX = 3,
    FFRS_CMD_HEAL_PARTY = 4,
    FFRS_CMD_UNLOCK_ALL_VISIONS = 5,
    FFRS_CMD_SPAWN_ITEM = 6,       /* arg = (count << 20) | (itemId & 0xFFFFF) */
    FFRS_CMD_UNLOCK_VISION = 7,    /* arg = visionId */
    FFRS_CMD_ADD_EXP = 8,          /* arg = unitIdx (-1 = all) */
    FFRS_CMD_BOOST_STATS = 9,      /* arg = unitIdx (-1 = all) */
    FFRS_CMD_BOOST_HP = 10,        /* arg = unitIdx (-1 = all) */
    FFRS_CMD_ADD_VISION_MRP = 11,  /* arg = mrp amount */
    FFRS_CMD_AWAKEN_VISIONS = 12,
    FFRS_CMD_ANALYZE_ALL = 13,
    FFRS_CMD_WIN_BATTLE = 14,
    FFRS_CMD_UNLOCK_DLC = 15,
    FFRS_CMD_STARTER_KIT = 16,
    FFRS_CMD_MAGICITE_PACK = 17,
    FFRS_CMD_BACKUP_SAVE = 18,
    FFRS_CMD_RESTORE_SAVE = 19,
    FFRS_CMD_REFRESH_TELEM = 20,
    FFRS_CMD_PANIC_RESET = 21
} FfrsCmdId;

typedef struct FfrsUnitHud {
    bool valid;
    int32_t unitId;
    wchar_t name[40];
    int32_t level;
    int32_t hp;
    int32_t maxHp;
    int32_t mp;
    int32_t maxMp;
    int32_t lbPct; /* 0..200 */
} FfrsUnitHud;

typedef struct FfrsModState {
    /* Battle / Resonance seals (8 resonator spokes) */
    bool godMode;          /* Alt+1 */
    bool infMp;            /* Alt+2 */
    bool instantStagger;   /* Alt+3 */
    bool fullLimitBurst;   /* Alt+4 */
    int  dmgMultIdx;       /* Alt+5: 0=x1.0, 1=x2.0, 2=x4.0, 3=x8.0, 4=Max */
    int  expMrpMultIdx;    /* Alt+6: 0=x1.0, 1=x2.0, 2=x5.0, 3=x10.0 */
    bool dropSteal100;     /* Alt+7 */
    int  speedIdx;         /* Alt+8: 0=x1.0, 1=x1.5, 2=x2.0, 3=x3.0 */

    /* World & quality-of-life toggles */
    bool noEncounters;
    int  gilMultIdx;       /* 0=x1.0, 1=x2.0, 2=x5.0, 3=x10.0 */
    bool unlockBattleSpeed;
    bool autosaveIni;      /* opt-in, default false */

    /* Party sculptor selection */
    int  selectedUnitIdx;  /* 0..6 = Rain..Sakura, 7 = All */

    /* Spawner state */
    int  spawnerCat;       /* 0=All, 1=Visions, 2=Consumables, 3=Equipment, 4=Artifacts, 5=Valuables */
    int  spawnerScroll;
    wchar_t searchQuery[48];

    /* Live telemetry */
    bool ueReady;
    bool inBattle;
    bool inWorld;
    int32_t gil;
    int32_t backupCount;
    wchar_t lastBackupLabel[48];
    FfrsUnitHud party[FFRS_MAX_PARTY_HUD];

    /* Reflection diagnostic flag */
    bool qaDumped;
} FfrsModState;

typedef struct FfrsSpawnerRow {
    bool isVision;
    int32_t id;
    int32_t cat;
    const char* en;
    const wchar_t* ru;
} FfrsSpawnerRow;

static inline bool FfrsHasActiveBattleFeatures(const FfrsModState* st) {
    if (!st) return false;
    return st->godMode || st->infMp || st->instantStagger || st->fullLimitBurst ||
           st->dmgMultIdx > 0 || st->expMrpMultIdx > 0 || st->dropSteal100 || st->gilMultIdx > 0;
}

static inline bool FfrsHasActiveContinuousFeatures(const FfrsModState* st) {
    if (!st) return false;
    return FfrsHasActiveBattleFeatures(st) || st->speedIdx > 0;
}

static inline bool FfrsNeedsPeriodicGameThreadWork(const FfrsModState* st, bool viewOpen, bool hasPendingRestore) {
    return viewOpen || hasPendingRestore || FfrsHasActiveContinuousFeatures(st);
}

static inline int FfrsCountActiveSeals(const FfrsModState* st) {
    if (!st) return 0;
    int c = 0;
    if (st->godMode) c++;
    if (st->infMp) c++;
    if (st->instantStagger) c++;
    if (st->fullLimitBurst) c++;
    if (st->dmgMultIdx > 0) c++;
    if (st->expMrpMultIdx > 0) c++;
    if (st->dropSteal100) c++;
    if (st->noEncounters || st->speedIdx > 0 || st->gilMultIdx > 0) c++;
    return c;
}

static inline wchar_t FfrsLowerCharW(wchar_t ch) {
    if (ch >= L'A' && ch <= L'Z') return (wchar_t)(ch + 32);
    if (ch >= 0x0410 && ch <= 0x042F) return (wchar_t)(ch + 32); /* А-Я -> а-я */
    if (ch == 0x0401) return 0x0451; /* Ё -> ё */
    return ch;
}

static inline bool FfrsContainsIcaseW(const wchar_t* hay, const wchar_t* needle) {
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    size_t nlen = wcslen(needle);
    for (size_t i = 0; hay[i] != 0; i++) {
        size_t j = 0;
        while (j < nlen && hay[i + j] != 0 &&
               FfrsLowerCharW(hay[i + j]) == FfrsLowerCharW(needle[j])) {
            j++;
        }
        if (j == nlen) return true;
    }
    return false;
}

static inline bool FfrsContainsIcaseAsciiW(const char* hayAscii, const wchar_t* needle) {
    if (!needle || !needle[0]) return true;
    if (!hayAscii || !hayAscii[0]) return false;
    size_t nlen = wcslen(needle);
    for (size_t i = 0; hayAscii[i] != 0; i++) {
        size_t j = 0;
        while (j < nlen && hayAscii[i + j] != 0) {
            wchar_t hc = FfrsLowerCharW((wchar_t)(unsigned char)hayAscii[i + j]);
            wchar_t nc = FfrsLowerCharW(needle[j]);
            if (hc != nc) break;
            j++;
        }
        if (j == nlen) return true;
    }
    return false;
}

static inline bool FfrsMatchSpawnerQuery(const char* en, const wchar_t* ru, const wchar_t* query) {
    if (!query || !query[0]) return true;
    return FfrsContainsIcaseW(ru, query) || FfrsContainsIcaseAsciiW(en, query);
}

static inline int FfrsBuildSpawnerList(
    int cat,
    const wchar_t* query,
    FfrsSpawnerRow* outRows,
    int maxOut
) {
    int count = 0;
    if (!outRows || maxOut <= 0) return 0;

    if (cat == 0 || cat == 1) {
        for (int i = 0; i < FFRS_VISION_COUNT && count < maxOut; i++) {
            if (FfrsMatchSpawnerQuery(kFfrsVisions[i].en, kFfrsVisions[i].ru, query)) {
                outRows[count].isVision = true;
                outRows[count].id = kFfrsVisions[i].id;
                outRows[count].cat = 1;
                outRows[count].en = kFfrsVisions[i].en;
                outRows[count].ru = kFfrsVisions[i].ru;
                count++;
            }
        }
    }
    if (cat != 1) {
        int wantItemCat = (cat == 0) ? 0 : (cat - 1); /* 2->1(Cons), 3->2(Equip), 4->3(Art), 5->4(Val) */
        for (int i = 0; i < FFRS_ITEM_COUNT && count < maxOut; i++) {
            if (wantItemCat != 0 && kFfrsItems[i].cat != wantItemCat) continue;
            if (FfrsMatchSpawnerQuery(kFfrsItems[i].en, kFfrsItems[i].ru, query)) {
                outRows[count].isVision = false;
                outRows[count].id = kFfrsItems[i].id;
                outRows[count].cat = kFfrsItems[i].cat;
                outRows[count].en = kFfrsItems[i].en;
                outRows[count].ru = kFfrsItems[i].ru;
                count++;
            }
        }
    }
    return count;
}

static inline const wchar_t* FfrsDmgMultLabel(int idx, bool isEn) {
    static const wchar_t* kRu[5] = { L"x1.0", L"x2.0", L"x4.0", L"x8.0", L"Макс" };
    static const wchar_t* kEn[5] = { L"x1.0", L"x2.0", L"x4.0", L"x8.0", L"Max" };
    int i = (idx >= 0 && idx < 5) ? idx : 0;
    return isEn ? kEn[i] : kRu[i];
}

static inline const wchar_t* FfrsExpMultLabel(int idx) {
    static const wchar_t* kL[4] = { L"x1.0", L"x2.0", L"x5.0", L"x10.0" };
    return kL[(idx >= 0 && idx < 4) ? idx : 0];
}

static inline const wchar_t* FfrsSpeedLabel(int idx) {
    static const wchar_t* kL[4] = { L"x1.0", L"x1.5", L"x2.0", L"x3.0" };
    return kL[(idx >= 0 && idx < 4) ? idx : 0];
}

static inline float FfrsSpeedFloat(int idx) {
    static const float kV[4] = { 1.0f, 1.5f, 2.0f, 3.0f };
    return kV[(idx >= 0 && idx < 4) ? idx : 0];
}

static inline float FfrsExpMultFloat(int idx) {
    static const float kV[4] = { 1.0f, 2.0f, 5.0f, 10.0f };
    return kV[(idx >= 0 && idx < 4) ? idx : 0];
}

static inline float FfrsComputeScaledMrpRate(float baseRate, float mult) {
    if (baseRate < 0.05f || baseRate > 100.0f) baseRate = 1.0f;
    if (mult <= 1.0f) return baseRate;
    float scaled = baseRate * mult;
    if (scaled < 0.05f) scaled = 0.05f;
    if (scaled > 100.0f) scaled = 100.0f;
    return scaled;
}

static inline float FfrsDmgMultFloat(int idx) {
    static const float kV[5] = { 1.0f, 2.0f, 4.0f, 8.0f, 99.0f };
    return kV[(idx >= 0 && idx < 5) ? idx : 0];
}

static inline const wchar_t* FfrsUnitDisplayName(int idx, bool isEn) {
    static const wchar_t* kRu[8] = {
        L"Рейн", L"Лассвелл", L"Фина", L"Лид",
        L"Николь", L"Джейк", L"Сакура", L"Весь отряд"
    };
    static const wchar_t* kEn[8] = {
        L"Rain", L"Lasswell", L"Fina", L"Lid",
        L"Nichol", L"Jake", L"Sakura", L"Whole Party"
    };
    int i = (idx >= 0 && idx < 8) ? idx : 0;
    return isEn ? kEn[i] : kRu[i];
}

static inline void FfrsResetAllFlags(FfrsModState* st) {
    if (!st) return;
    st->godMode = false;
    st->infMp = false;
    st->instantStagger = false;
    st->fullLimitBurst = false;
    st->dmgMultIdx = 0;
    st->expMrpMultIdx = 0;
    st->dropSteal100 = false;
    st->speedIdx = 0;
    st->noEncounters = false;
    st->gilMultIdx = 0;
    st->unlockBattleSpeed = false;
}

#endif /* FFRS_STATE_H */
