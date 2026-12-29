// The effects after the microphone: SQUEEZE, SWAY, SPRING, CHORUS and ECHO, each following the way its hardware type works rather
// than a generic curve. ROOM is separate (a convolution in the plugin wrapper).
// Included by KaholDSP.h, which has the small tools (Biquad, lerp, expo, ...) these use. Every block runs at the base sample rate,
// works on one sample at a time, and takes its knobs already smoothed.
#pragma once

namespace kahol
{
inline float onePole (double seconds, double sr) noexcept { return 1.0f - (float) std::exp (-1.0 / (seconds * sr)); }

// Four-point Hermite: keeps the highs of a moving delay, where a straight line between samples would dull them as it moves.
inline float hermite (float ym, float y0, float y1, float y2, float t) noexcept
{
    const float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + y0;
}

// Rounded limit at +-c, straight for small signals
inline float roundClip (float x, float c) noexcept { const float u = x / c; return x / std::sqrt (1.0f + u * u); }

//==============================================================================
// SQUEEZE: optical leveler. The output lights a lamp, and a light-sensitive cell in front of it turns the input down. Listening to its
// own output gives the soft knee and a ratio that settles near 3:1. The cell sets the timing: about 10 ms to grab, half of the
// way back within some 60 ms, and the rest over half a second to several seconds, slower the longer the light was on.
struct Leveler
{
    void prepare (double sr) noexcept
    {
        attack = onePole (0.010, sr); release = onePole (0.075, sr); slowAttack = onePole (0.30, sr);
        memory = onePole (2.0, sr); dc = onePole (0.02, sr); step = (float) (1.0 / sr);
        clear();
    }
    void clear() noexcept { fast = slow = history = mean = 0; gain = 1; }
    void set (float amount) noexcept { drive = fromDb (lerp (4.0f, 34.0f, amount)); }

    // mid: what the detector hears. Updates the gain for both sides.
    inline float tick (float mid) noexcept
    {
        const float s = drive * mid * gain, light = std::min (s * s, 400.0f);
        fast += (light > fast ? attack : release) * (light - fast);
        if (light > slow) slow += slowAttack * (light - slow);
        else slow -= slow * step / (0.4f + 3.6f * history);
        const float cell = 0.6f * fast + 0.4f * slow;
        gain = 1.0f / (1.0f + cell);
        history += memory * ((1.0f - gain) - history);
        return gain;
    }
    // Make-up tube behind the cell: a trace of second harmonic
    inline float colour (float mid) noexcept { const float q = mid * mid; mean += dc * (q - mean); return 0.05f * (q - mean); }

    float gain = 1, history = 0;

private:
    float drive = 1, attack = 1, release = 1, slowAttack = 1, memory = 1, dc = 1, step = 0, fast = 0, slow = 0, mean = 0;
};

//==============================================================================
// SWAY: the tremolo of early sixties tube amps, in its two forms.
// AMP moves the bias of a push-pull power stage. Each half conducts on a softly bent curve, so the swell is broad and full, the dip is
// tighter, and a hard pick pushes through the dip while a soft note sinks into it.
// HARMONIC splits the sound in lows and highs with two plain one-pole filters set far apart, and fades between them. The gap between
// the filters is the hollow in the mids that gives the effect its swirl.
struct Sway
{
    void prepare (double rate) noexcept
    {
        sr = rate;
        lowK = onePole (1.0 / (2.0 * kPi * 144.0), sr); highK = onePole (1.0 / (2.0 * kPi * 636.0), sr);
        fill[0].set (Biquad::PK, sr, 300.0, 0.6, 3.5); fill[1] = fill[0];
        clear();
    }
    void clear() noexcept { for (int c = 0; c < 2; ++c) { low[c] = high[c] = 0; fill[c].reset(); } phase = 0; }

    void set (float hz, float depth, float harmonicMix) noexcept
    {
        inc = 2.0 * kPi * (double) hz / sr; harmonic = harmonicMix; d = depth;
        // The swing goes further down than up. The make-up keeps the average power of the swell where the dry sound was.
        up = kIdle + 1.2f * depth; down = kIdle - (kIdle + 4.6f) * depth;
        double e = 0, eh = 0;
        for (int i = 0; i < 16; ++i)
        {
            const float s = (float) std::sin (2.0 * kPi * (i + 0.5) / 16.0);
            const float a = ampGain (bias (s)), l = side (s), h = side (-s);
            e += a * a; eh += 0.5 * (l * l + h * h);
        }
        makeAmp = std::min (1.9f, std::pow ((float) (e / 16.0), -0.45f)); makeHarm = std::min (1.6f, std::pow ((float) (eh / 16.0), -0.42f));
    }

    // once per sample, whether the effect is on or not, so the wave keeps its place
    inline void advance() noexcept { phase += inc; if (phase > 2.0 * kPi) phase -= 2.0 * kPi; }

    inline void tick (float& l, float& r) noexcept
    {
        const float s = (float) std::sin (phase);
        float x[2] = { l, r }, y[2] = { 0, 0 };
        if (harmonic < 1.0f)
        {
            const float g = std::exp (bias (s)), gi = 1.0f / g;
            for (int c = 0; c < 2; ++c)
            {
                // two softplus halves, one upside down: s/2 * ln ((1 + e^(b+x)) / (1 + e^(b-x)))
                const float v = clampf (x[c] * (1.0f / kSoft), -20.0f, 20.0f), e = std::exp (v);
                y[c] = 0.5f * kSoft * makeAmp * std::log ((gi + e) / (gi + 1.0f / e));
            }
        }
        if (harmonic > 0.0f)
        {
            const float gl = side (s), gh = side (-s);
            for (int c = 0; c < 2; ++c)
            {
                low[c] += lowK * (x[c] - low[c]); high[c] += highK * (x[c] - high[c]);
                const float h = 1.36f * makeHarm * (float) fill[c].tick (low[c] * gl + (x[c] - high[c]) * gh);
                y[c] += harmonic * (h - y[c]);
            }
        }
        l = y[0]; r = y[1];
    }

private:
    static constexpr float kSoft = 0.50f, kIdle = 0.9f;   // conduction bend of the power tubes in signal units, and the bias at rest
    inline float bias (float s) const noexcept { return kIdle + (s > 0 ? (up - kIdle) : (kIdle - down)) * s; }
    static float ampGain (float b) noexcept { return 1.0f / (1.0f + std::exp (-b)); }
    // one half of the harmonic mode: a tube stage fading out, a little longer up than down
    inline float side (float s) const noexcept { const float t = 0.5f + 0.5f * s; return 1.0f - d * (1.0f - t * (1.6f - 0.6f * t)); }

    double sr = 48000, phase = 0, inc = 0;
    float harmonic = 0, d = 0, up = 0, down = 0, makeAmp = 1, makeHarm = 1, lowK = 1, highK = 1, low[2] {}, high[2] {};
    Biquad fill[2];
};

//==============================================================================
// SPRING: a tank with two long springs. A spring carries low notes faster than high ones, so every knock arrives as a falling chirp;
// a wave runs to the far end, is picked up there, runs back and comes again, each trip smearing it further. Each direction of each
// spring is a chain of stretched all-passes and a delay. All four run side by side, which costs about as much as one.
// In front sits the small tube stage that drives the tank (DWELL): pushed, it flattens the picks and brings out the drip.
struct SpringTank
{
    static constexpr int M = 56, Lanes = 4;   // lanes: spring A out and back, spring B out and back

    void prepare (double rate)
    {
        sr = rate;
        K = std::max (1, (int) std::lround (sr / 8600.0));
        const double seconds[Lanes] = { 0.0331, 0.0331, 0.0411, 0.0411 };
        for (int l = 0; l < Lanes; ++l)
        {
            trip[l] = (float) seconds[l];
            const int gd = (int) std::lround ((double) (M * K) * (1.0 - kA[l]) / (1.0 + kA[l]));
            len[l] = std::max (8, (int) std::lround (seconds[l] * sr) - gd);
            ring[l].assign ((size_t) len[l], 0.0f);
        }
        xs.assign ((size_t) (M * K * Lanes), 0.0f); ys = xs;
        damp = onePole (1.0 / (2.0 * kPi * 5200.0), sr);
        send.set (Biquad::HP, sr, 190.0, -3.0); push.set (Biquad::PK, sr, 2300.0, 0.8, 5.0);
        lp1.set (Biquad::LP, sr, 4100.0, qdb (0.707f)); lp2 = lp1; hp.set (Biquad::HP, sr, 140.0, qdb (0.707f));
        lp1b = lp2b = lp1; hpb = hp;
        clear();
    }
    void setDecay (float t60) noexcept { for (int l = 0; l < Lanes; ++l) back[l] = -std::pow (10.0f, -3.0f * trip[l] / t60); }
    void setDwell (float dwell) noexcept { drive = expo (1.0f, 24.0f, dwell); level = std::pow (drive, -0.65f); }
    void clear() noexcept
    {
        std::fill (xs.begin(), xs.end(), 0.0f); std::fill (ys.begin(), ys.end(), 0.0f);
        for (int l = 0; l < Lanes; ++l) { std::fill (ring[l].begin(), ring[l].end(), 0.0f); at[l] = 0; soft[l] = 0; }
        for (auto* q : { &send, &push, &lp1, &lp2, &hp, &lp1b, &lp2b, &hpb }) q->reset();
        ki = 0;
    }

    inline void tick (float in, float& left, float& right) noexcept
    {
        const float x = level * roundClip (drive * (float) push.tick (send.tick (in)), 0.7f);
        springs (x, left, right);
    }

    // The springs and the pickup, without the drive stage
    inline void springs (float x, float& left, float& right) noexcept
    {
        float o[Lanes];
        for (int l = 0; l < Lanes; ++l) { soft[l] += damp * (ring[l][(size_t) at[l]] - soft[l]); o[l] = soft[l]; }
        float v[Lanes] = { x + back[1] * o[1], back[0] * o[0], x + back[3] * o[3], back[2] * o[2] };
        float* px = xs.data() + ki * Lanes; float* py = ys.data() + ki * Lanes;
        for (int m = 0; m < M; ++m, px += K * Lanes, py += K * Lanes)
            for (int l = 0; l < Lanes; ++l)
            {
                const float y = kA[l] * (v[l] - py[l]) + px[l];
                px[l] = v[l]; py[l] = y; v[l] = y;
            }
        for (int l = 0; l < Lanes; ++l)
        {
            ring[l][(size_t) at[l]] = std::fabs (v[l]) < 1e-20f ? 0.0f : v[l];
            if (++at[l] >= len[l]) at[l] = 0;
        }
        if (++ki >= K) ki = 0;
        // one spring a little to each side
        const float a = o[0] + 0.35f * o[2], b = 0.35f * o[0] + o[2];
        left  = (float) hp.tick  (lp2.tick  (lp1.tick  (a)));
        right = (float) hpb.tick (lp2b.tick (lp1b.tick (b)));
    }

    // Gain that gives the impulse response of the springs unit energy
    static float unitEnergyGain (double sr, float t60)
    {
        SpringTank t; t.prepare (sr); t.setDecay (t60);
        const int n = (int) (sr * std::min (4.4, (double) t60 * 1.25 + 0.4));
        double e = 0;
        for (int i = 0; i < n; ++i) { float l, r; t.springs (i == 0 ? 1.0f : 0.0f, l, r); e += 0.5 * ((double) l * l + (double) r * r); }
        return e > 0 ? (float) (1.0 / std::sqrt (e)) : 0.0f;
    }

private:
    static constexpr float kA[Lanes] = { 0.62f, 0.62f, 0.60f, 0.60f };
    double sr = 48000;
    std::vector<float> xs, ys, ring[Lanes];
    int K = 6, ki = 0, len[Lanes] { 8, 8, 8, 8 }, at[Lanes] {};
    float trip[Lanes] {}, back[Lanes] {}, soft[Lanes] {}, damp = 1, drive = 1, level = 1;
    Biquad send, push, lp1, lp2, hp, lp1b, lp2b, hpb;
};

//==============================================================================
// CHORUS: the first bucket-brigade ensemble. One short delay swept by one slow triangle, behind a warm preamp and between the two steep
// filters the chip needs. The width comes from the way it leaves the box: the straight sound on one side and the moving one on the
// other, which beat against each other in the air. A little of each reaches the other side, as it does in a room.
// VIBRATO plays only the moving sound, with a rounder wave.
struct Ensemble
{
    void prepare (double rate)
    {
        sr = rate;
        int n = 1; while (n < (int) (sr * 0.02) + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1;
        in.set (Biquad::LP, sr, 7000.0, qdb (0.75f)); out.set (Biquad::LP, sr, 7600.0, qdb (0.75f)); lowCut.set (Biquad::HP, sr, 60.0, -3.0);
        round = onePole (1.0 / (2.0 * kPi * 14.0), sr);
        clear();
    }
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; phase = 0; wave = 0; in.reset(); out.reset(); lowCut.reset(); }

    void set (float hz, float depth, float vibratoMix) noexcept
    {
        inc = (double) hz / sr; vib = vibratoMix;
        // DEPTH is how far the pitch moves, at any speed: up to about 20 cents as a chorus and 50 as a vibrato. Slow sweeps run out of delay.
        const float curve = depth * (0.4f + 0.6f * depth);
        const float slope = lerp (0.0117f * curve / (4.0f * hz), 0.0293f * curve / (6.2832f * hz), vib);
        sweep = std::min (slope, lerp (0.0004f, 0.0030f, depth));
    }

    // Gives the preamp's version of the straight sound and the moving one.
    inline void tick (float x, float& straight, float& moving) noexcept
    {
        const float p = (float) phase, tri = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        const float target = vib > 0.0f ? lerp (tri, -std::cos (6.2831853f * p), vib) : tri;
        wave += round * (target - wave);
        phase += inc; if (phase >= 1.0) phase -= 1.0;

        straight = roundClip (x, 2.0f);
        buf[(size_t) w] = 1.1f * roundClip ((float) in.tick (lowCut.tick (x)), 1.6f);
        const float d = (0.0045f + sweep * wave) * (float) sr, fl = std::floor (d), fr = d - fl;
        const int i = w - (int) fl;
        moving = (float) out.tick (hermite (buf[(size_t) ((i + 1) & mask)], buf[(size_t) (i & mask)], buf[(size_t) ((i - 1) & mask)], buf[(size_t) ((i - 2) & mask)], fr));
        w = (w + 1) & mask;
    }

private:
    double sr = 48000, phase = 0, inc = 0;
    std::vector<float> buf;
    int mask = 0, w = 0;
    float vib = 0, sweep = 0, wave = 0, round = 1;
    Biquad in, out, lowCut;
};

//==============================================================================
// ECHO: a tape loop running past one record head and three playback heads. The tape itself is simulated: each sample is stored with the
// place on the tape it was written to, and a head reads whatever has reached it. So the motor's wander is heard as it is on a real
// machine, and turning TIME changes the speed of the tape, bending the repeats that are already on it.
// Every trip loses some lows and highs and is pressed a little by the tape, so repeats sink behind the playing instead of piling up,
// and past about 9 on REPEATS the loop feeds itself and holds at the level the tape can carry.
struct TapeEcho
{
    static constexpr int Heads = 3;
    static constexpr double kHead[Heads] = { 0.365, 0.693, 1.0 };   // places of the heads; TIME is the last one

    void prepare (double rate)
    {
        sr = rate;
        int n = 1; while (n < (int) (sr * 1.7) + 16) n <<= 1;
        place.assign ((size_t) n, 0.0); tape[0].assign ((size_t) n, 0.0f); tape[1] = tape[0]; mask = n - 1;
        for (auto& q : hp) q.set (Biquad::HP, sr, 95.0, -3.0);
        spinUp = onePole (0.28, sr); spinDown = onePole (0.45, sr); wowK = (float) (1.0 - std::exp (-2.0 * kPi * 1.1 * kStep / sr)); fadeStep = (float) (1.0 / (0.008 * sr));
        clear();
    }

    void clear() noexcept
    {
        std::fill (tape[0].begin(), tape[0].end(), 0.0f); std::fill (tape[1].begin(), tape[1].end(), 0.0f);
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); }
        speed = target; now = turn = shake = 0; count = 0; seed = 77; drift = drift2 = wow = wowTo = 0; tick32 = 0; jump = false; fade = 1;
        relay();
    }

    void setTone (float hz) noexcept { lp[0].set (Biquad::LP, sr, hz, -3.0); lp[1].set (Biquad::LP, sr, hz, -3.0); }
    // Turning the knob spins the motor up or down. A jump, as when another sound is loaded, moves there behind a short dip instead.
    void setTime (float seconds) noexcept
    {
        const double t = 1.0 / (double) seconds;
        if (t > target * 1.35 || t < target / 1.35) jump = true;
        target = t;
    }
    // three: 0 plays the last head, 1 all three. ping: one head bounces from side to side, three heads spread out: left, right, both.
    void set (float feedback, float threeHeads, float ping) noexcept
    {
        const float spread = 0.85f * threeHeads * ping, bounce = ping * (1.0f - threeHeads);
        gain[0][0] = 0.72f * threeHeads * (1.0f + 0.3f * spread); gain[1][0] = 0.72f * threeHeads * (1.0f - spread);
        gain[0][1] = 0.62f * threeHeads * (1.0f - spread);        gain[1][1] = 0.62f * threeHeads * (1.0f + 0.3f * spread);
        gain[0][2] = gain[1][2] = lerp (1.0f, 0.55f, threeHeads);
        const float f = feedback * lerp (1.0f, 0.5f, threeHeads);
        same = f * (1.0f - bounce); across = f * bounce; inRight = 1.0f - bounce;
    }

    inline void tick (float x, float& left, float& right) noexcept
    {
        speed += (target > speed ? spinUp : spinDown) * (target - speed);
        if (--tick32 <= 0) { tick32 = kStep; wander(); }
        wow += 0.02f * (wowTo - wow);
        now += speed * (1.0 + (double) wow) / sr;

        float s[2] = { 0, 0 };
        for (int h = 0; h < Heads; ++h)
        {
            const double want = now - kHead[h];
            std::int64_t i = head[h];
            while (i + 3 < count && place[(size_t) ((i + 1) & mask)] <= want) ++i;
            head[h] = i;
            if (gain[0][h] <= 0.0f) continue;
            const double p0 = place[(size_t) (i & mask)], p1 = place[(size_t) ((i + 1) & mask)];
            const float fr = clampf ((float) ((want - p0) / (p1 - p0)), 0.0f, 1.0f);
            for (int c = 0; c < 2; ++c)
            {
                const auto& t = tape[c];
                s[c] += gain[c][h] * hermite (t[(size_t) ((i - 1) & mask)], t[(size_t) (i & mask)], t[(size_t) ((i + 1) & mask)], t[(size_t) ((i + 2) & mask)], fr);
            }
        }
        if (jump) { fade -= fadeStep; if (fade <= 0.0f) { fade = 0.0f; jump = false; speed = target; relay(); } }
        else if (fade < 1.0f) fade = std::min (1.0f, fade + fadeStep);

        const float a = fade * (float) lp[0].tick (s[0]), b = fade * (float) lp[1].tick (s[1]);
        const auto at = (size_t) (count & mask);
        tape[0][at] = roundClip ((float) hp[0].tick (x + same * a + across * b), kTape);
        tape[1][at] = roundClip ((float) hp[1].tick (inRight * x + same * b + across * a), kTape);
        place[at] = now;
        ++count;
        left = a; right = b;
    }

private:
    static constexpr float kTape = 0.9f;   // where the tape bends, in signal units
    static constexpr int kStep = 32;

    // Marks the tape as if it had always run at this speed
    void relay() noexcept
    {
        const std::int64_t n = mask + 1;
        if (count < n) count = n;
        const double d = speed / sr;
        for (std::int64_t k = 1; k <= n; ++k) place[(size_t) ((count - k) & mask)] = now - d * (double) (k - 1);
        for (int h = 0; h < Heads; ++h) head[h] = std::max (count - n + 2, count - 1 - (std::int64_t) (kHead[h] / d) - 2);
    }
    // Slow drift of the motor, the turn of the capstan, and a fine flutter
    void wander() noexcept
    {
        seed = seed * 1664525u + 1013904223u;
        drift += wowK * ((float) (std::int32_t) seed * (1.0f / 2147483648.0f) - drift); drift2 += wowK * (drift - drift2);
        const double t = kStep / sr;
        turn += 5.3 * t; if (turn >= 1.0) turn -= 1.0;
        shake += 23.0 * t; if (shake >= 1.0) shake -= 1.0;
        wowTo = driftK() * drift2 + 0.0006f * (float) std::sin (2.0 * kPi * turn) + 0.0003f * (float) std::sin (2.0 * kPi * shake);
    }
    float driftK() const noexcept { return 0.0014f / (0.41f * std::sqrt (wowK)); }   // the filters leave less of the noise the slower they are

    double sr = 48000, now = 0, speed = 3, target = 3, turn = 0, shake = 0;
    std::vector<double> place;
    std::vector<float> tape[2];
    std::int64_t count = 0, head[Heads] {};
    int mask = 0, tick32 = 0;
    std::uint32_t seed = 77;
    float gain[2][Heads] { { 0, 0, 1 }, { 0, 0, 1 } }, same = 0, across = 0, inRight = 1, spinUp = 1, spinDown = 1, wowK = 1, drift = 0, drift2 = 0, wow = 0, wowTo = 0, fade = 1, fadeStep = 1;
    bool jump = false;
    Biquad hp[2], lp[2];
};
} // namespace kahol
