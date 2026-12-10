#ifndef NEORU_WOW_FX_H
#define NEORU_WOW_FX_H

/*
 * neoru_wow_fx.h - Single-header C++17 animation, shell cache, physical widget,
 * particle pool, and performance telemetry companion for neoru_gdiplus_ui.h.
 *
 * Design guarantees:
 * - Portable pure-C++17 math, spring, reveal, particle pool, and telemetry primitives
 *   compile without Windows headers when _WIN32 is not defined.
 * - TLS-free (zero __emutls_get_address symbols under MinGW).
 * - Zero heap allocations in per-frame tick and render paths.
 * - Strict RAII cleanup on every GDI/GDI+ handle (0 GDI/GDI+ handle leak).
 * - Calls only flat GDI+ APIs declared on NeoruGp in neoru_gdiplus_ui.h.
 */

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

#ifdef _WIN32
#include "neoru_gdiplus_ui.h"
#ifndef GR_GDIOBJECTS
#define GR_GDIOBJECTS 0u
#endif
#endif

namespace neoru_wow {

namespace detail {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kMaxStepDtSec = 0.05f;
constexpr float kSpringMaxSubstepSec = 0.01f;

inline bool IsFiniteCoord(float v) noexcept {
    return std::isfinite(v);
}

inline bool IsValidMin(float v, float min_exclusive) noexcept {
    return std::isfinite(v) && v > min_exclusive;
}

inline bool IsValidAtLeast(float v, float min_inclusive) noexcept {
    return std::isfinite(v) && v >= min_inclusive;
}

inline float ClampF(float v, float lo, float hi) noexcept {
    if (std::isnan(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline float LerpF(float a, float b, float t) noexcept {
    return a + (b - a) * t;
}

inline float EaseOutCubic(float t) noexcept {
    const float u = 1.0f - ClampF(t, 0.0f, 1.0f);
    return 1.0f - (u * u * u);
}

inline uint32_t ScaleArgbAlpha(uint32_t argb, float alpha_mul) noexcept {
    const float clamped = ClampF(alpha_mul, 0.0f, 1.0f);
    const uint32_t base_a = (argb >> 24) & 0xFFu;
    const uint32_t scaled_a = static_cast<uint32_t>(static_cast<float>(base_a) * clamped + 0.5f);
    const uint32_t out_a = (scaled_a > 255u) ? 255u : scaled_a;
    return (out_a << 24) | (argb & 0x00FFFFFFu);
}

inline bool AppendChar(char* out, size_t cap, size_t& pos, char ch) noexcept {
    if (pos + 1u >= cap) {
        return false;
    }
    out[pos++] = ch;
    return true;
}

inline bool AppendLiteral(char* out, size_t cap, size_t& pos, const char* s) noexcept {
    if (s == nullptr) {
        return false;
    }
    while (*s != '\0') {
        if (!AppendChar(out, cap, pos, *s++)) {
            return false;
        }
    }
    return true;
}

inline bool AppendUint64(char* out, size_t cap, size_t& pos, uint64_t val) noexcept {
    char digits[24];
    size_t count = 0u;
    do {
        digits[count++] = static_cast<char>('0' + (val % 10u));
        val /= 10u;
    } while (val != 0u && count < sizeof(digits));

    while (count > 0u) {
        if (!AppendChar(out, cap, pos, digits[--count])) {
            return false;
        }
    }
    return true;
}

inline bool AppendDoubleFixed3(char* out, size_t cap, size_t& pos, double val) noexcept {
    if (!std::isfinite(val)) {
        val = 0.0;
    }
    constexpr double kMaxMag = 1.0e15;
    if (val > kMaxMag) val = kMaxMag;
    if (val < -kMaxMag) val = -kMaxMag;

    const bool negative = val < 0.0;
    const double mag = negative ? -val : val;
    const uint64_t scaled = static_cast<uint64_t>(mag * 1000.0 + 0.5);
    if (negative && scaled != 0u) {
        if (!AppendChar(out, cap, pos, '-')) {
            return false;
        }
    }
    const uint64_t whole = scaled / 1000u;
    const uint64_t frac = scaled % 1000u;
    if (!AppendUint64(out, cap, pos, whole)) return false;
    if (!AppendChar(out, cap, pos, '.')) return false;
    if (!AppendChar(out, cap, pos, static_cast<char>('0' + ((frac / 100u) % 10u)))) return false;
    if (!AppendChar(out, cap, pos, static_cast<char>('0' + ((frac / 10u) % 10u)))) return false;
    return AppendChar(out, cap, pos, static_cast<char>('0' + (frac % 10u)));
}

inline bool AppendJsonDoubleField(
    char* out,
    size_t cap,
    size_t& pos,
    const char* key,
    double val,
    bool trailing_comma
) noexcept {
    if (!AppendChar(out, cap, pos, '"')) return false;
    if (!AppendLiteral(out, cap, pos, key)) return false;
    if (!AppendLiteral(out, cap, pos, "\":")) return false;
    if (!AppendDoubleFixed3(out, cap, pos, val)) return false;
    return trailing_comma ? AppendChar(out, cap, pos, ',') : true;
}

inline bool AppendJsonUintField(
    char* out,
    size_t cap,
    size_t& pos,
    const char* key,
    uint64_t val,
    bool trailing_comma
) noexcept {
    if (!AppendChar(out, cap, pos, '"')) return false;
    if (!AppendLiteral(out, cap, pos, key)) return false;
    if (!AppendLiteral(out, cap, pos, "\":")) return false;
    if (!AppendUint64(out, cap, pos, val)) return false;
    return trailing_comma ? AppendChar(out, cap, pos, ',') : true;
}

}  // namespace detail

/* -------------------------------------------------------------------------- */
/* 1. Critically-damped spring animation with automatic sleep                 */
/* -------------------------------------------------------------------------- */

struct NeoruSpring {
    float value = 0.0f;
    float velocity = 0.0f;
    float target = 0.0f;
    float stiffness = 260.0f;
    float damping = 24.0f;
    float epsilon = 0.001f;
    bool sleeping = true;

    void Reset(float initial_value = 0.0f) noexcept {
        const float safe_val = std::isfinite(initial_value) ? initial_value : 0.0f;
        value = safe_val;
        target = safe_val;
        velocity = 0.0f;
        sleeping = true;
    }

    void SetTarget(float new_target) noexcept {
        if (!std::isfinite(new_target)) {
            return;
        }
        target = new_target;
        const float eps = (epsilon > 0.0f) ? epsilon : 0.001f;
        if (std::fabs(target - value) > eps || std::fabs(velocity) > eps) {
            sleeping = false;
        } else {
            value = target;
            velocity = 0.0f;
            sleeping = true;
        }
    }

    bool Step(float dt_sec) noexcept {
        if (sleeping || !std::isfinite(dt_sec) || dt_sec <= 0.0f) {
            return false;
        }
        const float dt = detail::ClampF(dt_sec, 0.0f, detail::kMaxStepDtSec);
        const float k = (stiffness > 0.0f && std::isfinite(stiffness)) ? stiffness : 260.0f;
        const float c = (damping > 0.0f && std::isfinite(damping)) ? damping : 24.0f;

        int substeps = static_cast<int>(dt / detail::kSpringMaxSubstepSec) + 1;
        if (substeps < 1) substeps = 1;
        if (substeps > 8) substeps = 8;
        const float sub_dt = dt / static_cast<float>(substeps);

        for (int i = 0; i < substeps; ++i) {
            const float accel = k * (target - value) - c * velocity;
            velocity += accel * sub_dt;
            value += velocity * sub_dt;
        }

        const float eps = (epsilon > 0.0f) ? epsilon : 0.001f;
        if (!std::isfinite(value) || !std::isfinite(velocity) ||
            (std::fabs(target - value) <= eps && std::fabs(velocity) <= eps)) {
            value = target;
            velocity = 0.0f;
            sleeping = true;
        }
        return true;
    }

    bool NeedsRepaint() const noexcept { return !sleeping; }
    bool IsSleeping() const noexcept { return sleeping; }
};

/* -------------------------------------------------------------------------- */
/* 2. Reveal animation (default 210 ms cubic ease-out, auto-idle)             */
/* -------------------------------------------------------------------------- */

struct NeoruRevealAnim {
    static constexpr float kDefaultDurationSec = 0.21f;
    static constexpr float kMinDurationSec = 0.05f;
    static constexpr float kMaxDurationSec = 1.0f;

    float progress = 0.0f;
    float duration_sec = kDefaultDurationSec;
    bool target_open = false;
    bool idle = true;

    void SetDuration(float sec) noexcept {
        if (!detail::IsFiniteCoord(sec)) {
            if (!detail::IsValidAtLeast(duration_sec, kMinDurationSec) || duration_sec > kMaxDurationSec) {
                duration_sec = kDefaultDurationSec;
            }
            return;
        }
        duration_sec = detail::ClampF(sec, kMinDurationSec, kMaxDurationSec);
    }

    void SetOpen(bool open) noexcept {
        target_open = open;
        const float goal = open ? 1.0f : 0.0f;
        if (std::fabs(progress - goal) <= 1e-5f) {
            progress = goal;
            idle = true;
        } else {
            idle = false;
        }
    }

    void Snap(bool open) noexcept {
        target_open = open;
        progress = open ? 1.0f : 0.0f;
        idle = true;
    }

    bool Step(float dt_sec) noexcept {
        if (idle || !std::isfinite(dt_sec) || dt_sec <= 0.0f) {
            return false;
        }
        const float dt = detail::ClampF(dt_sec, 0.0f, detail::kMaxStepDtSec);
        const float dur = std::isfinite(duration_sec)
            ? detail::ClampF(duration_sec, kMinDurationSec, kMaxDurationSec)
            : kDefaultDurationSec;
        const float delta = dt / dur;

        if (target_open) {
            progress += delta;
            if (progress >= 1.0f) {
                progress = 1.0f;
                idle = true;
            }
        } else {
            progress -= delta;
            if (progress <= 0.0f) {
                progress = 0.0f;
                idle = true;
            }
        }
        return true;
    }

    float Alpha() const noexcept { return detail::EaseOutCubic(progress); }

    float OffsetY(float max_px = 14.0f) const noexcept {
        const float safe_px = detail::IsFiniteCoord(max_px) ? max_px : 0.0f;
        return (1.0f - Alpha()) * safe_px;
    }

    float Scale(float min_scale = 0.94f) const noexcept {
        const float safe_min = detail::IsFiniteCoord(min_scale) ? detail::ClampF(min_scale, 0.0f, 1.0f) : 1.0f;
        return detail::LerpF(safe_min, 1.0f, Alpha());
    }
    bool IsIdle() const noexcept { return idle; }
    bool IsVisible() const noexcept { return progress > 0.0f || target_open; }
    bool NeedsRepaint() const noexcept { return !idle; }
};

/* -------------------------------------------------------------------------- */
/* 3. Zero-allocation fixed-capacity micro-particle pool                      */
/* -------------------------------------------------------------------------- */

struct NeoruParticle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float age_sec = 0.0f;
    float life_sec = 0.0f;
    float radius = 2.0f;
    uint32_t argb = 0u;
    bool active = false;
};

template <size_t Capacity = 24u>
class NeoruParticlePool {
    static_assert(Capacity > 0u, "NeoruParticlePool capacity must be positive");

public:
    static constexpr size_t kCapacity = Capacity;

    bool Spawn(
        float x,
        float y,
        float vx,
        float vy,
        float life_sec,
        float radius,
        uint32_t argb
    ) noexcept {
        if (active_count_ >= Capacity ||
            !detail::IsFiniteCoord(x) || !detail::IsFiniteCoord(y) ||
            !detail::IsFiniteCoord(vx) || !detail::IsFiniteCoord(vy) ||
            !detail::IsValidMin(life_sec, 0.0f) || !detail::IsValidMin(radius, 0.0f)) {
            return false;
        }
        for (NeoruParticle& p : particles_) {
            if (!p.active) {
                p.x = x;
                p.y = y;
                p.vx = vx;
                p.vy = vy;
                p.age_sec = 0.0f;
                p.life_sec = life_sec;
                p.radius = radius;
                p.argb = argb;
                p.active = true;
                ++active_count_;
                return true;
            }
        }
        return false;
    }

    void Clear() noexcept {
        if (active_count_ == 0u) {
            return;
        }
        for (NeoruParticle& p : particles_) {
            p.active = false;
        }
        active_count_ = 0u;
    }

    bool Step(float dt_sec, bool menu_open) noexcept {
        if (!menu_open) {
            const bool had_active = (active_count_ > 0u);
            Clear();
            return had_active;
        }
        if (active_count_ == 0u || !std::isfinite(dt_sec) || dt_sec <= 0.0f) {
            return false;
        }
        const float dt = detail::ClampF(dt_sec, 0.0f, detail::kMaxStepDtSec);
        for (NeoruParticle& p : particles_) {
            if (!p.active) {
                continue;
            }
            p.age_sec += dt;
            if (p.age_sec >= p.life_sec) {
                p.active = false;
                if (active_count_ > 0u) {
                    --active_count_;
                }
                continue;
            }
            p.x += p.vx * dt;
            p.y += p.vy * dt;
        }
        return true;
    }

    size_t ActiveCount() const noexcept { return active_count_; }
    bool NeedsRepaint() const noexcept { return active_count_ > 0u; }
    const std::array<NeoruParticle, Capacity>& Particles() const noexcept { return particles_; }

#ifdef _WIN32
    void Render(const NeoruGp* gp, void* g) const noexcept {
        if (!gp || !gp->initialized || !g || active_count_ == 0u) {
            return;
        }
        for (const NeoruParticle& p : particles_) {
            if (!p.active || !detail::IsFiniteCoord(p.x) || !detail::IsFiniteCoord(p.y) ||
                !detail::IsValidMin(p.life_sec, 0.0f) || !detail::IsValidMin(p.radius, 0.0f)) {
                continue;
            }
            const float remain = detail::ClampF(1.0f - (p.age_sec / p.life_sec), 0.0f, 1.0f);
            const uint32_t col = detail::ScaleArgbAlpha(p.argb, remain);
            if ((col >> 24) == 0u) {
                continue;
            }
            void* brush = nullptr;
            if (gp->CreateSolidFill(col, &brush) == 0 && brush != nullptr) {
                const float r = p.radius * (0.5f + 0.5f * remain);
                gp->FillEllipse(g, brush, p.x - r, p.y - r, r * 2.0f, r * 2.0f);
                gp->DeleteBrush(brush);
            }
        }
    }
#endif

private:
    std::array<NeoruParticle, Capacity> particles_{};
    size_t active_count_ = 0u;
};

/* -------------------------------------------------------------------------- */
/* 4. Built-in performance and GDI handle leak profiler                       */
/* -------------------------------------------------------------------------- */

class NeoruPerfTelemetry {
public:
    static uint32_t QueryCurrentGdiObjects() noexcept {
#ifdef _WIN32
        return static_cast<uint32_t>(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
#else
        return 0u;
#endif
    }

    void BeginSession() noexcept {
        sum_tick_us_ = 0.0;
        sum_paint_us_ = 0.0;
        peak_paint_us_ = 0.0;
        tick_samples_ = 0u;
        paint_samples_ = 0u;
        manual_gdi_override_ = false;
        gdi_objects_start_ = QueryCurrentGdiObjects();
        gdi_objects_end_ = gdi_objects_start_;
    }

    void EndSession() noexcept {
#ifdef _WIN32
        if (!manual_gdi_override_) {
            gdi_objects_end_ = QueryCurrentGdiObjects();
        }
#endif
    }

    void RecordTickUs(double us) noexcept {
        if (!std::isfinite(us)) {
            return;
        }
        const double clamped = (us < 0.0) ? 0.0 : us;
        sum_tick_us_ += clamped;
        ++tick_samples_;
    }

    void RecordPaintUs(double us) noexcept {
        if (!std::isfinite(us)) {
            return;
        }
        const double clamped = (us < 0.0) ? 0.0 : us;
        sum_paint_us_ += clamped;
        if (clamped > peak_paint_us_) {
            peak_paint_us_ = clamped;
        }
        ++paint_samples_;
    }

    void SetGdiCounts(uint32_t start, uint32_t end) noexcept {
        gdi_objects_start_ = start;
        gdi_objects_end_ = end;
        manual_gdi_override_ = true;
    }

    double AvgTickUs() const noexcept {
        return (tick_samples_ > 0u) ? (sum_tick_us_ / static_cast<double>(tick_samples_)) : 0.0;
    }

    double AvgPaintUs() const noexcept {
        return (paint_samples_ > 0u) ? (sum_paint_us_ / static_cast<double>(paint_samples_)) : 0.0;
    }

    double PeakPaintUs() const noexcept { return peak_paint_us_; }
    double AvgTickMs() const noexcept { return AvgTickUs() / 1000.0; }
    double AvgPaintMs() const noexcept { return AvgPaintUs() / 1000.0; }
    uint32_t GdiObjectsStart() const noexcept { return gdi_objects_start_; }
    uint32_t GdiObjectsEnd() const noexcept { return gdi_objects_end_; }

    uint32_t GdiHandleDelta() const noexcept {
        return (gdi_objects_end_ > gdi_objects_start_) ? (gdi_objects_end_ - gdi_objects_start_) : 0u;
    }

    uint64_t TickSamples() const noexcept { return tick_samples_; }
    uint64_t PaintSamples() const noexcept { return paint_samples_; }

    size_t FormatJson(char* out, size_t cap) const noexcept {
        if (out == nullptr || cap == 0u) {
            return 0u;
        }
        out[0] = '\0';
        size_t pos = 0u;
        bool ok = detail::AppendChar(out, cap, pos, '{');
        ok = ok && detail::AppendJsonDoubleField(out, cap, pos, "avg_tick_us", AvgTickUs(), true);
        ok = ok && detail::AppendJsonDoubleField(out, cap, pos, "avg_paint_us", AvgPaintUs(), true);
        ok = ok && detail::AppendJsonDoubleField(out, cap, pos, "peak_paint_us", PeakPaintUs(), true);
        ok = ok && detail::AppendJsonDoubleField(out, cap, pos, "avg_tick_ms", AvgTickMs(), true);
        ok = ok && detail::AppendJsonDoubleField(out, cap, pos, "avg_paint_ms", AvgPaintMs(), true);
        ok = ok && detail::AppendJsonUintField(out, cap, pos, "gdi_objects_start", gdi_objects_start_, true);
        ok = ok && detail::AppendJsonUintField(out, cap, pos, "gdi_objects_end", gdi_objects_end_, true);
        ok = ok && detail::AppendJsonUintField(out, cap, pos, "gdi_handle_leak", GdiHandleDelta(), true);
        ok = ok && detail::AppendJsonUintField(out, cap, pos, "tick_samples", tick_samples_, true);
        ok = ok && detail::AppendJsonUintField(out, cap, pos, "paint_samples", paint_samples_, false);
        ok = ok && detail::AppendChar(out, cap, pos, '}');
        if (!ok || pos >= cap) {
            out[0] = '\0';
            return 0u;
        }
        out[pos] = '\0';
        return pos;
    }

    bool WriteJsonFile(const char* path) const noexcept {
        if (path == nullptr || path[0] == '\0') {
            return false;
        }
        char buf[768];
        const size_t len = FormatJson(buf, sizeof(buf));
        if (len == 0u) {
            return false;
        }
        std::FILE* fp = std::fopen(path, "wb");
        if (fp == nullptr) {
            return false;
        }
        const size_t written = std::fwrite(buf, 1u, len, fp);
        const int close_rc = std::fclose(fp);
        return written == len && close_rc == 0;
    }

private:
    double sum_tick_us_ = 0.0;
    double sum_paint_us_ = 0.0;
    double peak_paint_us_ = 0.0;
    uint64_t tick_samples_ = 0u;
    uint64_t paint_samples_ = 0u;
    uint32_t gdi_objects_start_ = 0u;
    uint32_t gdi_objects_end_ = 0u;
    bool manual_gdi_override_ = false;
};

#ifdef _WIN32

/* -------------------------------------------------------------------------- */
/* 5. Windows GDI+ RAII guards and static shell cache                         */
/* -------------------------------------------------------------------------- */

namespace detail {

class ScopedBrush {
public:
    explicit ScopedBrush(const NeoruGp* gp) noexcept : gp_(gp) {}
    ~ScopedBrush() noexcept { Reset(); }

    ScopedBrush(const ScopedBrush&) = delete;
    ScopedBrush& operator=(const ScopedBrush&) = delete;

    void Reset() noexcept {
        if (handle_ != nullptr && gp_ != nullptr && gp_->DeleteBrush != nullptr) {
            gp_->DeleteBrush(handle_);
        }
        handle_ = nullptr;
    }

    bool CreateSolid(uint32_t argb) noexcept {
        Reset();
        if (gp_ == nullptr || !gp_->initialized || (argb >> 24) == 0u) {
            return false;
        }
        if (gp_->CreateSolidFill(argb, &handle_) != 0) {
            handle_ = nullptr;
        }
        return handle_ != nullptr;
    }

    bool CreateLinear(const NeoruRectF& rc, uint32_t c0, uint32_t c1, int mode) noexcept {
        Reset();
        if (gp_ == nullptr || !gp_->initialized ||
            !IsFiniteCoord(rc.X) || !IsFiniteCoord(rc.Y) ||
            !IsValidMin(rc.Width, 0.0f) || !IsValidMin(rc.Height, 0.0f)) {
            return false;
        }
        if (gp_->CreateLineBrushFromRect(&rc, c0, c1, mode, NEORU_WRAP_TILE_FLIP_XY, &handle_) != 0) {
            handle_ = nullptr;
        }
        return handle_ != nullptr;
    }

    void* get() const noexcept { return handle_; }

private:
    const NeoruGp* gp_ = nullptr;
    void* handle_ = nullptr;
};

class ScopedPen {
public:
    explicit ScopedPen(const NeoruGp* gp) noexcept : gp_(gp) {}
    ~ScopedPen() noexcept { Reset(); }

    ScopedPen(const ScopedPen&) = delete;
    ScopedPen& operator=(const ScopedPen&) = delete;

    void Reset() noexcept {
        if (handle_ != nullptr && gp_ != nullptr && gp_->DeletePen != nullptr) {
            gp_->DeletePen(handle_);
        }
        handle_ = nullptr;
    }

    bool Create(uint32_t argb, float width_px) noexcept {
        Reset();
        if (gp_ == nullptr || !gp_->initialized || !IsValidMin(width_px, 0.0f) || (argb >> 24) == 0u) {
            return false;
        }
        if (gp_->CreatePen1(argb, width_px, NEORU_UNIT_PIXEL, &handle_) != 0) {
            handle_ = nullptr;
        }
        return handle_ != nullptr;
    }

    void* get() const noexcept { return handle_; }

private:
    const NeoruGp* gp_ = nullptr;
    void* handle_ = nullptr;
};

class ScopedPath {
public:
    explicit ScopedPath(const NeoruGp* gp) noexcept : gp_(gp) {}
    ~ScopedPath() noexcept { Reset(); }

    ScopedPath(const ScopedPath&) = delete;
    ScopedPath& operator=(const ScopedPath&) = delete;

    void Reset() noexcept {
        if (handle_ != nullptr && gp_ != nullptr && gp_->DeletePath != nullptr) {
            gp_->DeletePath(handle_);
        }
        handle_ = nullptr;
    }

    bool InitArc(float x, float y, float w, float h, float start_deg, float sweep_deg) noexcept {
        Reset();
        if (gp_ == nullptr || !gp_->initialized ||
            !IsFiniteCoord(x) || !IsFiniteCoord(y) ||
            !IsValidMin(w, 0.0f) || !IsValidMin(h, 0.0f) ||
            !IsFiniteCoord(start_deg) || !IsValidMin(std::fabs(sweep_deg), 0.01f)) {
            return false;
        }
        if (gp_->CreatePath(0, &handle_) != 0 || handle_ == nullptr) {
            handle_ = nullptr;
            return false;
        }
        if (gp_->AddPathArc(handle_, x, y, w, h, start_deg, sweep_deg) != 0) {
            Reset();
            return false;
        }
        return true;
    }

    bool InitRoundedRect(float x, float y, float w, float h, float radius) noexcept {
        Reset();
        if (gp_ == nullptr || !gp_->initialized ||
            !IsFiniteCoord(x) || !IsFiniteCoord(y) ||
            !IsValidAtLeast(w, 1.0f) || !IsValidAtLeast(h, 1.0f)) {
            return false;
        }
        const float safe_radius = IsFiniteCoord(radius) ? radius : 0.0f;
        float d = safe_radius * 2.0f;
        const float min_side = (w < h) ? w : h;
        if (d > min_side) d = min_side;
        if (d < 1.0f) d = 1.0f;

        if (gp_->CreatePath(0, &handle_) != 0 || handle_ == nullptr) {
            handle_ = nullptr;
            return false;
        }
        int st = 0;
        st |= gp_->AddPathArc(handle_, x, y, d, d, 180.0f, 90.0f);
        st |= gp_->AddPathArc(handle_, x + w - d, y, d, d, 270.0f, 90.0f);
        st |= gp_->AddPathArc(handle_, x + w - d, y + h - d, d, d, 0.0f, 90.0f);
        st |= gp_->AddPathArc(handle_, x, y + h - d, d, d, 90.0f, 90.0f);
        st |= gp_->ClosePathFigure(handle_);
        if (st != 0) {
            Reset();
            return false;
        }
        return true;
    }

    void* get() const noexcept { return handle_; }

private:
    const NeoruGp* gp_ = nullptr;
    void* handle_ = nullptr;
};

inline void DrawArcPath(
    const NeoruGp* gp,
    void* g,
    float x,
    float y,
    float w,
    float h,
    float start_deg,
    float sweep_deg,
    uint32_t argb,
    float width_px
) noexcept {
    ScopedPath path(gp);
    ScopedPen pen(gp);
    if (path.InitArc(x, y, w, h, start_deg, sweep_deg) && pen.Create(argb, width_px)) {
        gp->DrawPath(g, pen.get(), path.get());
    }
}

inline void FormatSmallCountW(int count, WCHAR* out, size_t cap) noexcept {
    if (out == nullptr || cap < 4u) {
        return;
    }
    if (count < 0) {
        count = 0;
    }
    if (count > 99) {
        out[0] = L'9';
        out[1] = L'9';
        out[2] = L'+';
        out[3] = L'\0';
        return;
    }
    if (count >= 10) {
        out[0] = static_cast<WCHAR>(L'0' + (count / 10));
        out[1] = static_cast<WCHAR>(L'0' + (count % 10));
        out[2] = L'\0';
        return;
    }
    out[0] = static_cast<WCHAR>(L'0' + count);
    out[1] = L'\0';
}

}  // namespace detail

struct NeoruShellCache {
    HDC hdc = nullptr;
    HBITMAP hbmp = nullptr;
    HGDIOBJ oldBmp = nullptr;
    void* bits = nullptr;
    void* bitmap = nullptr;
    void* graphics = nullptr;
    const NeoruGp* owner_gp = nullptr;
    int width = 0;
    int height = 0;
    int stride = 0;
    bool dirty = true;
    int cached_scale_pct = 0;
    uint64_t cached_theme_hash = 0u;

    NeoruShellCache() = default;
    ~NeoruShellCache() noexcept { Destroy(owner_gp); }

    NeoruShellCache(const NeoruShellCache&) = delete;
    NeoruShellCache& operator=(const NeoruShellCache&) = delete;

    void Invalidate() noexcept { dirty = true; }

    /* Detach cached GDI/GDI+ handles without calling Win32/GDI+ APIs.
     * Call from DLL_PROCESS_DETACH so static ~NeoruShellCache() becomes a safe no-op
     * under Windows Loader Lock and never calls into an unloaded gdiplus.dll. */
    void DetachOnProcessExit() noexcept {
        hdc = nullptr;
        hbmp = nullptr;
        oldBmp = nullptr;
        bits = nullptr;
        bitmap = nullptr;
        graphics = nullptr;
        owner_gp = nullptr;
        width = 0;
        height = 0;
        stride = 0;
        dirty = true;
        cached_scale_pct = 0;
        cached_theme_hash = 0u;
    }

    void Destroy(const NeoruGp* gp) noexcept {
        const NeoruGp* effective_gp = (gp != nullptr) ? gp : owner_gp;
        if (graphics != nullptr && effective_gp != nullptr && effective_gp->DeleteGraphics != nullptr) {
            effective_gp->DeleteGraphics(graphics);
        }
        if (bitmap != nullptr && effective_gp != nullptr && effective_gp->DisposeImage != nullptr) {
            effective_gp->DisposeImage(bitmap);
        }
        if (hdc != nullptr && oldBmp != nullptr) {
            SelectObject(hdc, oldBmp);
        }
        if (hbmp != nullptr) {
            DeleteObject(hbmp);
        }
        if (hdc != nullptr) {
            DeleteDC(hdc);
        }
        DetachOnProcessExit();
    }

    template <typename BakeFn>
    bool EnsureBaked(
        const NeoruGp* gp,
        int w,
        int h,
        int scale_pct,
        uint64_t theme_hash,
        BakeFn&& bake_fn
    ) {
        if (gp == nullptr || !gp->initialized ||
            w <= 0 || h <= 0 ||
            w > NEORU_MAX_SURFACE_DIM || h > NEORU_MAX_SURFACE_DIM) {
            return false;
        }

        const bool needs_alloc = (
            width != w || height != h ||
            hdc == nullptr || hbmp == nullptr || bits == nullptr ||
            bitmap == nullptr || graphics == nullptr
        );

        if (needs_alloc) {
            Destroy(gp);
            owner_gp = gp;

            hdc = CreateCompatibleDC(nullptr);
            if (hdc == nullptr) {
                owner_gp = nullptr;
                return false;
            }

            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = static_cast<DWORD>(sizeof(BITMAPINFOHEADER));
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            hbmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0u);
            if (hbmp == nullptr || bits == nullptr) {
                Destroy(gp);
                return false;
            }

            oldBmp = SelectObject(hdc, hbmp);
            if (oldBmp == nullptr || oldBmp == HGDI_ERROR) {
                oldBmp = nullptr;
                Destroy(gp);
                return false;
            }
            width = w;
            height = h;
            stride = w * 4;
            std::memset(bits, 0, static_cast<size_t>(stride) * static_cast<size_t>(height));

            if (gp->CreateBitmapFromScan0(
                    w, h, stride, GP_PIXEL_FORMAT_32BPP_PARGB, static_cast<BYTE*>(bits), &bitmap
                ) != 0 || bitmap == nullptr) {
                Destroy(gp);
                return false;
            }

            if (gp->GetImageGraphicsContext(bitmap, &graphics) != 0 || graphics == nullptr) {
                Destroy(gp);
                return false;
            }

            NeoruGpConfigureGraphics(gp, graphics);
            dirty = true;
        } else {
            owner_gp = gp;
        }

        if (!dirty && cached_scale_pct == scale_pct && cached_theme_hash == theme_hash) {
            return true;
        }

        gp->GraphicsClear(graphics, 0u);
        if constexpr (std::is_invocable_v<BakeFn&, const NeoruGp*, void*, int, int>) {
            bake_fn(gp, graphics, w, h);
        } else if constexpr (std::is_invocable_v<BakeFn&, void*, int, int>) {
            bake_fn(graphics, w, h);
        } else {
            bake_fn(graphics);
        }

        cached_scale_pct = scale_pct;
        cached_theme_hash = theme_hash;
        dirty = false;
        return true;
    }

    bool BlitToSurface(NeoruGp* gp) const noexcept {
        if (gp == nullptr || bits == nullptr || width <= 0 || height <= 0 || stride < width * 4) {
            return false;
        }
        NeoruPargbSurface& dst = gp->surface;
        if (dst.bits == nullptr || dst.width <= 0 || dst.height <= 0 || dst.stride < dst.width * 4) {
            return false;
        }
        if (dst.width == width && dst.height == height && dst.stride == stride) {
            std::memcpy(dst.bits, bits, static_cast<size_t>(stride) * static_cast<size_t>(height));
            return true;
        }
        const int copy_w = (dst.width < width) ? dst.width : width;
        const int copy_h = (dst.height < height) ? dst.height : height;
        const size_t row_bytes = static_cast<size_t>(copy_w) * 4u;
        const auto* src_bytes = static_cast<const uint8_t*>(bits);
        auto* dst_bytes = static_cast<uint8_t*>(dst.bits);
        for (int row = 0; row < copy_h; ++row) {
            const size_t src_off = static_cast<size_t>(row) * static_cast<size_t>(stride);
            const size_t dst_off = static_cast<size_t>(row) * static_cast<size_t>(dst.stride);
            std::memcpy(dst_bytes + dst_off, src_bytes + src_off, row_bytes);
        }
        return true;
    }

    bool BlitToHdc(HDC dst, int dst_x, int dst_y) const noexcept {
        if (dst == nullptr || hdc == nullptr || width <= 0 || height <= 0) {
            return false;
        }
        return BitBlt(dst, dst_x, dst_y, width, height, hdc, 0, 0, SRCCOPY) != 0;
    }
};

/* -------------------------------------------------------------------------- */
/* 6. Built-in physical widgets (0 GDI/GDI+ handle leak, real NeoruGp APIs)   */
/* -------------------------------------------------------------------------- */

struct NeoruDialStyle {
    uint32_t face_col = NEORU_ARGB(232, 20, 24, 30);
    uint32_t rim_col = NEORU_ARGB(220, 152, 134, 102);
    uint32_t track_col = NEORU_ARGB(140, 74, 82, 92);
    uint32_t active_col = NEORU_ARGB(255, 226, 174, 72);
    uint32_t needle_col = NEORU_ARGB(255, 238, 92, 68);
    uint32_t cap_col = NEORU_ARGB(255, 214, 198, 166);
    uint32_t text_col = NEORU_ARGB(255, 244, 240, 232);
    uint32_t shadow_col = NEORU_ARGB(180, 0, 0, 0);
    int tick_count = 9;
    float alpha = 1.0f;
};

inline void NeoruDrawDialGauge(
    const NeoruGp* gp,
    void* g,
    float cx,
    float cy,
    float radius,
    float normalized_value,
    const WCHAR* value_text,
    const WCHAR* label_text,
    void* value_font,
    void* label_font,
    const NeoruDialStyle* style = nullptr
) noexcept {
    if (gp == nullptr || !gp->initialized || g == nullptr ||
        !detail::IsFiniteCoord(cx) || !detail::IsFiniteCoord(cy) ||
        !detail::IsValidMin(radius, 4.0f)) {
        return;
    }
    const NeoruDialStyle st = (style != nullptr) ? *style : NeoruDialStyle{};
    const float a = detail::ClampF(st.alpha, 0.0f, 1.0f);
    if (!detail::IsValidMin(a, 0.001f)) {
        return;
    }

    const float t = detail::ClampF(std::isfinite(normalized_value) ? normalized_value : 0.0f, 0.0f, 1.0f);
    const float d = radius * 2.0f;

    {
        detail::ScopedBrush face(gp);
        if (face.CreateSolid(detail::ScaleArgbAlpha(st.face_col, a))) {
            gp->FillEllipse(g, face.get(), cx - radius, cy - radius, d, d);
        }
    }
    {
        detail::ScopedPen rim(gp);
        if (rim.Create(detail::ScaleArgbAlpha(st.rim_col, a), 1.8f)) {
            gp->DrawEllipse(g, rim.get(), cx - radius, cy - radius, d, d);
        }
    }

    const float arc_r = radius * 0.78f;
    const float arc_d = arc_r * 2.0f;
    const float arc_w = (radius * 0.11f > 2.0f) ? (radius * 0.11f) : 2.0f;
    constexpr float kStartDeg = 135.0f;
    constexpr float kTotalSweep = 270.0f;

    detail::DrawArcPath(
        gp, g, cx - arc_r, cy - arc_r, arc_d, arc_d,
        kStartDeg, kTotalSweep, detail::ScaleArgbAlpha(st.track_col, a), arc_w
    );
    if (t > 0.001f) {
        detail::DrawArcPath(
            gp, g, cx - arc_r, cy - arc_r, arc_d, arc_d,
            kStartDeg, kTotalSweep * t, detail::ScaleArgbAlpha(st.active_col, a), arc_w
        );
    }

    const int ticks = (st.tick_count >= 2) ? st.tick_count : 2;
    {
        detail::ScopedPen tick_pen(gp);
        if (tick_pen.Create(detail::ScaleArgbAlpha(st.rim_col, a * 0.85f), 1.2f)) {
            for (int i = 0; i < ticks; ++i) {
                const float frac = static_cast<float>(i) / static_cast<float>(ticks - 1);
                const float rad = (kStartDeg + kTotalSweep * frac) * detail::kDegToRad;
                const float cs = std::cos(rad);
                const float sn = std::sin(rad);
                const bool major = (i == 0 || i == ticks - 1 || i == ticks / 2);
                const float r0 = radius * (major ? 0.64f : 0.70f);
                const float r1 = radius * 0.90f;
                gp->DrawLine(g, tick_pen.get(), cx + cs * r0, cy + sn * r0, cx + cs * r1, cy + sn * r1);
            }
        }
    }

    const float needle_rad = (kStartDeg + kTotalSweep * t) * detail::kDegToRad;
    {
        detail::ScopedPen needle(gp);
        if (needle.Create(detail::ScaleArgbAlpha(st.needle_col, a), 2.2f)) {
            const float nr = radius * 0.72f;
            gp->DrawLine(g, needle.get(), cx, cy, cx + std::cos(needle_rad) * nr, cy + std::sin(needle_rad) * nr);
        }
    }

    const float cap_r = (radius * 0.13f > 3.0f) ? (radius * 0.13f) : 3.0f;
    {
        detail::ScopedBrush cap(gp);
        if (cap.CreateSolid(detail::ScaleArgbAlpha(st.cap_col, a))) {
            gp->FillEllipse(g, cap.get(), cx - cap_r, cy - cap_r, cap_r * 2.0f, cap_r * 2.0f);
        }
    }

    const uint32_t fg = detail::ScaleArgbAlpha(st.text_col, a);
    const uint32_t sh = detail::ScaleArgbAlpha(st.shadow_col, a);
    if (value_text != nullptr && value_font != nullptr) {
        NeoruDrawTextShadow(
            gp, g, cx - radius * 0.8f, cy + radius * 0.24f, radius * 1.6f, radius * 0.36f,
            value_text, fg, sh, value_font, gp->sfCenter
        );
    }
    if (label_text != nullptr && label_font != nullptr) {
        NeoruDrawTextShadow(
            gp, g, cx - radius, cy + radius * 0.64f, radius * 2.0f, radius * 0.34f,
            label_text, fg, sh, label_font, gp->sfCenter
        );
    }
}

struct NeoruFlaskStyle {
    uint32_t glass_col = NEORU_ARGB(195, 22, 30, 38);
    uint32_t rim_col = NEORU_ARGB(220, 186, 206, 220);
    uint32_t liquid_top_col = NEORU_ARGB(235, 92, 224, 152);
    uint32_t liquid_bot_col = NEORU_ARGB(245, 30, 146, 108);
    uint32_t meniscus_col = NEORU_ARGB(225, 212, 255, 232);
    uint32_t specular_col = NEORU_ARGB(110, 255, 255, 255);
    uint32_t text_col = NEORU_ARGB(255, 240, 246, 244);
    uint32_t shadow_col = NEORU_ARGB(180, 0, 0, 0);
    float phase_rad = 0.0f;
    float alpha = 1.0f;
};

inline void NeoruDrawLiquidFlask(
    const NeoruGp* gp,
    void* g,
    float x,
    float y,
    float w,
    float h,
    float fill_fraction,
    const WCHAR* label_text,
    void* label_font,
    const NeoruFlaskStyle* style = nullptr
) noexcept {
    if (gp == nullptr || !gp->initialized || g == nullptr ||
        !detail::IsFiniteCoord(x) || !detail::IsFiniteCoord(y) ||
        !detail::IsValidMin(w, 8.0f) || !detail::IsValidMin(h, 12.0f)) {
        return;
    }
    const NeoruFlaskStyle st = (style != nullptr) ? *style : NeoruFlaskStyle{};
    const float a = detail::ClampF(st.alpha, 0.0f, 1.0f);
    if (!detail::IsValidMin(a, 0.001f)) {
        return;
    }

    const float fill = detail::ClampF(std::isfinite(fill_fraction) ? fill_fraction : 0.0f, 0.0f, 1.0f);
    const float neck_w = w * 0.42f;
    const float neck_x = x + (w - neck_w) * 0.5f;
    const float neck_h = h * 0.22f;
    const float bulb_y = y + neck_h;
    const float bulb_h = h - neck_h;
    const float bulb_r = ((w < bulb_h) ? w : bulb_h) * 0.34f;

    detail::ScopedPath bulb_path(gp);
    if (!bulb_path.InitRoundedRect(x, bulb_y, w, bulb_h, bulb_r)) {
        return;
    }

    {
        detail::ScopedBrush glass(gp);
        if (glass.CreateSolid(detail::ScaleArgbAlpha(st.glass_col, a))) {
            gp->FillRectangle(g, glass.get(), neck_x, y + 3.0f, neck_w, neck_h + 4.0f);
            gp->FillPath(g, glass.get(), bulb_path.get());
        }
    }

    const float inner_pad = 3.0f;
    const float inner_w = w - inner_pad * 2.0f;
    const float inner_h = bulb_h - inner_pad * 2.0f;
    const float liq_h = inner_h * fill;
    if (inner_w > 4.0f && liq_h > 3.0f) {
        const float liq_x = x + inner_pad;
        const float liq_y = bulb_y + inner_pad + (inner_h - liq_h);
        const float liq_r = (bulb_r * 0.72f < liq_h * 0.5f) ? (bulb_r * 0.72f) : (liq_h * 0.5f);

        detail::ScopedPath liq_path(gp);
        detail::ScopedBrush liq_brush(gp);
        const NeoruRectF liq_rc = {liq_x, liq_y, inner_w, liq_h};
        if (liq_path.InitRoundedRect(liq_x, liq_y, inner_w, liq_h, liq_r) &&
            liq_brush.CreateLinear(
                liq_rc,
                detail::ScaleArgbAlpha(st.liquid_top_col, a),
                detail::ScaleArgbAlpha(st.liquid_bot_col, a),
                NEORU_GRADIENT_VERTICAL
            )) {
            gp->FillPath(g, liq_brush.get(), liq_path.get());
        }

        const float men_h = (liq_h * 0.18f < 6.0f) ? (liq_h * 0.18f) : 6.0f;
        detail::ScopedBrush men_brush(gp);
        if (men_h >= 1.5f && men_brush.CreateSolid(detail::ScaleArgbAlpha(st.meniscus_col, a * 0.78f))) {
            gp->FillEllipse(g, men_brush.get(), liq_x + 2.0f, liq_y - men_h * 0.35f, inner_w - 4.0f, men_h);
        }

        detail::ScopedPen bubble_pen(gp);
        if (bubble_pen.Create(detail::ScaleArgbAlpha(st.meniscus_col, a * 0.72f), 1.1f)) {
            const float phase = std::isfinite(st.phase_rad) ? st.phase_rad : 0.0f;
            for (int i = 0; i < 3; ++i) {
                const float fi = static_cast<float>(i);
                const float bx = liq_x + inner_w * (0.28f + 0.22f * fi) + std::sin(phase + fi * 1.7f) * 2.0f;
                const float by = liq_y + liq_h * (0.35f + 0.20f * fi);
                const float br = 2.0f + (i == 1 ? 1.2f : 0.0f);
                if (by + br < bulb_y + bulb_h - inner_pad) {
                    gp->DrawEllipse(g, bubble_pen.get(), bx - br, by - br, br * 2.0f, br * 2.0f);
                }
            }
        }
    }

    {
        detail::ScopedPen spec(gp);
        if (spec.Create(detail::ScaleArgbAlpha(st.specular_col, a), 2.2f)) {
            const float sx = x + w * 0.18f;
            gp->DrawLine(g, spec.get(), sx, bulb_y + bulb_h * 0.18f, sx, bulb_y + bulb_h * 0.72f);
        }
    }

    {
        detail::ScopedPen rim(gp);
        if (rim.Create(detail::ScaleArgbAlpha(st.rim_col, a), 1.6f)) {
            gp->DrawPath(g, rim.get(), bulb_path.get());
            gp->DrawLine(g, rim.get(), neck_x, y + 3.0f, neck_x, bulb_y + 2.0f);
            gp->DrawLine(g, rim.get(), neck_x + neck_w, y + 3.0f, neck_x + neck_w, bulb_y + 2.0f);
            const float lip_w = neck_w * 1.22f;
            const float lip_x = x + (w - lip_w) * 0.5f;
            gp->DrawRectangle(g, rim.get(), lip_x, y, lip_w, 4.0f);
        }
    }

    if (label_text != nullptr && label_font != nullptr) {
        NeoruDrawTextShadow(
            gp, g, x - 8.0f, bulb_y + bulb_h * 0.56f, w + 16.0f, bulb_h * 0.36f,
            label_text,
            detail::ScaleArgbAlpha(st.text_col, a),
            detail::ScaleArgbAlpha(st.shadow_col, a),
            label_font,
            gp->sfCenter
        );
    }
}

struct NeoruWaxSealStyle {
    uint32_t active_col = NEORU_ARGB(245, 174, 34, 42);
    uint32_t inactive_col = NEORU_ARGB(215, 62, 54, 52);
    uint32_t hover_ring_col = NEORU_ARGB(235, 240, 198, 112);
    uint32_t inner_ring_col = NEORU_ARGB(175, 244, 214, 174);
    uint32_t emblem_col = NEORU_ARGB(245, 250, 232, 200);
    uint32_t text_col = NEORU_ARGB(255, 246, 238, 224);
    uint32_t shadow_col = NEORU_ARGB(180, 0, 0, 0);
    float alpha = 1.0f;
};

inline void NeoruDrawWaxSealToggle(
    const NeoruGp* gp,
    void* g,
    float cx,
    float cy,
    float radius,
    bool active,
    bool hovered,
    bool pressed,
    const WCHAR* label_text,
    void* label_font,
    const NeoruWaxSealStyle* style = nullptr
) noexcept {
    if (gp == nullptr || !gp->initialized || g == nullptr ||
        !detail::IsFiniteCoord(cx) || !detail::IsFiniteCoord(cy) ||
        !detail::IsValidMin(radius, 4.0f)) {
        return;
    }
    const NeoruWaxSealStyle st = (style != nullptr) ? *style : NeoruWaxSealStyle{};
    const float a = detail::ClampF(st.alpha, 0.0f, 1.0f);
    if (!detail::IsValidMin(a, 0.001f)) {
        return;
    }

    const float r = pressed ? (radius * 0.94f) : radius;
    const float y_eff = pressed ? (cy + 1.0f) : cy;
    const float d = r * 2.0f;

    {
        detail::ScopedBrush sh(gp);
        if (sh.CreateSolid(detail::ScaleArgbAlpha(st.shadow_col, a * 0.65f))) {
            gp->FillEllipse(g, sh.get(), cx - r + 2.0f, y_eff - r + 3.0f, d, d);
        }
    }

    {
        detail::ScopedBrush body(gp);
        const uint32_t base_col = active ? st.active_col : st.inactive_col;
        if (body.CreateSolid(detail::ScaleArgbAlpha(base_col, a))) {
            gp->FillEllipse(g, body.get(), cx - r, y_eff - r, d, d);
        }
    }

    {
        detail::ScopedPen outer(gp);
        const uint32_t outer_col = hovered ? st.hover_ring_col : st.inner_ring_col;
        const float outer_r = r * 0.88f;
        if (outer.Create(detail::ScaleArgbAlpha(outer_col, a), hovered ? 2.2f : 1.4f)) {
            gp->DrawEllipse(g, outer.get(), cx - outer_r, y_eff - outer_r, outer_r * 2.0f, outer_r * 2.0f);
        }
    }

    {
        detail::ScopedPen inner(gp);
        const float inner_r = r * 0.68f;
        if (inner.Create(detail::ScaleArgbAlpha(st.inner_ring_col, a * 0.8f), 1.1f)) {
            gp->DrawEllipse(g, inner.get(), cx - inner_r, y_eff - inner_r, inner_r * 2.0f, inner_r * 2.0f);
        }
    }

    {
        detail::ScopedPen emblem(gp);
        const float em_alpha = active ? a : (a * 0.55f);
        if (emblem.Create(detail::ScaleArgbAlpha(st.emblem_col, em_alpha), 2.2f)) {
            if (active) {
                gp->DrawLine(g, emblem.get(), cx - r * 0.30f, y_eff + r * 0.02f, cx - r * 0.06f, y_eff + r * 0.26f);
                gp->DrawLine(g, emblem.get(), cx - r * 0.06f, y_eff + r * 0.26f, cx + r * 0.34f, y_eff - r * 0.22f);
            } else {
                const float cr = r * 0.24f;
                gp->DrawEllipse(g, emblem.get(), cx - cr, y_eff - cr, cr * 2.0f, cr * 2.0f);
            }
        }
    }

    if (label_text != nullptr && label_font != nullptr) {
        NeoruDrawTextShadow(
            gp, g, cx - radius * 1.4f, y_eff + r + 4.0f, radius * 2.8f, 20.0f,
            label_text,
            detail::ScaleArgbAlpha(st.text_col, a),
            detail::ScaleArgbAlpha(st.shadow_col, a),
            label_font,
            gp->sfCenter
        );
    }
}

struct NeoruRuneNode {
    const WCHAR* label = nullptr;
    bool active = false;
    bool hovered = false;
};

struct NeoruRuneRingStyle {
    uint32_t ring_col = NEORU_ARGB(160, 168, 140, 96);
    uint32_t node_bg_col = NEORU_ARGB(225, 26, 24, 32);
    uint32_t node_active_col = NEORU_ARGB(245, 218, 162, 62);
    uint32_t node_hover_col = NEORU_ARGB(240, 245, 220, 152);
    uint32_t node_border_col = NEORU_ARGB(210, 148, 128, 98);
    uint32_t text_col = NEORU_ARGB(255, 246, 240, 226);
    uint32_t shadow_col = NEORU_ARGB(180, 0, 0, 0);
    float node_radius = 22.0f;
    float start_angle_deg = -90.0f;
    float alpha = 1.0f;
};

inline void NeoruDrawRuneRing(
    const NeoruGp* gp,
    void* g,
    float cx,
    float cy,
    float ring_radius,
    const NeoruRuneNode* nodes,
    size_t node_count,
    void* label_font,
    const NeoruRuneRingStyle* style = nullptr
) noexcept {
    if (gp == nullptr || !gp->initialized || g == nullptr ||
        nodes == nullptr || node_count == 0u ||
        !detail::IsFiniteCoord(cx) || !detail::IsFiniteCoord(cy) ||
        !detail::IsValidMin(ring_radius, 8.0f)) {
        return;
    }
    const NeoruRuneRingStyle st = (style != nullptr) ? *style : NeoruRuneRingStyle{};
    const float a = detail::ClampF(st.alpha, 0.0f, 1.0f);
    if (!detail::IsValidMin(a, 0.001f)) {
        return;
    }

    const float nr = detail::IsValidMin(st.node_radius, 4.0f) ? st.node_radius : 12.0f;
    const float start_deg = detail::IsFiniteCoord(st.start_angle_deg) ? st.start_angle_deg : -90.0f;
    const float step_deg = 360.0f / static_cast<float>(node_count);

    {
        const float inner_r = ring_radius * 0.42f;
        detail::ScopedPen inner_ring(gp);
        if (inner_ring.Create(detail::ScaleArgbAlpha(st.ring_col, a * 0.55f), 1.2f)) {
            gp->DrawEllipse(g, inner_ring.get(), cx - inner_r, cy - inner_r, inner_r * 2.0f, inner_r * 2.0f);
        }
    }

    for (size_t i = 0u; i < node_count; ++i) {
        const float deg = start_deg + step_deg * static_cast<float>(i);
        const bool seg_lit = nodes[i].active || nodes[i].hovered;
        const uint32_t seg_col = seg_lit ? st.node_active_col : st.ring_col;
        detail::DrawArcPath(
            gp, g, cx - ring_radius, cy - ring_radius, ring_radius * 2.0f, ring_radius * 2.0f,
            deg, step_deg, detail::ScaleArgbAlpha(seg_col, a * (seg_lit ? 0.9f : 0.65f)), seg_lit ? 2.2f : 1.4f
        );
    }

    const uint32_t fg = detail::ScaleArgbAlpha(st.text_col, a);
    const uint32_t sh = detail::ScaleArgbAlpha(st.shadow_col, a);

    for (size_t i = 0u; i < node_count; ++i) {
        const NeoruRuneNode& node = nodes[i];
        const float rad = (start_deg + step_deg * static_cast<float>(i)) * detail::kDegToRad;
        const float cs = std::cos(rad);
        const float sn = std::sin(rad);
        const float nx = cx + cs * ring_radius;
        const float ny = cy + sn * ring_radius;

        if (ring_radius > nr + 6.0f) {
            detail::ScopedPen spoke(gp);
            if (spoke.Create(detail::ScaleArgbAlpha(st.ring_col, a * 0.5f), 1.0f)) {
                const float r0 = ring_radius * 0.42f;
                const float r1 = ring_radius - nr;
                gp->DrawLine(g, spoke.get(), cx + cs * r0, cy + sn * r0, cx + cs * r1, cy + sn * r1);
            }
        }

        if (node.hovered || node.active) {
            detail::ScopedPen halo(gp);
            const float hr = nr + 3.5f;
            const uint32_t halo_col = node.hovered ? st.node_hover_col : st.node_active_col;
            if (halo.Create(detail::ScaleArgbAlpha(halo_col, a * 0.85f), 1.8f)) {
                gp->DrawEllipse(g, halo.get(), nx - hr, ny - hr, hr * 2.0f, hr * 2.0f);
            }
        }

        {
            detail::ScopedBrush fill(gp);
            const uint32_t bg = node.active ? st.node_active_col : st.node_bg_col;
            if (fill.CreateSolid(detail::ScaleArgbAlpha(bg, a))) {
                gp->FillEllipse(g, fill.get(), nx - nr, ny - nr, nr * 2.0f, nr * 2.0f);
            }
        }

        {
            detail::ScopedPen border(gp);
            const uint32_t bcol = node.hovered ? st.node_hover_col : st.node_border_col;
            if (border.Create(detail::ScaleArgbAlpha(bcol, a), 1.6f)) {
                gp->DrawEllipse(g, border.get(), nx - nr, ny - nr, nr * 2.0f, nr * 2.0f);
            }
        }

        if (node.label != nullptr && label_font != nullptr) {
            NeoruDrawTextShadow(
                gp, g, nx - nr * 1.4f, ny - nr * 0.45f, nr * 2.8f, nr * 0.9f,
                node.label, fg, sh, label_font, gp->sfCenter
            );
        }
    }
}

struct NeoruToastStyle {
    uint32_t bg_top_col = NEORU_ARGB(236, 24, 26, 34);
    uint32_t bg_bot_col = NEORU_ARGB(242, 16, 18, 24);
    uint32_t accent_col = NEORU_ARGB(255, 226, 174, 72);
    uint32_t border_col = NEORU_ARGB(200, 150, 130, 96);
    uint32_t title_col = NEORU_ARGB(255, 248, 244, 236);
    uint32_t subtitle_col = NEORU_ARGB(220, 198, 196, 190);
    uint32_t shadow_col = NEORU_ARGB(170, 0, 0, 0);
    float corner_radius = 8.0f;
    float accent_width = 4.0f;
};

inline void NeoruDrawThemedToast(
    const NeoruGp* gp,
    void* g,
    float x,
    float y,
    float w,
    float h,
    float alpha,
    const WCHAR* title,
    const WCHAR* subtitle,
    void* title_font,
    void* subtitle_font,
    const NeoruToastStyle* style = nullptr
) noexcept {
    if (gp == nullptr || !gp->initialized || g == nullptr ||
        !detail::IsFiniteCoord(x) || !detail::IsFiniteCoord(y) ||
        !detail::IsValidMin(w, 12.0f) || !detail::IsValidMin(h, 12.0f)) {
        return;
    }
    const float a = detail::ClampF(detail::IsFiniteCoord(alpha) ? alpha : 0.0f, 0.0f, 1.0f);
    if (!detail::IsValidMin(a, 0.001f)) {
        return;
    }
    const NeoruToastStyle st = (style != nullptr) ? *style : NeoruToastStyle{};
    const float corner_r = detail::IsFiniteCoord(st.corner_radius) ? st.corner_radius : 8.0f;

    {
        detail::ScopedPath sh_path(gp);
        detail::ScopedBrush sh_brush(gp);
        if (sh_path.InitRoundedRect(x + 2.0f, y + 3.0f, w, h, corner_r) &&
            sh_brush.CreateSolid(detail::ScaleArgbAlpha(st.shadow_col, a * 0.55f))) {
            gp->FillPath(g, sh_brush.get(), sh_path.get());
        }
    }

    detail::ScopedPath body_path(gp);
    if (!body_path.InitRoundedRect(x, y, w, h, corner_r)) {
        return;
    }

    {
        detail::ScopedBrush bg(gp);
        const NeoruRectF rc = {x, y, w, h};
        if (bg.CreateLinear(
                rc,
                detail::ScaleArgbAlpha(st.bg_top_col, a),
                detail::ScaleArgbAlpha(st.bg_bot_col, a),
                NEORU_GRADIENT_VERTICAL
            )) {
            gp->FillPath(g, bg.get(), body_path.get());
        }
    }

    const float bar_w = detail::ClampF(st.accent_width, 2.0f, 10.0f);
    {
        detail::ScopedBrush accent(gp);
        if (accent.CreateSolid(detail::ScaleArgbAlpha(st.accent_col, a))) {
            gp->FillRectangle(g, accent.get(), x + 4.0f, y + 5.0f, bar_w, h - 10.0f);
        }
    }

    {
        detail::ScopedPen border(gp);
        if (border.Create(detail::ScaleArgbAlpha(st.border_col, a), 1.2f)) {
            gp->DrawPath(g, border.get(), body_path.get());
        }
    }

    const float text_x = x + bar_w + 12.0f;
    const float text_w = (w - (bar_w + 20.0f) > 8.0f) ? (w - (bar_w + 20.0f)) : 8.0f;
    const uint32_t sh = detail::ScaleArgbAlpha(st.shadow_col, a);
    const bool has_sub = (subtitle != nullptr && subtitle[0] != L'\0' && subtitle_font != nullptr);

    if (title != nullptr && title_font != nullptr) {
        const float ty = has_sub ? (y + 5.0f) : (y + 4.0f);
        const float th = has_sub ? (h * 0.48f) : (h - 8.0f);
        NeoruDrawTextShadow(
            gp, g, text_x, ty, text_w, th,
            title, detail::ScaleArgbAlpha(st.title_col, a), sh, title_font, gp->sfLeft
        );
    }
    if (has_sub) {
        NeoruDrawTextShadow(
            gp, g, text_x, y + h * 0.50f, text_w, h * 0.42f,
            subtitle, detail::ScaleArgbAlpha(st.subtitle_col, a), sh, subtitle_font, gp->sfLeft
        );
    }
}

struct NeoruMiniHudStyle {
    uint32_t bg_col = NEORU_ARGB(224, 20, 22, 28);
    uint32_t border_col = NEORU_ARGB(200, 148, 132, 102);
    uint32_t dot_active_col = NEORU_ARGB(255, 86, 224, 138);
    uint32_t dot_idle_col = NEORU_ARGB(210, 140, 146, 156);
    uint32_t counter_bg_col = NEORU_ARGB(235, 222, 168, 66);
    uint32_t counter_text_col = NEORU_ARGB(255, 18, 18, 22);
    uint32_t label_col = NEORU_ARGB(255, 242, 238, 230);
    uint32_t shadow_col = NEORU_ARGB(170, 0, 0, 0);
    float alpha = 1.0f;
};

inline void NeoruDrawMiniHudBadge(
    const NeoruGp* gp,
    void* g,
    float x,
    float y,
    float w,
    float h,
    int active_count,
    const WCHAR* label_text,
    void* label_font,
    const NeoruMiniHudStyle* style = nullptr
) noexcept {
    if (gp == nullptr || !gp->initialized || g == nullptr ||
        !detail::IsFiniteCoord(x) || !detail::IsFiniteCoord(y) ||
        !detail::IsValidMin(w, 16.0f) || !detail::IsValidMin(h, 12.0f)) {
        return;
    }
    const NeoruMiniHudStyle st = (style != nullptr) ? *style : NeoruMiniHudStyle{};
    const float a = detail::ClampF(st.alpha, 0.0f, 1.0f);
    if (!detail::IsValidMin(a, 0.001f)) {
        return;
    }

    detail::ScopedPath pill(gp);
    if (!pill.InitRoundedRect(x, y, w, h, h * 0.5f)) {
        return;
    }

    {
        detail::ScopedBrush bg(gp);
        if (bg.CreateSolid(detail::ScaleArgbAlpha(st.bg_col, a))) {
            gp->FillPath(g, bg.get(), pill.get());
        }
    }
    {
        detail::ScopedPen border(gp);
        if (border.Create(detail::ScaleArgbAlpha(st.border_col, a), 1.2f)) {
            gp->DrawPath(g, border.get(), pill.get());
        }
    }

    const bool has_active = active_count > 0;
    const float dot_r = detail::ClampF(h * 0.16f, 3.0f, 6.0f);
    const float dot_cx = x + h * 0.45f;
    const float dot_cy = y + h * 0.5f;
    const uint32_t dot_col = has_active ? st.dot_active_col : st.dot_idle_col;

    if (has_active) {
        detail::ScopedBrush glow(gp);
        const float gr = dot_r * 1.7f;
        if (glow.CreateSolid(detail::ScaleArgbAlpha(dot_col, a * 0.35f))) {
            gp->FillEllipse(g, glow.get(), dot_cx - gr, dot_cy - gr, gr * 2.0f, gr * 2.0f);
        }
    }
    {
        detail::ScopedBrush dot(gp);
        if (dot.CreateSolid(detail::ScaleArgbAlpha(dot_col, a))) {
            gp->FillEllipse(g, dot.get(), dot_cx - dot_r, dot_cy - dot_r, dot_r * 2.0f, dot_r * 2.0f);
        }
    }

    const float badge_w = has_active ? detail::ClampF(h * 0.92f, 22.0f, 34.0f) : 0.0f;
    const float badge_h = h - 8.0f;
    if (has_active && badge_h > 6.0f) {
        const float bx = x + w - badge_w - 5.0f;
        const float by = y + 4.0f;
        detail::ScopedPath c_path(gp);
        detail::ScopedBrush c_bg(gp);
        if (c_path.InitRoundedRect(bx, by, badge_w, badge_h, badge_h * 0.5f) &&
            c_bg.CreateSolid(detail::ScaleArgbAlpha(st.counter_bg_col, a))) {
            gp->FillPath(g, c_bg.get(), c_path.get());
        }
        if (label_font != nullptr) {
            WCHAR count_buf[8];
            detail::FormatSmallCountW(active_count, count_buf, 8u);
            NeoruDrawTextShadow(
                gp, g, bx, by, badge_w, badge_h,
                count_buf, detail::ScaleArgbAlpha(st.counter_text_col, a), 0u, label_font, gp->sfCenter
            );
        }
    }

    if (label_text != nullptr && label_font != nullptr) {
        const float tx = dot_cx + dot_r + 8.0f;
        const float right_pad = has_active ? (badge_w + 10.0f) : 10.0f;
        const float tw = w - (tx - x) - right_pad;
        if (tw > 8.0f) {
            NeoruDrawTextShadow(
                gp, g, tx, y + 2.0f, tw, h - 4.0f,
                label_text,
                detail::ScaleArgbAlpha(st.label_col, a),
                detail::ScaleArgbAlpha(st.shadow_col, a),
                label_font,
                gp->sfLeft
            );
        }
    }
}

#endif  // _WIN32

}  // namespace neoru_wow

/* Top-level C-friendly aliases so both global and neoru_wow:: calls work */
using neoru_wow::NeoruParticle;
using neoru_wow::NeoruParticlePool;
using neoru_wow::NeoruPerfTelemetry;
using neoru_wow::NeoruRevealAnim;
using neoru_wow::NeoruSpring;

#ifdef _WIN32
using neoru_wow::NeoruDialStyle;
using neoru_wow::NeoruDrawDialGauge;
using neoru_wow::NeoruDrawLiquidFlask;
using neoru_wow::NeoruDrawMiniHudBadge;
using neoru_wow::NeoruDrawRuneRing;
using neoru_wow::NeoruDrawThemedToast;
using neoru_wow::NeoruDrawWaxSealToggle;
using neoru_wow::NeoruFlaskStyle;
using neoru_wow::NeoruMiniHudStyle;
using neoru_wow::NeoruRuneNode;
using neoru_wow::NeoruRuneRingStyle;
using neoru_wow::NeoruShellCache;
using neoru_wow::NeoruToastStyle;
using neoru_wow::NeoruWaxSealStyle;
#endif

#endif  // NEORU_WOW_FX_H
