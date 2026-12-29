// The two pedals in front of the amp that work in time: OCTA, a polyphonic octave box, and SLAP, a tape echo.
#pragma once

#include "MotionPedals.h"

#include <cstdint>
#include <vector>

namespace kahol
{
//==============================================================================
// OCTA. The guitar is cut into narrow bands, each so narrow that it holds about one partial. Doubling the angle of a band's
// rotating phasor plays that partial an octave up, halving it an octave down, with its loudness untouched. Every string of a chord is
// moved on its own, nothing has to find the pitch, and nothing glitches. The bands run at about 12 kHz, which is all they need.
// Halving an angle leaves two answers half a turn apart. A band keeps to its own answer from sample to sample, and a
// band that only hears the skirt of a stronger neighbour takes the neighbour's, or the two would cancel.
struct OctaveBank
{
    static constexpr int Bands = 56, Side = 6;                                  // Side: half the length of the rate filters, in slow samples

    void prepare (double sampleRate)
    {
        step = std::max (1, (int) std::lround (sampleRate / 12000.0));
        const double rate = sampleRate / step, pi = 3.14159265358979323846;
        taps = 2 * Side * step;
        fir.assign ((size_t) taps, 0.0f); in.assign ((size_t) taps, 0.0f);
        double sum = 0;
        for (int i = 0; i < taps; ++i)
        {
            const double t = (i - 0.5 * (taps - 1)) / step, s = std::abs (t) < 1.0e-9 ? 1.0 : std::sin (pi * 0.92 * t) / (pi * 0.92 * t);
            const double win = 0.42 + 0.5 * std::cos (pi * t / Side) + 0.08 * std::cos (2 * pi * t / Side);
            fir[(size_t) i] = (float) (s * win); sum += s * win;
        }
        for (auto& v : fir) v = (float) (v / sum);

        const double bend_ = 420.0, lo = 48.0, hi = 2650.0, w0 = std::log (1 + lo / bend_), w1 = std::log (1 + hi / bend_), dw = (w1 - w0) / (Bands - 1);
        for (int k = 0; k < Bands; ++k)
        {
            const double f = bend_ * (std::exp (w0 + dw * k) - 1), width = 0.62 * dw * (f + bend_), r = std::exp (-2 * pi * width / rate);
            pr[k] = (float) (r * std::cos (2 * pi * f / rate)); pi_[k] = (float) (r * std::sin (2 * pi * f / rate));
            g[k] = (float) ((1 - r) * (1 - r));
            tr[k] = (float) std::cos (pi * f / rate); ti[k] = (float) std::sin (pi * f / rate);     // half of one sample's turn
        }
        clear();
    }
    void clear() noexcept
    {
        std::fill (in.begin(), in.end(), 0.0f); std::fill (slow, slow + 2 * Side, 0.0f);
        for (int k = 0; k < Bands; ++k) { ar[k] = ai[k] = br[k] = bi[k] = hi_[k] = 0; hr[k] = 1; mag[k] = 0; }
        at = count = head = 0;
    }

    // sub and up are the levels of the two octaves in what comes back
    inline float tick (float x, float sub, float up) noexcept
    {
        in[(size_t) at] = x;
        if (++at >= taps) at = 0;
        if (++count >= step)
        {
            count = 0;
            double s = 0;
            for (int i = 0, j = at; i < taps; ++i) { s += fir[(size_t) i] * in[(size_t) j]; if (++j >= taps) j = 0; }
            slow[head] = octaves ((float) s, sub, up);
            head = (head + 1) % (2 * Side);
        }
        float y = 0;
        for (int i = 0, j = head; i < 2 * Side; ++i) { y += slow[j] * fir[(size_t) ((2 * Side - 1 - i) * step + count)]; if (++j >= 2 * Side) j = 0; }
        return y * (float) step;
    }

private:
    float octaves (float x, float sub, float up) noexcept
    {
        float ur[Bands], ui[Bands];
        for (int k = 0; k < Bands; ++k)
        {
            const float a = pr[k] * ar[k] - pi_[k] * ai[k] + x, b = pr[k] * ai[k] + pi_[k] * ar[k];
            ar[k] = a; ai[k] = b;
            const float c = pr[k] * br[k] - pi_[k] * bi[k] + a, d = pr[k] * bi[k] + pi_[k] * br[k] + b;
            br[k] = c; bi[k] = d;
            const float m = std::sqrt (c * c + d * d) + 1.0e-20f;
            ur[k] = c / m; ui[k] = d / m; mag[k] = m * g[k];
        }
        float high = 0, low = 0;
        for (int k = 0; k < Bands; ++k) high += mag[k] * (ur[k] * ur[k] - ui[k] * ui[k]);
        if (sub > 0.0f)
            for (int k = 0; k < Bands; ++k)
            {
                float r = std::sqrt (std::max (0.0f, 0.5f * (1.0f + ur[k]))), i = std::sqrt (std::max (0.0f, 0.5f * (1.0f - ur[k])));
                if (ui[k] < 0.0f) i = -i;
                // where the phasor should be now: turned on from its own last place, or beside a clearly stronger neighbour
                float wr = hr[k] * tr[k] - hi_[k] * ti[k], wi = hr[k] * ti[k] + hi_[k] * tr[k];
                if (k > 0 && mag[k - 1] > 1.5f * mag[k] && (k + 1 >= Bands || mag[k - 1] >= mag[k + 1])) { wr = hr[k - 1]; wi = hi_[k - 1]; }
                else if (k + 1 < Bands && mag[k + 1] > 1.5f * mag[k]) { wr = hr[k + 1] * tr[k + 1] - hi_[k + 1] * ti[k + 1]; wi = hr[k + 1] * ti[k + 1] + hi_[k + 1] * tr[k + 1]; }
                if (r * wr + i * wi < 0.0f) { r = -r; i = -i; }
                hr[k] = r; hi_[k] = i;
                low += mag[k] * r;
            }
        return 2.2f * up * high + 2.0f * sub * low;
    }

    int step = 16, taps = 192, at = 0, count = 0, head = 0;
    std::vector<float> fir, in;
    float slow[2 * Side] {};
    float pr[Bands] {}, pi_[Bands] {}, g[Bands] {}, tr[Bands] {}, ti[Bands] {};
    float ar[Bands] {}, ai[Bands] {}, br[Bands] {}, bi[Bands] {}, hr[Bands] {}, hi_[Bands] {}, mag[Bands] {};
};

//==============================================================================
// SLAP: a solid-state tape echo. What goes round is the tape: it is recorded with the highs lifted, bends softly, and is played back with
// the highs taken down again, a small bump in the lows and a little less top each time. The transport drifts the way a worn one does. Up to
// about 8 REPEATS die away; at the end of the knob the echo feeds itself, held by the tape. Moving TIME slides the head, so the pitch bends.
struct SlapEcho
{
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        int n = 1; while (n < (int) (sr * 0.6)) n <<= 1;
        tape.assign ((size_t) n, 0.0f); mask = n - 1;
        const auto one = [this] (double hz) { return 3.14159265358979 * hz / sr; };
        wLow = one (75.0); wShelf = one (1800.0); wBump = one (150.0); wTop = one (4600.0);
        slew = 1.0 - std::exp (-1.0 / (0.09 * sr));
        clear();
    }
    void clear() noexcept
    {
        std::fill (tape.begin(), tape.end(), 0.0f); w = 0; now = -1;
        for (auto* c : { &low, &shelfIn, &shelfOut, &bump, &top1, &top2 }) c->clear();
        drift = noise = 0;
    }

    // returns the echoes alone; x and the echoes are in volts
    inline double tick (double x, double seconds, double repeats) noexcept
    {
        if (now < 0) now = seconds;
        now += slew * (seconds - now);
        turn += 1.0 / sr; if (turn >= 100.0) turn -= 100.0;
        if ((++slowTick & 63) == 0)
        {
            seed = seed * 1664525u + 1013904223u;
            noise += 0.004 * ((double) seed / 2147483648.0 - 1.0 - noise);         // a slow wander besides the turning parts
            const double t = 6.283185307179586 * turn;
            goal = 0.00030 * std::sin (0.7 * t) + 0.00006 * std::sin (5.3 * t) + 0.000012 * std::sin (26.0 * t) + 0.0035 * noise;
        }
        drift += (goal - drift) * (1.0 / 64.0);

        const double back = std::max (2.0, (now + drift) * sr), at = (double) w - back + (double) (mask + 1);
        const int i = (int) at; const double f = at - i;
        const double a = tape[(size_t) (i & mask)], b = tape[(size_t) ((i + 1) & mask)];
        double y = a + f * (b - a);
        shelfOut.tick (y, wShelf); y = shelfOut.lp + 0.5 * shelfOut.hp;
        bump.tick (y, wBump); y += 0.12 * bump.lp;
        top1.tick (y, wTop); top2.tick (top1.lp, wTop); y = top2.lp;

        low.tick (x + repeats * y, wLow);
        shelfIn.tick (low.hp, wShelf);
        const double rec = shelfIn.lp + 2.0 * shelfIn.hp;
        tape[(size_t) w] = (float) (bend (rec + 0.02 * rec * rec, 1.6));
        w = (w + 1) & mask;
        return y;
    }
private:
    double sr = 192000, wLow = 0, wShelf = 0, wBump = 0, wTop = 0, slew = 1, now = -1, turn = 0, goal = 0, drift = 0, noise = 0;
    std::uint32_t seed = 1; int slowTick = 0, w = 0, mask = 0;
    std::vector<float> tape;
    Corner low, shelfIn, shelfOut, bump, top1, top2;
};
} // namespace kahol
