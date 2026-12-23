#ifndef FFRS_RUNTIME_GUARDS_H
#define FFRS_RUNTIME_GUARDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Pure, Win32-free UE5 safety guards, scheduling, and save-batch checks. */

#define FFRS_UE_RF_BEGIN_DESTROYED   0x00008000u
#define FFRS_UE_RF_FINISH_DESTROYED  0x00010000u
#define FFRS_UE_RF_DESTROY_MASK      (FFRS_UE_RF_BEGIN_DESTROYED | FFRS_UE_RF_FINISH_DESTROYED)
#define FFRS_UE_NAMEPOOL_BLOCK_BYTES 0x20000u

typedef enum FfrsCopyBatchStatus {
    FFRS_COPY_NONE = 0,
    FFRS_COPY_OK = 1,
    FFRS_COPY_PARTIAL = 2,
    FFRS_COPY_FAILED = 3
} FfrsCopyBatchStatus;

static inline bool FfrsUeObjectFlagsLive(uint32_t objFlags) {
    return (objFlags & FFRS_UE_RF_DESTROY_MASK) == 0u;
}

static inline bool FfrsUePtrInCodeSection(const void* fnPtr, const uint8_t* codeBase, size_t codeSize) {
    if (!fnPtr || !codeBase || codeSize == 0u) return false;
    uintptr_t addr = (uintptr_t)fnPtr;
    uintptr_t base = (uintptr_t)codeBase;
    uintptr_t end = base + codeSize;
    if (end < base) return false;
    return addr >= base && addr < end;
}

static inline bool FfrsUeNamePoolBoundsOk(uint32_t block, uint32_t offset, uint32_t byteLen) {
    if (block >= 8192u || byteLen == 0u || byteLen > 400u) return false;
    if (offset > FFRS_UE_NAMEPOOL_BLOCK_BYTES - 4u) return false;
    return (FFRS_UE_NAMEPOOL_BLOCK_BYTES - offset - 2u) >= byteLen;
}

static inline bool FfrsUeRegionCovers(uintptr_t base, uintptr_t end, const void* p, size_t sz) {
    uintptr_t a = (uintptr_t)p;
    if (!p || base == 0u || end <= base || a < base || a >= end) return false;
    return sz <= (end - a);
}

static inline bool FfrsUeMatchesProcessEventFunctionFlags(uint32_t imm32) {
    return imm32 == 0x00000400u ||
           imm32 == 0x00000402u ||
           imm32 == 0x00000410u ||
           imm32 == 0x00000412u;
}

static inline bool FfrsUeBodyMatchesProcessEvent(const uint8_t* fn, size_t availLen) {
    if (!fn || availLen < 224u) return false;
    if (!(fn[0] == 0x40 && fn[1] == 0x55 && fn[2] == 0x56 && fn[3] == 0x57)) return false;
    for (size_t k = 0; k + 4u <= 224u; k++) {
        uint32_t imm = (uint32_t)fn[k]
                     | ((uint32_t)fn[k + 1] << 8)
                     | ((uint32_t)fn[k + 2] << 16)
                     | ((uint32_t)fn[k + 3] << 24);
        if (FfrsUeMatchesProcessEventFunctionFlags(imm)) {
            return true;
        }
    }
    return false;
}

static inline FfrsCopyBatchStatus FfrsEvaluateCopyBatch(int attempted, int succeeded) {
    if (attempted <= 0) return FFRS_COPY_NONE;
    if (succeeded <= 0) return FFRS_COPY_FAILED;
    if (succeeded == attempted) return FFRS_COPY_OK;
    return FFRS_COPY_PARTIAL;
}

static inline bool FfrsCopyBatchSucceeded(int attempted, int succeeded) {
    return FfrsEvaluateCopyBatch(attempted, succeeded) == FFRS_COPY_OK;
}

static inline uint32_t FfrsUeInitBackoffMs(int failedAttempts) {
    static const uint32_t kSteps[5] = { 2500u, 5000u, 10000u, 15000u, 30000u };
    if (failedAttempts <= 0) return kSteps[0];
    if (failedAttempts >= 4) return kSteps[4];
    return kSteps[failedAttempts];
}

static inline bool FfrsShouldAttemptUeInit(bool ueReady, uint32_t nowMs, uint32_t lastAttemptMs, uint32_t backoffMs) {
    if (ueReady) return false;
    if (lastAttemptMs == 0u) return true;
    return (uint32_t)(nowMs - lastAttemptMs) >= backoffMs;
}

static inline uint32_t FfrsPeriodicIntervalMs(
    bool viewOpen,
    bool hasActiveFeatures,
    bool hasPendingRestore,
    bool inBattle
) {
    if (hasPendingRestore) return 500u;
    if (hasActiveFeatures) return inBattle ? 500u : 1200u;
    if (viewOpen) return 1500u;
    return 0u;
}

static inline bool FfrsShouldRunTimerWork(uint32_t nowMs, uint32_t lastRunMs, uint32_t intervalMs) {
    if (intervalMs == 0u) return false;
    if (lastRunMs == 0u) return true;
    return (uint32_t)(nowMs - lastRunMs) >= intervalMs;
}

static inline bool FfrsIsCachedPtrExpired(uint32_t nowMs, uint32_t lastScanMs, uint32_t ttlMs) {
    if (lastScanMs == 0u) return true;
    return (uint32_t)(nowMs - lastScanMs) >= ttlMs;
}

#endif /* FFRS_RUNTIME_GUARDS_H */
