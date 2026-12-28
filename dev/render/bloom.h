// Prototype of the shimmer as a pedal of its own, for choosing a character by ear. Not part of the plugin yet.
//
// Guitar in, wet stereo out:
//   1. Swell: short-time spectrum. Every bin's loudness rises slowly and falls slower than the string does, so each note of a chord
//      swells in by itself, without its pick, and a held note keeps growing. Bins between the partials (pick, squeaks) are left out.
//      The phase stays the guitar's own, so bends and vibrato carry over.
//   2. The swell is played at pitch, an octave up (phase doubled) and, if wanted, an octave down (OctaveBank).
//   3. Ensemble: several copies, each drifting a few cents on its own path, spread over the stereo picture.
//   4. A 16-line reverb. A little of its tail goes round through the octave again, darker and softer each time.
//   5. The hand: how hard the strings are played sets, slowly, how much of the octave and how much top there is. A fresh pick
//      also pushes the tail back and shortens it for a moment; once the hand is lifted it rings at full length.
#pragma once
#include "KaholDSP.h"
#include <array>

namespace kahol
{
struct BloomVoice
{
    float unison, up, down;          // levels of the three registers
    float bloom;                     // seconds for a note to come in
    float hold;                      // seconds the swell takes to fall once the string gets quieter
    float drift, vib;                // cents: slow wander of every copy, and a player's vibrato on top
    float lowCut, soft, hard;        // Hz: low cut, and the top end for gentle and for hard playing
    float t60, tailTop, tailLow;     // seconds at mid frequencies, Hz where the tail gets shorter, share of the decay kept in the lows
    float again;                     // how much of the tail goes up another octave
    float touch;                     // dB the octave loses when played gently
    float duck;                      // dB the whole thing steps back at a fresh pick
    float rich;                      // dB of lift for the upper partials before the swell: more bow, more air
    float level;
};
//                              uni   up    down  bloom hold  drift vib  lowCut soft  hard   t60   top   low   again touch duck  rich level
static const BloomVoice kStringsBloom { .55f, .80f, 0.0f, .40f, 1.8f, 5.0f, 2.5f, 170, 1700, 4000,  7.0f, 3400, .75f, .12f, 8, 2.5f, 5.0f, 2.0f };
static const BloomVoice kAirBloom     { .10f, 1.0f, 0.0f, .60f, 2.4f, 4.0f, 0.0f, 380, 2600, 6000, 10.0f, 5400, .60f, .34f, 9, 3.0f, 6.5f, 2.6f };
static const BloomVoice kDeepBloom    { .85f, .45f, .42f, .90f, 3.0f, 4.0f, 0.0f,  75, 1000, 2300, 12.0f, 2000, .70f, .06f, 7, 2.0f, 2.0f, 2.0f };

// Slow, never repeating wander between -1 and 1: three sines whose rates share no simple ratio.
struct Wander
{
    double a = 0, b = 0, c = 0, ia = 0, ib = 0, ic = 0;
    void prepare (double rate, double hz, double seed) { a = seed; b = seed * 2.3; c = seed * 4.1; const double w = 2 * kPi * hz / rate; ia = w; ib = w * 1.618; ic = w * 0.427; }
    float tick() noexcept { a += ia; b += ib; c += ic; return (float) (0.45 * std::sin (a) + 0.25 * std::sin (b) + 0.30 * std::sin (c)); }
};

struct DriftLine
{
    std::vector<float> d; int mask = 0, w = 0;
    void prepare (int len) { int n = 1; while (n < len + 8) n <<= 1; d.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void write (float x) noexcept { d[(size_t) w] = x; w = (w + 1) & mask; }
    float read (float delay) const noexcept                                     // four-point, so the top does not flutter as it moves
    {
        const float pos = (float) w - delay + (float) (mask + 1); const int i = (int) pos; const float f = pos - (float) i;
        const float a = d[(size_t) ((i - 1) & mask)], b = d[(size_t) (i & mask)], c = d[(size_t) ((i + 1) & mask)], e = d[(size_t) ((i + 2) & mask)];
        return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
};

// Steps 1 and 2.
struct SwellBank
{
    int N = 4096, H = 512, fill = 0; double rate = 48000;
    float rise = 0.1f, fall = 0.01f, drop = 0.1f, norm = 1;
    std::vector<float> in, outA, outB, win, re, im, yr, yi, mag, slow;
    void prepare (double sr, float bloom, float hold)
    {
        rate = sr; N = sr > 140000 ? 16384 : (sr > 70000 ? 8192 : 4096); H = N / 8;
        for (auto* v : { &in, &outA, &outB, &win, &re, &im, &yr, &yi, &mag, &slow }) v->assign ((size_t) N, 0.0f);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));
        norm = (1.0f / 3.0f) / (float) N; fill = 0;
        auto per = [&] (float t) { return 1.0f - (float) std::exp (-H / (sr * t)); };
        rise = per (bloom); fall = per (hold); drop = per (0.18f);
    }
    void tick (float x, float& same, float& octave) noexcept
    {
        in[(size_t) (N - H + fill)] = x; same = outA[(size_t) fill]; octave = outB[(size_t) fill];
        if (++fill == H) { fill = 0; frame(); }
    }
    void frame() noexcept
    {
        const int half = N / 2;
        for (int i = 0; i < N; ++i) { re[(size_t) i] = in[(size_t) i] * win[(size_t) i]; im[(size_t) i] = 0; }
        fftInPlace (re, im, false);
        for (int k = 0; k < half; ++k) mag[(size_t) k] = std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]) + 1.0e-12f;
        const float quiet = 3.0e-5f * (float) N;                                // about -84 dBFS a partial: under it a bin only holds noise
        for (int k = 3; k < half - 3; ++k)
        {
            // a partial is a hill four bins wide; what stands no higher than its surroundings is noise and stays out
            const float m = mag[(size_t) k];
            const float top = std::max ({ m, mag[(size_t) k - 1], mag[(size_t) k + 1] });
            const float side = 0.5f * (mag[(size_t) k - 3] + mag[(size_t) k + 3]) + quiet;
            const float tonal = clampf ((top / side - 1.2f) * 0.8f, 0.0f, 1.0f);
            const float want = m * tonal;
            float& s = slow[(size_t) k];
            if (want > s) s += rise * (want - s);
            else s += (m > 0.03f * s && m > quiet ? fall : drop) * (want - s);   // the string is gone: let go, the reverb carries on
        }
        for (int pass = 0; pass < 2; ++pass)
        {
            std::fill (yr.begin(), yr.end(), 0.0f); std::fill (yi.begin(), yi.end(), 0.0f);
            for (int k = 3; k < half - 3; ++k)
            {
                const float s = slow[(size_t) k]; if (s < 1.0e-9f) continue;
                const float ur = re[(size_t) k] / mag[(size_t) k], ui = im[(size_t) k] / mag[(size_t) k];
                if (pass == 0) { yr[(size_t) k] = s * ur; yi[(size_t) k] = s * ui; continue; }
                if (2 * k + 1 >= half) break;
                const float dr = ur * ur - ui * ui, di = 2 * ur * ui, mm = 0.5f * (s + slow[(size_t) k + 1]);
                yr[(size_t) (2 * k)] = s * dr; yi[(size_t) (2 * k)] = s * di;
                yr[(size_t) (2 * k + 1)] = -mm * dr; yi[(size_t) (2 * k + 1)] = -mm * di;
            }
            for (int k = 1; k < half; ++k) { yr[(size_t) (N - k)] = yr[(size_t) k]; yi[(size_t) (N - k)] = -yi[(size_t) k]; }
            fftInPlace (yr, yi, true);
            auto& out = pass == 0 ? outA : outB;
            // fftInPlace leaves the inverse unscaled; the octave comes out 1.2 dB hot
            const float g = norm * (pass == 0 ? 1.0f : 0.871f);
            std::copy (out.begin() + H, out.end(), out.begin()); std::fill (out.end() - H, out.end(), 0.0f);
            for (int i = 0; i < N; ++i) out[(size_t) i] += yr[(size_t) i] * win[(size_t) i] * g;
        }
        std::copy (in.begin() + H, in.end(), in.begin());
    }
};

// Step 4.
struct WideTail
{
    static constexpr int K = 16;
    DriftLine line[K], ap[2][4]; float len[K] {}, g[K] {}, lp[K] {}, lo[K] {}, apLen[2][4] {}, damp = 0, low = 0, lowKeep = 1, depth = 0; Wander wan[K], apWan[2][4];
    void prepare (double sr, float t60, float top, float lowShare)
    {
        static const float ms[K] = { 61.3f, 67.1f, 73.9f, 79.7f, 86.3f, 92.9f, 100.7f, 107.9f, 115.3f, 123.7f, 131.9f, 140.3f, 149.9f, 159.1f, 170.3f, 181.7f };
        depth = (float) (0.00045 * sr);
        for (int k = 0; k < K; ++k)
        {
            len[k] = (float) (ms[k] * 0.001 * sr); line[k].prepare ((int) (len[k] + 3 * depth)); lp[k] = lo[k] = 0;
            g[k] = (float) std::pow (10.0, -3.0 * ms[k] * 0.001 / t60); wan[k].prepare (sr, 0.10 + 0.017 * k, 1.7 * k + 0.4);
        }
        static const float am[2][4] = { { 7.7f, 13.1f, 23.9f, 41.3f }, { 8.9f, 14.3f, 21.7f, 44.9f } };
        for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) { apLen[s][i] = (float) (am[s][i] * 0.001 * sr); ap[s][i].prepare ((int) (apLen[s][i] + 3 * depth)); apWan[s][i].prepare (sr, 0.23 + 0.05 * i, 3.1 * i + s); }
        yield (0);
        damp = (float) std::exp (-2 * kPi * top / sr); low = 1.0f - (float) std::exp (-2 * kPi * 220.0 / sr); lowKeep = lowShare;
        // lowShare is the share of the decay time kept under 220 Hz; per line that is a little extra loss
        for (int k = 0; k < K; ++k) lowG[k] = (float) std::pow (10.0, -3.0 * ms[k] * 0.001 / t60 * (1.0 / lowShare - 1.0));
    }
    // 0 lets the tail ring as long as it can, 1 makes it fade three times as fast: old chords clear out of the way of new ones
    void yield (float amount) noexcept { for (int k = 0; k < K; ++k) extra[k] = std::pow (g[k], 2.0f * amount); }
    float lowG[K] {}, extra[K] {};
    void tick (float l, float r, float& outL, float& outR) noexcept
    {
        float x[2] = { l, r };
        for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i)
        {
            const float d = ap[s][i].read (apLen[s][i] + 0.5f * depth * apWan[s][i].tick()), y = d - 0.62f * x[s]; ap[s][i].write (x[s] + 0.62f * y); x[s] = y;
        }
        float o[K];
        for (int k = 0; k < K; ++k)
        {
            const float v = g[k] * extra[k] * line[k].read (len[k] + depth * wan[k].tick());
            lp[k] = v + damp * (lp[k] - v); lo[k] += low * (lp[k] - lo[k]);
            o[k] = lp[k] - (1.0f - lowG[k]) * lo[k];
        }
        outL = outR = 0;
        for (int k = 0; k < K; k += 2) { const float sg = (k & 4) ? -0.35f : 0.35f; outL += sg * o[k]; outR += sg * o[k + 1]; }
        for (int h = 1; h < K; h <<= 1) for (int i = 0; i < K; i += 2 * h) for (int j = i; j < i + h; ++j) { const float a = o[j], b = o[j + h]; o[j] = a + b; o[j + h] = a - b; }
        for (int k = 0; k < K; ++k) line[k].write (0.25f * o[k] + 0.35f * x[k & 1] * ((k & 2) ? -1.0f : 1.0f));
    }
};

struct Bloom
{
    static constexpr int V = 6;
    BloomVoice v = kStringsBloom; double sr = 48000;
    SwellBank swell; OctaveBank below; DriftLine reg[2]; Wander wan[V], breath[V]; double vib[V] {}; WideTail tail;
    float base[V] {}, panL[V] {}, panR[V] {};
    Biquad hpIn, rich, lpAgain, hpL, hpR, dipL, dipR, topL, topR, topL2, topR2; float back = 0, env = 0, hand = 0, fast = 0, slowE = 0, step = 0;
    int count = 0;
    void prepare (double rate, const BloomVoice& voice)
    {
        v = voice; sr = rate; swell.prepare (sr, v.bloom, v.hold); below.prepare (sr); tail.prepare (sr, v.t60, v.tailTop, v.tailLow);
        for (auto& r : reg) r.prepare ((int) (0.09 * sr));
        for (int i = 0; i < V; ++i)
        {
            wan[i].prepare (sr, 0.16 + 0.043 * i, 2.1 * i + 0.3); breath[i].prepare (sr, 0.09 + 0.021 * i, 1.3 * i + 0.9); vib[i] = 1.9 * i;
            base[i] = (float) ((0.014 + 0.0093 * i) * sr);
            const double p = 0.25 * kPi * (1 + (i & 1 ? 1 : -1) * (0.25 + 0.75 * (i / 2) / 2.0)); panL[i] = (float) std::cos (p); panR[i] = (float) std::sin (p);
        }
        hpIn.set (Biquad::HP, sr, 70, -3); rich.set (Biquad::HS, sr, 900, 0.7, v.rich); lpAgain.set (Biquad::LP, sr, 0.5 * v.hard, -3);
        hpL.set (Biquad::HP, sr, v.lowCut, -3); hpR = hpL; dipL.set (Biquad::PK, sr, 3200, 0.7, -3); dipR = dipL; setTop (v.soft);
    }
    void setTop (double f) { topL.set (Biquad::LP, sr, f, -3); topR.set (Biquad::LP, sr, f, -3); topL2.set (Biquad::LP, sr, 1.6 * f, -3); topR2.set (Biquad::LP, sr, 1.6 * f, -3); }
    void tick (float x, float& L, float& R) noexcept
    {
        // the hand: loudness of the last second or so, on a scale from gentle (0) to hard (1), and slow to move
        const float a = std::abs (x), k1 = 1.0f / (float) sr;
        env += (a > env ? k1 / 0.01f : k1 / 0.9f) * (a - env);
        fast += (a > fast ? k1 / 0.003f : k1 / 0.08f) * (a - fast); slowE += (k1 / 0.25f) * (a - slowE);
        if (++count >= 64)
        {
            count = 0;
            const float db = 20.0f * std::log10 (env + 1.0e-6f), want = clampf ((db - kSoftDb) / (kHardDb - kSoftDb), 0.0f, 1.0f);
            hand += (want > hand ? 64 * k1 / 0.7f : 64 * k1 / 1.8f) * (want - hand);
            const float pick = clampf ((fast / (slowE + 1.0e-4f) - 2.2f) * 0.5f, 0.0f, 1.0f) * (0.3f + 0.7f * want);
            step += (pick > step ? 64 * k1 / 0.02f : 64 * k1 / 0.45f) * (pick - step);
            tail.yield (step);
            setTop (v.soft * std::pow (v.hard / v.soft, hand));
            upG = v.up * std::pow (10.0f, -0.05f * v.touch * (1.0f - hand)); duckG = std::pow (10.0f, -0.05f * v.duck * step);
        }
        float same, oct;
        swell.tick ((float) rich.tick (hpIn.tick (x)) + v.again * back, same, oct);
        float lowReg = v.unison * same;
        if (v.down > 0) lowReg += v.down * below.tick (same, 0.5f, 0.0f);
        reg[0].write (lowReg); reg[1].write (upG * oct);
        float l = 0, r = 0;
        for (int i = 0; i < V; ++i)
        {
            // a moving delay bends the pitch by its speed: cents to seconds of travel at this copy's rate
            const float w = wan[i].tick() * v.drift * 0.00058f / (float) (2 * kPi * (0.16 + 0.043 * i)) * (float) sr * 1.6f;
            vib[i] += 2 * kPi * (4.6 + 0.17 * i) * k1; if (vib[i] > 2 * kPi) vib[i] -= 2 * kPi;
            const float d = base[i] + w + (float) std::sin (vib[i]) * v.vib * 0.00058f / (2 * (float) kPi * 5.0f) * (float) sr;
            const float y = (reg[0].read (d) + reg[1].read (d * 1.13f)) * (1.0f + 0.25f * breath[i].tick());
            l += panL[i] * y; r += panR[i] * y;
        }
        float tl, tr; tail.tick (0.41f * l, 0.41f * r, tl, tr);
        back = std::tanh ((float) lpAgain.tick (0.7f * (tl + tr)));
        const float g = duckG * v.level;
        L = g * (float) topL2.tick (topL.tick (dipL.tick (hpL.tick (tl + kNear * l)))); R = g * (float) topR2.tick (topR.tick (dipR.tick (hpR.tick (tr + kNear * r))));
    }
    float upG = 0, duckG = 1;
    static constexpr float kNear = 0.10f, kSoftDb = -42.0f, kHardDb = -20.0f;
};
}
