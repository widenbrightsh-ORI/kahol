// SHIMMER: an octave halo that grows out of the guitar. The guitar goes in, the wet sound alone comes out, in stereo.
//
//   1. Swell. The sound is cut into its partials (short-time spectrum), and each one's loudness rises slowly and falls slower than the
//      string does. So every note of a chord swells in by itself, without its pick, and a held note keeps growing. What lies between
//      the partials (the pick, squeaks) is left out. The phase stays the guitar's own, so bends and vibrato carry over.
//   2. The swell plays at pitch, an octave up (phase doubled) and, for DARK, an octave down (OctaveBank).
//   3. Ensemble. Six copies, each drifting a few cents on a path of its own, spread from left to right.
//   4. A reverb of sixteen long lines. A little of its tail goes round through the octave again, darker and softer each time.
//   5. The hand. Gentle playing gives a thin, soft halo; digging in opens it slowly. A fresh pick pushes the tail back and shortens it
//      for a moment, so old chords make room for new ones; once the hand is lifted it rings at full length.
//
// The characters are only settings (kBloom). A change of character glides, so it can be switched while a chord rings.
#pragma once

namespace kahol
{
struct BloomVoice
{
    float unison, up, down;          // levels of the three registers
    float bloom;                     // seconds for a note to come in, with BLOOM in the middle
    float hold;                      // seconds the swell takes to fall once the string gets quieter
    float drift, vib;                // cents: slow wander of every copy, and a player's vibrato on top
    float lowCut, soft, hard;        // Hz: low cut, and the top end for gentle and for hard playing
    float dip;                       // dB taken out around 3 kHz, where a shimmer turns sharp
    float t60, tailTop, tailLow;     // seconds in the mids, Hz where the tail gets shorter, share of the decay time kept in the lows
    float again;                     // how much of the tail goes up another octave
    float touch;                     // dB the octave loses when played gently
    float duck;                      // dB the whole thing steps back at a fresh pick
    float rich;                      // dB of lift for the upper partials before the swell: more bow, more air
    float level;                     // keeps the three equally loud
};
static constexpr int kBloomFields = (int) (sizeof (BloomVoice) / sizeof (float));
enum Bloom : int { BloomStrings = 0, BloomAiry, BloomDark, NumBlooms };
static const char* const kBloomNames[NumBlooms] = { "STRINGS", "AIRY", "DARK" };
// The knob value 0 to 1 that carries the character: 0, 0.5 and 1.
inline int bloomOf (float v) noexcept { return std::min (std::max ((int) std::lround (v * (NumBlooms - 1)), 0), NumBlooms - 1); }
//                                    uni   up    down  bloom hold  drift vib   lowCut soft  hard  dip  t60    top    low   again touch duck rich  level
static const BloomVoice kBloom[NumBlooms] = {
                                    { .55f, .80f, 0.0f, .40f, 1.8f, 5.0f, 2.5f, 170,   1450, 3000, -5,  7.0f,  2700,  .75f, .10f, 8,    2.5f, 3.0f, 2.25f },
                                    { .10f, 1.0f, 0.0f, .60f, 2.4f, 4.0f, 0.0f, 380,   2600, 6000, -3,  10.0f, 5400,  .60f, .34f, 9,    3.0f, 6.5f, 2.26f },
                                    { .75f, .50f, .25f, .90f, 3.0f, 4.0f, 0.0f, 130,   1000, 2300, -3,  12.0f, 2000,  .60f, .06f, 7,    2.0f, 2.0f, 2.5f } };

// A slow, never repeating wander between -1 and 1: three sines whose rates share no simple ratio. Stepped at control rate.
struct Wander
{
    double a = 0, b = 0, c = 0, step = 0; float now = 0, slope = 0;
    void prepare (double rate, int block, double hz, double seed) { a = seed; b = seed * 2.3; c = seed * 4.1; step = 2 * kPi * hz * block / rate; now = value(); slope = 0; }
    float value() const noexcept { return (float) (0.45 * std::sin (a) + 0.25 * std::sin (b) + 0.30 * std::sin (c)); }
    void next (int block) noexcept { a += step; b += 1.618 * step; c += 0.427 * step; for (double* p : { &a, &b, &c }) if (*p > 2 * kPi) *p -= 2 * kPi; slope = (value() - now) / (float) block; }
    float tick() noexcept { return now += slope; }
};

// A delay whose length may move.
struct DriftLine
{
    std::vector<float> d; int mask = 0, w = 0;
    void prepare (int len) { int n = 1; while (n < len + 8) n <<= 1; d.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void clear() { std::fill (d.begin(), d.end(), 0.0f); w = 0; }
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
    void prepare (double sr)
    {
        rate = sr; N = sr > 140000 ? 16384 : (sr > 70000 ? 8192 : 4096); H = N / 8;
        for (auto* v : { &in, &outA, &outB, &win, &re, &im, &yr, &yi, &mag, &slow }) v->assign ((size_t) N, 0.0f);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));
        norm = (1.0f / 3.0f) / (float) N; fill = 0; drop = per (0.18f);          // Hann twice at eight frames a window sums to 3
    }
    float per (float seconds) const noexcept { return 1.0f - std::exp (-(float) H / ((float) rate * seconds)); }
    void set (float bloom, float hold) noexcept { rise = per (bloom); fall = per (hold); }
    void clear() { for (auto* v : { &in, &outA, &outB, &slow }) std::fill (v->begin(), v->end(), 0.0f); fill = 0; }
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
        const float quiet = 3.0e-5f * (float) N;                                 // about -84 dBFS a partial: under it a bin only holds noise
        for (int k = 3; k < half - 3; ++k)
        {
            // a partial is a hill four bins wide; what stands no higher than its surroundings is noise and stays out
            const float m = mag[(size_t) k], top = std::max ({ m, mag[(size_t) k - 1], mag[(size_t) k + 1] });
            const float side = 0.5f * (mag[(size_t) k - 3] + mag[(size_t) k + 3]) + quiet;
            const float want = m * clampf ((top / side - 1.2f) * 0.8f, 0.0f, 1.0f);
            float& s = slow[(size_t) k];
            s += (want > s ? rise : m > 0.03f * s && m > quiet ? fall : drop) * (want - s);   // drop: the string is gone, the reverb carries on
        }
        // Both registers come back in one transform: a real signal's spectrum A plus i times another's, B, gives A in the real half and B in the other.
        std::fill (yr.begin(), yr.end(), 0.0f); std::fill (yi.begin(), yi.end(), 0.0f);
        auto put = [this] (int k, float a, float b, bool second)
        {
            const size_t p = (size_t) k, q = (size_t) (N - k);
            if (! second) { yr[p] += a; yi[p] += b; yr[q] += a; yi[q] -= b; }
            else          { yr[p] -= b; yi[p] += a; yr[q] += b; yi[q] += a; }
        };
        for (int k = 3; k < half - 3; ++k)
        {
            const float s = slow[(size_t) k]; if (s < 1.0e-9f) continue;
            const float ur = re[(size_t) k] / mag[(size_t) k], ui = im[(size_t) k] / mag[(size_t) k];
            put (k, s * ur, s * ui, false);
            if (2 * k + 1 >= half) continue;
            // the octave: every bin moves to twice its place with its phase doubled. The bin in between takes the mean, half a turn on.
            const float dr = ur * ur - ui * ui, di = 2 * ur * ui, mm = 0.5f * (s + slow[(size_t) k + 1]);
            put (2 * k, s * dr, s * di, true); put (2 * k + 1, -mm * dr, -mm * di, true);
        }
        fftInPlace (yr, yi, true);
        auto overlap = [this] (std::vector<float>& out, const std::vector<float>& y, float g)
        {
            std::copy (out.begin() + H, out.end(), out.begin()); std::fill (out.end() - H, out.end(), 0.0f);
            for (int i = 0; i < N; ++i) out[(size_t) i] += y[(size_t) i] * win[(size_t) i] * g;
        };
        overlap (outA, yr, norm); overlap (outB, yi, 0.871f * norm);              // the octave comes out 1.2 dB hot
        std::copy (in.begin() + H, in.end(), in.begin());
    }
};

// Step 4.
struct WideTail
{
    static constexpr int K = 16;
    static constexpr float ms[K] = { 61.3f, 67.1f, 73.9f, 79.7f, 86.3f, 92.9f, 100.7f, 107.9f, 115.3f, 123.7f, 131.9f, 140.3f, 149.9f, 159.1f, 170.3f, 181.7f };
    DriftLine line[K], ap[2][4]; Wander wan[K], apWan[2][4];
    float len[K] {}, g[K] {}, lowG[K] {}, lp[K] {}, lo[K] {}, apLen[2][4] {}, damp = 0, low = 0, depth = 0; double sr = 48000;
    void prepare (double rate, int block)
    {
        sr = rate; depth = (float) (0.00045 * sr); low = 1.0f - (float) std::exp (-2 * kPi * 220.0 / sr);
        for (int k = 0; k < K; ++k) { len[k] = (float) (ms[k] * 0.001 * sr); line[k].prepare ((int) (len[k] + 3 * depth)); wan[k].prepare (sr, block, 0.10 + 0.017 * k, 1.7 * k + 0.4); }
        static const float am[2][4] = { { 7.7f, 13.1f, 23.9f, 41.3f }, { 8.9f, 14.3f, 21.7f, 44.9f } };
        for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i)
        {
            apLen[s][i] = (float) (am[s][i] * 0.001 * sr); ap[s][i].prepare ((int) (apLen[s][i] + 3 * depth)); apWan[s][i].prepare (sr, block, 0.23 + 0.05 * i, 3.1 * i + s);
        }
        set (5, 4000, 0.7f, 0); clear();
    }
    void clear() { for (int k = 0; k < K; ++k) { line[k].clear(); lp[k] = lo[k] = 0; } for (auto& s : ap) for (auto& a : s) a.clear(); }
    // lowShare is the share of the decay time kept under 220 Hz. crowd 0 lets the tail ring for all of t60, 1 makes it fade three times as fast.
    void set (float t60, float top, float lowShare, float crowd) noexcept
    {
        const float rate = -6.9078f * 0.001f / t60;
        for (int k = 0; k < K; ++k) { g[k] = std::exp (rate * ms[k] * (1.0f + 2.0f * crowd)); lowG[k] = 1.0f - std::exp (rate * ms[k] * (1.0f / lowShare - 1.0f)); }
        damp = std::exp (-6.28319f * top / (float) sr);
    }
    void next (int block) noexcept { for (auto& w : wan) w.next (block); for (auto& s : apWan) for (auto& w : s) w.next (block); }
    void tick (float l, float r, float& outL, float& outR) noexcept
    {
        float x[2] = { l, r }, o[K];
        for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i)
        {
            const float d = ap[s][i].read (apLen[s][i] + 0.5f * depth * apWan[s][i].tick()), y = d - 0.62f * x[s]; ap[s][i].write (x[s] + 0.62f * y); x[s] = y;
        }
        for (int k = 0; k < K; ++k)
        {
            const float v = g[k] * line[k].read (len[k] + depth * wan[k].tick());
            lp[k] = v + damp * (lp[k] - v); lo[k] += low * (lp[k] - lo[k]);
            o[k] = lp[k] - lowG[k] * lo[k];
        }
        outL = outR = 0;
        for (int k = 0; k < K; k += 2) { const float sg = (k & 4) ? -0.35f : 0.35f; outL += sg * o[k]; outR += sg * o[k + 1]; }
        for (int h = 1; h < K; h <<= 1) for (int i = 0; i < K; i += 2 * h) for (int j = i; j < i + h; ++j) { const float a = o[j], b = o[j + h]; o[j] = a + b; o[j + h] = a - b; }
        for (int k = 0; k < K; ++k) line[k].write (0.25f * o[k] + 0.35f * x[k & 1] * ((k & 2) ? -1.0f : 1.0f));
    }
};

struct ShimmerPedal
{
    void prepare (double rate)
    {
        sr = rate; swell.prepare (sr); below.prepare (sr); tail.prepare (sr, Block);
        for (auto& r : reg) r.prepare ((int) (0.1 * sr));
        for (int i = 0; i < V; ++i)
        {
            wan[i].prepare (sr, Block, wanderHz (i), 2.1 * i + 0.3); breath[i].prepare (sr, Block, 0.09 + 0.021 * i, 1.3 * i + 0.9); vib[i] = 1.9 * i; vibNow[i] = 0;
            base[i] = (float) ((0.014 + 0.0093 * i) * sr);
            const double p = 0.25 * kPi * (1 + (i & 1 ? 1 : -1) * (0.25 + 0.75 * (i / 2) / 2.0)); panL[i] = (float) std::cos (p); panR[i] = (float) std::sin (p);
        }
        hpIn.set (Biquad::HP, sr, 70, -3);
        snap = true; clear();
    }
    void clear()
    {
        swell.clear(); below.clear(); tail.clear(); for (auto& r : reg) r.clear();
        for (auto* f : { &hpIn, &rich, &lpAgain, &hp[0], &hp[1], &dip[0], &dip[1], &top[0], &top[1], &top2[0], &top2[1] }) f->reset();
        back = env = hand = fast = slowE = step = 0; count = 0; snap = true;
    }
    // bloom and tone are the knobs, 0 to 1
    void set (int voice, float bloom, float tone) noexcept { goal = kBloom[voice]; bloomScale = std::pow (4.0f, 2.0f * bloom - 1.0f); toneScale = std::pow (2.0f, 2.4f * (tone - 0.5f)); }

    void tick (float x, float& L, float& R) noexcept
    {
        const float a = std::fabs (x), k1 = 1.0f / (float) sr;
        env += std::min (1.0f, a > env ? k1 / 0.01f : k1 / 0.9f) * (a - env);
        fast += (a > fast ? k1 / 0.003f : k1 / 0.08f) * (a - fast); slowE += (k1 / 0.25f) * (a - slowE);
        if (count == 0) control();
        if (++count >= Block) count = 0;

        float same, oct;
        swell.tick ((float) rich.tick (hpIn.tick (x)) + v.again * back, same, oct);
        float lows = v.unison * same;
        if (v.down > 1.0e-3f) lows += v.down * below.tick (same, 0.5f, 0.0f);
        reg[0].write (lows); reg[1].write (upG * oct);
        float l = 0, r = 0;
        for (int i = 0; i < V; ++i)
        {
            vibNow[i] += vibSlope[i];
            const float d = base[i] + reach[i] * wan[i].tick() + vibNow[i];
            const float y = (reg[0].read (d) + reg[1].read (d * 1.13f)) * (1.0f + 0.25f * breath[i].tick());
            l += panL[i] * y; r += panR[i] * y;
        }
        float t[2]; tail.tick (0.41f * l, 0.41f * r, t[0], t[1]);
        back = std::tanh ((float) lpAgain.tick (0.7f * (t[0] + t[1])));
        out += (duckG * v.level - out) * slew;
        const float dry[2] = { l, r };
        float* side[2] = { &L, &R };
        for (int s = 0; s < 2; ++s) *side[s] = out * (float) top2[s].tick (top[s].tick (dip[s].tick (hp[s].tick (t[s] + 0.1f * dry[s]))));
    }

private:
    static constexpr int V = 6, Block = 64;
    static constexpr float kSoftDb = -42.0f, kHardDb = -20.0f;   // what counts as gentle and as hard, after the microphone
    static double wanderHz (int i) noexcept { return 0.16 + 0.043 * i; }

    void control() noexcept
    {
        // the character glides to the one chosen, over about a quarter of a second
        auto* now = reinterpret_cast<float*> (&v); const auto* to = reinterpret_cast<const float*> (&goal);
        const float dt = Block / (float) sr, glide = snap ? 1.0f : dt / 0.08f;
        for (int i = 0; i < kBloomFields; ++i) now[i] += glide * (to[i] - now[i]);
        bloomNow += glide * (bloomScale - bloomNow); toneNow += glide * (toneScale - toneNow);

        const float db = 20.0f * std::log10 (env + 1.0e-6f), want = clampf ((db - kSoftDb) / (kHardDb - kSoftDb), 0.0f, 1.0f);
        hand += (want > hand ? dt / 0.7f : dt / 1.8f) * (want - hand);
        const float pick = clampf ((fast / (slowE + 1.0e-4f) - 2.2f) * 0.5f, 0.0f, 1.0f) * (0.3f + 0.7f * want);
        step += (pick > step ? dt / 0.02f : dt / 0.45f) * (pick - step);
        upG = v.up * std::pow (10.0f, -0.05f * v.touch * (1.0f - hand)); duckG = std::pow (10.0f, -0.05f * v.duck * step);
        slew = 1.0f / (0.004f * (float) sr); if (snap) out = duckG * v.level;

        for (int i = 0; i < V; ++i)
        {
            // a moving delay bends the pitch by its speed: cents to samples of travel at this copy's rate
            reach[i] = v.drift * 0.00093f / (float) (2 * kPi * wanderHz (i)) * (float) sr;
            wan[i].next (Block); breath[i].next (Block);
            vib[i] += 2 * kPi * (4.6 + 0.17 * i) * dt; if (vib[i] > 2 * kPi) vib[i] -= 2 * kPi;
            vibSlope[i] = ((float) std::sin (vib[i]) * v.vib * 0.0000185f * (float) sr - vibNow[i]) / Block;
        }
        tail.next (Block);
        if ((part = (part + 1) & 3) == 0 || snap)
        {
            swell.set (v.bloom * bloomNow, v.hold * std::sqrt (bloomNow));
            tail.set (v.t60, v.tailTop * toneNow, v.tailLow, step);
            rich.set (Biquad::HS, sr, 900, 0.7, v.rich); lpAgain.set (Biquad::LP, sr, 0.5 * v.hard * toneNow, -3);
            const double cut = v.soft * std::pow (v.hard / v.soft, hand) * toneNow;
            for (int s = 0; s < 2; ++s)
            {
                hp[s].set (Biquad::HP, sr, v.lowCut, -3); dip[s].set (Biquad::PK, sr, 3000, 0.7, v.dip);
                top[s].set (Biquad::LP, sr, cut, -3); top2[s].set (Biquad::LP, sr, 1.6 * cut, -3);
            }
        }
        snap = false;
    }

    BloomVoice v = kBloom[0], goal = kBloom[0]; double sr = 48000;
    float bloomScale = 1, toneScale = 1, bloomNow = 1, toneNow = 1; bool snap = true;
    SwellBank swell; OctaveBank below; DriftLine reg[2]; WideTail tail; Wander wan[V], breath[V];
    double vib[V] {}; float vibNow[V] {}, vibSlope[V] {}, reach[V] {}, base[V] {}, panL[V] {}, panR[V] {};
    Biquad hpIn, rich, lpAgain, hp[2], dip[2], top[2], top2[2];
    float back = 0, env = 0, hand = 0, fast = 0, slowE = 0, step = 0, upG = 0, duckG = 1, out = 0, slew = 1; int count = 0, part = 0;
};
}
