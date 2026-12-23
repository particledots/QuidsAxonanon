// The four stages and the loop, plain C++17, no dependencies.
//
// Everything here is counted in whole numbers (one volt = 2^30), never in floating point. A chaotic loop turns the smallest
// rounding difference into different notes; whole numbers have none, so Apple Silicon, Intel and any compiler agree exactly.
//
//   Order         a 4017 counter closes four sample switches in turn: stage 1 takes a new value, then stages 2, 3 and 4 copy the
//                 one before, one clock apart (the module's schematic, page 3 of its build guide). "Classic" is our own: every
//                 stage moves on at every step.
//   Into stage 1  the inputs + Linear x stage 4 + the nonlinear push of stage 4, limited to +-10 V.
//   Nonlinear     the diode formula of Michael Hetrick's VCV Rack version (github.com/mhetrick/nonlinearcircuits,
//                 src/SquidAxon.cpp, public domain, CC0): nothing below a threshold, then a rising push the other way, level at
//                 6.3 V. The module's schematic draws another shape (it acts on small voltages and levels off); see the README.

#pragma once

#include <cstdint>

namespace quids
{
    using Volt = std::int64_t;                                       // one volt = kVolt
    inline constexpr Volt kVolt = (Volt) 1 << 30;
    inline constexpr Volt kLimit = 10 * kVolt;                       // the stages hold -10 V to +10 V
    inline constexpr int kStages = 4;

    inline constexpr Volt limit (Volt v, Volt most) { return v > most ? most : (v < -most ? -most : v); }

    // The nonlinear push for a voltage in stage 4. knob 0..100 % is a gain of 2/3 to 4 before the diodes: (20 + knob) / 30. At 0 %
    // even 10 V stays below the threshold, so 0 % is exactly off and the push begins right above it.
    inline constexpr Volt push (Volt stage4, int knob)
    {
        const Volt size = stage4 < 0 ? -stage4 : stage4;
        const Volt over = size * (20 + knob) / 300 - kVolt * 667 / 1000;          // |x * gain| / 10 - 0.667
        if (over <= 0) return 0;
        const Volt q = over >= kVolt / 2 ? kVolt : 2 * over;                      // by q = 0.863 the push has reached its end
        const Volt raw = ((q * q) >> 30) * 12109356 / 1000000;                    // 0.0432477 * 28 * 10
        const Volt back = (raw > 9 * kVolt ? 9 * kVolt : raw) * 7 / 10;
        return stage4 < 0 ? back : -back;
    }

    inline constexpr Volt intoStage1 (Volt input, Volt stage4, int linear, int nonlinear)
    {
        return limit (input + stage4 * linear / 100 + push (stage4, nonlinear), kLimit);
    }

    struct Stages
    {
        Volt v[kStages] = {};
        bool filled[kStages] = {};                                   // empty after a restart, until a value arrives

        void clear() { *this = Stages(); }
        // One step. n counts from the restart. enters: whether `input` is a value at all (with Source Keys and no key it is not).
        // Returns the stages that moved, one bit each.
        unsigned step (std::int64_t n, bool classic, bool enters, Volt input, int linear, int nonlinear)
        {
            const int k = classic ? 0 : (int) (n & 3);
            const Volt back = filled[3] ? v[3] : 0;
            if (classic) for (int i = kStages - 1; i > 0; --i) { v[i] = v[i - 1]; filled[i] = filled[i - 1]; }
            else if (k > 0) { v[k] = v[k - 1]; filled[k] = filled[k - 1]; return 1u << k; }
            filled[0] = enters;
            v[0] = enters ? intoStage1 (input, back, linear, nonlinear) : 0;
            return classic ? 0xFu : 1u;
        }
    };

    // ---- our own sources (the module has input jacks) -----------------------------------------------------------------
    enum Shape { shapeSine, shapeTriangle, shapeSawUp, shapeSawDown, shapeSquare, kNumShapes };

    // sin (90 degrees * t) for t = 0..1 (1 = 2^30), good to a ten-millionth: the series up to t^11.
    inline constexpr Volt quarterSine (Volt t)
    {
        const Volt s = (t * t) >> 30;
        Volt r = -3864;
        r = 172272 + ((r * s) >> 30);
        r = -5026995 + ((r * s) >> 30);
        r = 85569306 + ((r * s) >> 30);
        r = -693598668 + ((r * s) >> 30);
        r = 1686629713 + ((r * s) >> 30);
        const Volt y = (r * t) >> 30;
        return y > kVolt ? kVolt : y;
    }

    // -1..1 (1 = 2^30) at the place num / den in the cycle, 0 <= num < den.
    inline constexpr Volt shapeAt (int shape, std::int64_t num, std::int64_t den)
    {
        const Volt p = num * 4 * kVolt / den;                        // 0..4: which quarter, and how far into it
        switch (shape)
        {
            case shapeSine:
                return p < kVolt ? quarterSine (p) : p < 2 * kVolt ? quarterSine (2 * kVolt - p)
                     : p < 3 * kVolt ? -quarterSine (p - 2 * kVolt) : -quarterSine (4 * kVolt - p);
            case shapeTriangle: return p < kVolt ? p : p < 3 * kVolt ? 2 * kVolt - p : p - 4 * kVolt;
            case shapeSawUp:    return p / 2 - kVolt;
            case shapeSawDown:  return kVolt - p / 2;
            case shapeSquare:   return p < 2 * kVolt ? kVolt : -kVolt;
            default:            return 0;
        }
    }

    // Random: a fixed series, the n-th new value after a restart. -1..1.
    inline constexpr Volt randomAt (std::int64_t n)
    {
        std::uint64_t z = (std::uint64_t) (n + 1) * (std::uint64_t) 0x9E3779B97F4A7C15u + (std::uint64_t) 0x5155494453u;
        z = (z ^ (z >> 30)) * (std::uint64_t) 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * (std::uint64_t) 0x94D049BB133111EBu;
        z ^= z >> 31;
        return (Volt) (z >> 33) - kVolt;
    }
}
