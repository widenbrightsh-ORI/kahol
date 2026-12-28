// The pedals with something moving inside, in front of the amp: CRY, SWEEP, PHASE and VIBE. Each one follows its classic circuit: the
// wah is solved from its parts, the others from their stages (known capacitors and resistors) and from how their moving part
// behaves, be it a light-dependent resistor, a transistor used as a resistor, or a small lamp. Signals are in volts
// (OpenDrive::kVolts per engine unit).
#pragma once

#include "DrivePedals.h"

namespace kahol
{
// First-order corner whose frequency may move every sample. After tick, lp and hp hold the two halves of the input.
struct Corner
{
    double z = 0, lp = 0, hp = 0;
    void clear() noexcept { z = lp = hp = 0; }
    inline void tick (double x, double w) noexcept               // w: pi times the corner over the sample rate
    {
        const double v = (x - z) * (w / (1.0 + w));
        lp = z + v; z = lp + v; hp = x - lp;
    }
};

inline double bend (double x, double limit) noexcept { const double u = x / limit; return x / std::sqrt (1.0 + u * u); }

//==============================================================================
// CRY: the two-transistor wah. The second transistor feeds the rocker's share of the output back through a capacitor, which makes that
// capacitor look up to thirty times bigger to the coil: that is what moves the peak, and why the heel is not just lower but
// also narrower and louder than the toe. The first transistor is solved complete, so hard picking growls at the peak.
struct WahCircuit
{
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate; now = -1.0f; q = -1.0f;
        set (0.5f, 0.5f);
        clear();
    }
    // rocker 0 is the heel. peak 0.5 is the stock resistor across the coil, more of it is the well-known "vocal" change.
    void set (float rocker, float peak) noexcept
    {
        if (std::fabs (rocker - now) < 1.0e-4f && std::fabs (peak - q) < 1.0e-4f) return;
        now = rocker; q = peak;
        const double w = 0.0005 + 0.999 * audioTaper (1.0 - rocker), track = 100e3;
        auto& n = net;                                   // nodes: 0 input, 1 base, 2 coil, 3 collector, 4 top of the rocker (output), 5 its wiper, 6 the feedback
        n.begin();
        n.res (n.Drv, 0, 68e3); n.cap (0, 1, 10e-9, sr); n.res (1, 2, 1500.0);
        n.ind (2, n.Gnd, 0.5, sr); n.res (2, n.Gnd, 33e3 * std::pow (3.3, 2.0 * peak - 1.0));
        n.res (3, n.Gnd, 22e3); n.res (3, n.Gnd, 470e3); n.cap (3, 4, 0.22e-6, sr);
        n.res (4, 5, track * (1.0 - w)); n.res (5, n.Gnd, track * w);
        n.res (6, n.Gnd, 10e3); n.source (6, 5, 6, 0.02); n.cap (2, 6, 10e-9, sr);
        n.finish();
        slope = n.inv[1][3] + n.inv[1][1] / kBeta + kRe * (1.0 + 1.0 / kBeta);
    }
    void clear() noexcept { net.clear(); u = 0; }

    inline double tick (double x) noexcept
    {
        net.pre(); net.solve (x);
        const double open = net.v[1];
        for (int k = 0; k < 10; ++k)
        {
            const double e = kRest * std::exp (u / kThermal);
            const double du = (open - slope * (e - kRest) - u) / (1.0 + slope * e / kThermal);
            u += du > 0.06 ? 0.06 : du;
            if (std::fabs (du) < 1.0e-5) break;
        }
        double i = kRest * (std::exp (u / kThermal) - 1.0);
        i = std::min (i, (kCollector - 0.3 + net.v[3]) / net.inv[3][3]);              // the collector cannot go below the emitter
        net.inject (3, -i); net.inject (1, -i / kBeta);
        net.commit (x);
        return net.v[4];
    }

private:
    static constexpr double kRe = 510.0, kBeta = 500.0, kRest = 0.224e-3, kCollector = 4.07;   // emitter resistor, gain, resting current and voltage
    double sr = 192000, slope = 1, u = 0;
    float now = -1, q = -1;
    LinearNet<7, 3, 1> net;
};

//==============================================================================
// SWEEP: an envelope filter built like the big one of the early seventies. A state-variable filter whose two integrators are set
// by light-dependent resistors, lit by a lamp that follows the picking. The resistors answer quickly to light and slowly, ever
// more slowly, to dark: the filter snaps open with the pick and closes with a long tail, which is the vowel sound.
struct SweepFilter
{
    void prepare (double sampleRate) noexcept { sr = sampleRate; set (0.55f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f); clear(); }
    // down, fast, high and the voice (0 low-pass, 1 band-pass) may stand between their ends while a switch glides
    void set (float sens, float peak, float down, float high, float fast, float voice) noexcept
    {
        gain = 0.8 * std::pow (30.0, (double) sens);
        res = 1.0 / (1.1 * std::pow (8.5, (double) peak));
        dir = down; band = voice;
        lowest = 105.0 * std::pow (2.2, (double) high);                          // the range switch swaps the integrator capacitors, 4 nF for 1.8
        smooth = 1.0 - std::exp (-1.0 / ((0.022 - 0.016 * fast) * sr));
        rise = 1.0 / ((0.007 - 0.0045 * fast) * sr);
        fall = 1.0 / ((0.22 - 0.155 * fast) * sr);
        out = std::pow (res, 0.25) * 1.18;
    }
    void clear() noexcept { env = 0; cell = dir > 0.5 ? 1.0 : 0.0; s1 = s2 = 0; }

    inline double tick (double x) noexcept
    {
        env += smooth * (std::fabs (x) * gain - env);
        const double led = env > 0.05 ? (env - 0.05) / (0.55 + env) : 0.0;         // the lamp needs a little to start, and its driver runs out
        const double light = led + dir * (1.0 - 2.0 * led);
        cell += (light > cell ? rise : fall * (0.35 + 1.6 * cell)) * (light - cell);
        const double g = 3.14159265358979 * lowest * (1.0 + 24.0 * cell) / sr;       // conductance follows light, so does the corner

        const double a = 1.0 / (1.0 + g * (g + res)), h = (x - (res + g) * s1 - s2) * a;
        const double b = bend (g * h + s1, 3.8), l = g * b + s2;                     // the op amps hold about four volts: a loud peak growls instead of ringing on
        s1 = g * h + b; s2 = g * b + l;
        return out * (l + band * (3.2 * b * std::sqrt (res * 2.0) + 0.2 * l - l));
    }

private:
    double sr = 192000, gain = 1, res = 1, dir = 0, band = 0, lowest = 105, smooth = 1, rise = 1, fall = 1, out = 1;
    double env = 0, cell = 0, s1 = 0, s2 = 0;
};

//==============================================================================
// PHASE: four all-pass stages of 47 nF, each tuned by a field-effect transistor beside 24 kohm. The transistors are swept by a
// triangle and open in proportion to it, so the two notches rush through the lows and linger on top. They are not perfect
// resistors either: a loud signal shifts them within the wave, a soft grit that belongs to the sound.
// REGEN is the resistor the later version of the pedal added, from the last stage back into the second. Half way is that version, zero the first one.
struct PhaserStages
{
    void prepare (double sampleRate) noexcept { sr = sampleRate; kSmooth = 1.0 - std::exp (-1.0 / (0.004 * sr)); set (0.7f, 0.35f); clear(); }
    void set (float depth, float regen) noexcept
    {
        top = 0.14 + 0.30 * depth; bottom = 0.14 - 0.17 * depth;
        back = regen < 0.5f ? 0.84 * regen : 0.42 + 0.76 * (regen - 0.5);
    }
    void clear() noexcept { for (auto& s : st) s.clear(); last = 0; gate = 0.14; }

    // phase: 0 to 1 through one turn of the sweep
    inline double tick (double x, double phase) noexcept
    {
        const double tri = phase < 0.5 ? 2.0 * phase : 2.0 - 2.0 * phase;
        gate += kSmooth * (bottom + (top - bottom) * tri - gate);
        const double k = 0.5 / (47e-9 * sr);                                        // pi f / sr, with f = conductance / (2 pi C)
        double v = x;
        for (int i = 0; i < 4; ++i)
        {
            const double over = gate + 0.004 * (i - 1.5) - 0.4 * st[i].hp;             // four transistors are never quite alike
            const double on = 0.5 * (over + std::sqrt (over * over + 4.0e-4));        // shuts softly
            st[i].tick (v, k * (1.0 / 24e3 + 2.5e-3 * on));
            v = st[i].hp - st[i].lp;
            if (i == 1) v = bend (v - back * last, 3.8);
        }
        last = v;
        return 0.5 * (x + v);
    }

private:
    double sr = 192000, top = 0.35, bottom = 0, back = 0, last = 0, gate = 0, kSmooth = 1;
    Corner st[4];
};

//==============================================================================
// VIBE: four stages with very different capacitors, so instead of clean notches the whole range throbs, all tuned by light cells
// around one small lamp. The filament heats fast and cools slowly, and the cells do the same with the light: the wave comes out
// lopsided, and at high SPEED the lamp cannot keep up and the sweep gets shallower. Stage gains are the measured ones.
struct VibeStages
{
    void prepare (double sampleRate) noexcept { sr = sampleRate; set (0.6f); clear(); }
    void set (float intensity) noexcept { swing = 0.5 * intensity; }
    void clear() noexcept { for (auto& s : st) s.clear(); heat = 0.45; for (auto& c : cell) c = 0.2; tickNo = 0; hx = hy = 0; move(); }

    // wave: the oscillator, -1 to 1. vibrato: 0 mixes the dry sound in, 1 plays the shifted sound alone.
    inline double tick (double x, double wave, double vibrato) noexcept
    {
        if (++tickNo >= kStep)
        {
            tickNo = 0;
            const double power = std::max (0.0, 0.5 + swing * wave), dt = kStep / sr;
            heat += dt * (4.0 + 30.0 * heat) * (power - heat);
            const double light = std::pow (std::max (heat, 0.0), 2.4);
            static constexpr double quick[4] = { 1.0, 0.85, 1.15, 0.95 };
            for (int i = 0; i < 4; ++i)
                cell[i] += dt * quick[i] * (light > cell[i] ? 110.0 : 16.0 + 45.0 * cell[i]) * (light - cell[i]);
            move();
        }
        const double in = bend (x + 0.05 * x * x, 2.2);                              // the preamp: three transistors, a little warmth
        hy = 0.9995 * (hy + in - hx); hx = in;
        double v = hy;
        static constexpr double through[4] = { 1.01, 0.98, 0.97, 0.95 }, inverted[4] = { 1.11, 1.09, 1.10, 1.09 };
        for (int i = 0; i < 4; ++i) { st[i].tick (v, w[i]); v = bend (through[i] * st[i].hp - inverted[i] * st[i].lp, 3.5); }
        return hy * 0.5 * (1.0 - vibrato) + v * (0.5 + 0.12 * vibrato);
    }

private:
    static constexpr int kStep = 16;
    void move() noexcept
    {
        static constexpr double farad[4] = { 15e-9, 220e-9, 470e-12, 4.7e-9 }, bright[4] = { 12.7e3, 6.9e3, 7.7e3, 6.2e3 };
        for (int i = 0; i < 4; ++i)
            w[i] = std::min (0.5 / (farad[i] * sr * (4.7e3 + bright[i] / std::max (cell[i], 0.004))), 1.0);
    }
    double sr = 192000, swing = 0.3, heat = 0.45, cell[4] {}, w[4] {}, hx = 0, hy = 0;
    int tickNo = 0;
    Corner st[4];
};
} // namespace kahol
