// OPEN side of DUO: a two-stage overdrive simulated from its circuit instead of a wave-shaping curve.
//
// Signal path: gain stage 1, a fixed guitar-amp tone network with a diode clamp behind it, gain stage 2 (both GAIN controls move
// together), TONE, and a resonant low boost around 120 Hz. Each gain stage is a discrete amplifier: a FET pair driving a PNP
// transistor with a plain resistor pulling the output down. Its open-loop gain is low (about 55 dB), so at high GAIN little
// feedback is left to hide the transistor: the top flattens hard against the supply, the bottom bends more gradually, and the
// bandwidth narrows. That unevenness is the character, so it is solved per sample rather than approximated.
//
// Every capacitor uses the second-order backward difference, which stays quiet when a stage slams into its limits (a trapezoid rings).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace kahol
{
// Small linear network with one driving voltage. Terminals: 0..N-1 are the unknown nodes, Gnd is ground, Drv is the driver.
template <int N, int MaxC, int MaxL = 0>
struct LinearNet
{
    static constexpr int Gnd = -1, Drv = -2;

    void begin() noexcept
    {
        nc = nl = 0; gDrv = 0; std::memset (A, 0, sizeof (A)); std::memset (toDrv, 0, sizeof (toDrv));
    }
    void res (int a, int b, double ohm) noexcept { stamp (a, b, 1.0 / ohm); }
    void cap (int a, int b, double farad, double sr) noexcept
    {
        const double k = farad * sr;
        c[nc].a = a; c[nc].b = b; c[nc].k = k; ++nc;
        stamp (a, b, 1.5 * k);
    }
    // an inductor between two nodes of the network, or a node and ground (not the driver)
    void ind (int a, int b, double henry, double sr) noexcept
    {
        l[nl].a = a; l[nl].b = b; l[nl].g = 1.0 / (1.5 * henry * sr); ++nl;
        stamp (a, b, l[nl - 1].g);
    }
    // current gm * (v[p] - v[q]) flowing into node "into"
    void source (int into, int p, int q, double gm) noexcept { A[into][p] -= gm; A[into][q] += gm; }

    void finish() noexcept
    {
        double M[N][2 * N];
        for (int i = 0; i < N; ++i) for (int j = 0; j < N; ++j) { M[i][j] = A[i][j]; M[i][N + j] = i == j ? 1.0 : 0.0; }
        for (int i = 0; i < N; ++i)
        {
            int p = i; for (int r = i + 1; r < N; ++r) if (std::fabs (M[r][i]) > std::fabs (M[p][i])) p = r;
            if (p != i) for (int j = 0; j < 2 * N; ++j) std::swap (M[i][j], M[p][j]);
            const double d = 1.0 / M[i][i];
            for (int j = 0; j < 2 * N; ++j) M[i][j] *= d;
            for (int r = 0; r < N; ++r) if (r != i) { const double m = M[r][i]; for (int j = 0; j < 2 * N; ++j) M[r][j] -= m * M[i][j]; }
        }
        for (int i = 0; i < N; ++i) for (int j = 0; j < N; ++j) inv[i][j] = M[i][N + j];
        gIn = gDrv;
        for (int i = 0; i < N; ++i) { vPerU[i] = 0; for (int j = 0; j < N; ++j) vPerU[i] += inv[i][j] * toDrv[j]; }
        for (int i = 0; i < N; ++i) gIn -= toDrv[i] * vPerU[i];
    }

    void clear() noexcept { for (auto& e : c) e.u1 = e.u2 = 0; for (auto& e : l) e.i1 = e.i2 = 0; std::memset (v, 0, sizeof (v)); std::memset (v0, 0, sizeof (v0)); iIn = 0; }

    // What the capacitors remember. Afterwards the network draws gIn * u + iIn from its driver.
    inline void pre() noexcept
    {
        double rhs[N] = {}; double hDrv = 0;
        for (int i = 0; i < nc; ++i)
        {
            const double h = c[i].k * (2.0 * c[i].u1 - 0.5 * c[i].u2);
            if (c[i].a >= 0) rhs[c[i].a] += h; else if (c[i].a == Drv) hDrv += h;
            if (c[i].b >= 0) rhs[c[i].b] -= h;
        }
        for (int i = 0; i < nl; ++i)
        {
            const double h = (2.0 * l[i].i1 - 0.5 * l[i].i2) * (1.0 / 1.5);
            if (l[i].a >= 0) rhs[l[i].a] -= h;
            if (l[i].b >= 0) rhs[l[i].b] += h;
        }
        iIn = -hDrv;
        for (int i = 0; i < N; ++i)
        {
            double s = 0; for (int j = 0; j < N; ++j) s += inv[i][j] * rhs[j];
            v0[i] = s; iIn -= toDrv[i] * s;
        }
    }
    inline void solve (double u) noexcept { for (int i = 0; i < N; ++i) v[i] = v0[i] + vPerU[i] * u; }
    inline void inject (int node, double current) noexcept { for (int i = 0; i < N; ++i) v[i] += inv[i][node] * current; }
    inline void commit (double u) noexcept
    {
        for (int i = 0; i < nc; ++i)
        {
            const double a = c[i].a >= 0 ? v[c[i].a] : c[i].a == Drv ? u : 0.0, b = c[i].b >= 0 ? v[c[i].b] : 0.0;
            c[i].u2 = c[i].u1; c[i].u1 = a - b;
        }
        for (int i = 0; i < nl; ++i)
        {
            const double a = l[i].a >= 0 ? v[l[i].a] : 0.0, b = l[i].b >= 0 ? v[l[i].b] : 0.0;
            const double now = (a - b) * l[i].g + (2.0 * l[i].i1 - 0.5 * l[i].i2) * (1.0 / 1.5);
            l[i].i2 = l[i].i1; l[i].i1 = now;
        }
    }

    double v[N] {}, v0[N] {}, inv[N][N] {}, gIn = 0, iIn = 0;

private:
    // the driver, when used, is always terminal a
    void stamp (int a, int b, double g) noexcept
    {
        if (a >= 0) A[a][a] += g;
        if (b >= 0) A[b][b] += g;
        if (a >= 0 && b >= 0) { A[a][b] -= g; A[b][a] -= g; }
        if (a == Drv) { gDrv += g; if (b >= 0) toDrv[b] += g; }
    }
    struct Cap { int a = Gnd, b = Gnd; double k = 0, u1 = 0, u2 = 0; };
    struct Coil { int a = Gnd, b = Gnd; double g = 0, i1 = 0, i2 = 0; };
    Cap c[MaxC];
    Coil l[MaxL > 0 ? MaxL : 1];
    int nc = 0, nl = 0;
    double A[N][N] {}, toDrv[N] {}, vPerU[N] {}, gDrv = 0;
};

// One discrete gain stage. Voltages are absolute (0 to 8 V); a following network loads the output.
struct DriveStage
{
    void prepare (double sampleRate, double feedbackCap, double groundOhm, double groundCap, double millerCap) noexcept
    {
        sr = sampleRate; kf = feedbackCap * sr; rg = groundOhm; kg = groundCap * sr; km = millerCap * sr;
        // resting point: find the output voltage where the FET pair and the transistor agree
        double lo = 1.0, hi = 7.0;
        for (int i = 0; i < 60; ++i)
        {
            const double x = 0.5 * (lo + hi), ic = x / kRc, veb = kVt * std::log (ic / kIs + 1.0);
            double id, slope; pair (kRef, x, id, slope);
            (id > veb / kRd + ic / kBeta ? lo : hi) = x;
        }
        rest = 0.5 * (lo + hi);
        clear();
    }
    void setFeedback (double ohm) noexcept
    {
        // gate node of the second FET between the feedback branch and the branch to ground
        yf = 1.0 / ohm + 1.5 * kf; yg = 1.0 / (rg + 1.0 / (1.5 * kg));
        ySum = 1.0 / (yf + yg); alpha = yf * ySum;
    }
    void clear() noexcept
    {
        o = o1 = rest; const double veb = kVt * std::log (rest / kRc / kIs + 1.0);
        d = kVcc - veb; f1 = f2 = 0; g1 = g2 = rest; m1 = m2 = o - d;
    }

    // vin: input relative to the 4 V reference. Returns the output relative to its resting point.
    inline double tick (double vin, double loadG, double loadI) noexcept
    {
        const double vi = kRef + vin;
        const double hf = kf * (2.0 * f1 - 0.5 * f2);                        // feedback capacitor memory
        const double e = (2.0 * g1 - 0.5 * g2) * (1.0 / 1.5);                        // ground branch capacitor memory, as a voltage
        const double gamma = (e * yg - hf) * ySum;
        const double hm = km * (2.0 * m1 - 0.5 * m2), gm = 1.5 * km;
        const double gLin = kGc + yf * (1.0 - alpha) + loadG;
        const double iLin = -yf * gamma - hf + loadI - loadG * rest;

        double x = o + clampStep (o - o1, 0.5), y = d;                       // start from where the output was heading
        o1 = o;
        for (int it = 0; it < 24; ++it)
        {
            double id, did; pair (vi, alpha * x + gamma, id, did); did *= alpha;
            const double fwd = kIs * std::exp ((kVcc - y) * kInvVt), rev = kIs * std::exp ((x - y) * kInvVt);
            const double ic = fwd - rev * kRev, ib = (fwd - kIs) * kInvB + (rev - kIs) * kInvBR;
            const double im = gm * (x - y) - hm;
            const double F1 = (kVcc - y) * kGd + ib + im - id;
            const double F2 = ic - gLin * x - iLin - im;
            const double a11 = -kGd - (fwd * kInvB + rev * kInvBR) * kInvVt - gm;      // dF1/dy
            const double a12 = rev * kInvBR * kInvVt + gm - did;                       // dF1/dx
            const double a21 = (rev * kRev - fwd) * kInvVt + gm;                       // dF2/dy
            const double a22 = -rev * kRev * kInvVt - gLin - gm;                       // dF2/dx
            const double det = 1.0 / (a11 * a22 - a12 * a21);
            const double dy = -(F1 * a22 - F2 * a12) * det, dx = -(a11 * F2 - a21 * F1) * det;
            // keep both junctions from overshooting their exponentials: scale the whole step, so its direction is kept
            const double up = std::max (-dy, dx - dy), room = 0.08;
            double s = up > room ? room / up : 1.0;
            if (std::fabs (dx) * s > 2.0) s = 2.0 / std::fabs (dx);
            y += s * dy; x += s * dx;
            if (std::fabs (dx) < 1.0e-3 && std::fabs (dy) < 1.0e-4) break;             // the error left is about the square of the last step
           #ifdef KAHOL_DRIVE_COUNT
            ++iterations;
           #endif
        }
        if (! (std::fabs (x) < 50.0 && std::fabs (y) < 50.0)) { clear(); return 0.0; }
        o = x; d = y;
        const double g = alpha * x + gamma, ig = (g - e) * yg;
        f2 = f1; f1 = x - g;
        g2 = g1; g1 = g - ig * rg;
        m2 = m1; m1 = x - y;
        return x - rest;
    }
    double rest = 4.0;
   #ifdef KAHOL_DRIVE_COUNT
    long iterations = 0;
   #endif

private:
    static constexpr double kVcc = 8.0, kRef = 4.0, kRd = 2200.0, kRc = 2200.0, kTail = 4700.0;
    static constexpr double kIs = 2.0e-14, kVt = 0.02585, kBeta = 280.0, kBetaR = 5.0;   // PNP
    static constexpr double kFetB = 0.014, kFetP = 0.48;                                 // FET: current factor and pinch-off
    static constexpr double kInvVt = 1.0 / kVt, kInvB = 1.0 / kBeta, kInvBR = 1.0 / kBetaR, kRev = 1.0 + kInvBR, kGd = 1.0 / kRd, kGt = 1.0 / kTail, kGc = 1.0 / kRc;

    static double clampStep (double v, double lim) noexcept { return v < -lim ? -lim : v > lim ? lim : v; }

    // Current of the input FET and its slope against the other gate. The shared source voltage has a closed form.
    static inline void pair (double vi, double g, double& id, double& slope) noexcept
    {
        const double a = vi + kFetP, b = g + kFetP, w = 1.0 / (kFetB * kTail);
        const double B = 2.0 * (a + b) + w;
        double q = B * B - 8.0 * (a * a + b * b);
        if (q > 0.0)
        {
            const double s = 0.25 * (B - std::sqrt (q));
            if (s < a && s < b)
            {
                const double t1 = 2.0 * kFetB * (a - s), t2 = 2.0 * kFetB * (b - s);
                id = kFetB * (a - s) * (a - s); slope = -t1 * t2 / (t1 + t2 + kGt);
                return;
            }
        }
        slope = 0.0;
        if (a <= b) { id = 0.0; return; }
        const double B1 = 2.0 * a + w, s = 0.5 * (B1 - std::sqrt (std::max (0.0, B1 * B1 - 4.0 * a * a)));
        id = kFetB * (a - s) * (a - s);
    }

    double sr = 192000, kf = 0, rg = 1500, kg = 0, km = 0, yf = 1, yg = 1, alpha = 1, ySum = 0.5;
    double o = 4, o1 = 4, d = 7.4, f1 = 0, f2 = 0, g1 = 4, g2 = 4, m1 = 0, m2 = 0;
};

// Two-path all-pass half-band filter for running the gain stages at twice the engine's rate. Flat to 20 kHz, images 97 dB down.
struct HalfBand
{
    void clear() noexcept { for (auto& s : st) s = {}; }
    inline void up (double x, double& first, double& second) noexcept
    {
        first = ap (2, 0.4349212483009845, ap (0, 0.05137748598333862, x));
        second = ap (3, 0.7721238098606616, ap (1, 0.19932959954155346, x));
    }
    inline double down (double first, double second) noexcept
    {
        return 0.5 * (ap (2, 0.4349212483009845, ap (0, 0.05137748598333862, second)) + ap (3, 0.7721238098606616, ap (1, 0.19932959954155346, first)));
    }
private:
    struct S { double x = 0, y = 0; } st[4];
    inline double ap (int i, double c, double x) noexcept { S& s = st[i]; s.y = c * (x - s.y) + s.x; s.x = x; return s.y; }
};

struct OpenDrive
{
    // How many volts at the pedal's input one engine unit (0 dBFS after INPUT) stands for. A firm pick near -12 dBFS is then
    // a little over half a volt, what a guitar puts out. This one number sets how early the pedal breaks up.
    static constexpr double kVolts = 2.5;

    void prepare (double sampleRate) noexcept
    {
        rate = sampleRate; sr = 2.0 * sampleRate;        // the gain stages run at sr, twice the engine's rate
        inK = std::exp (-2.0 * 3.14159265358979323846 * 7.2 / rate);
        one.prepare (sr, 47e-12, 1500.0, 150e-9, 47e-12);
        two.prepare (sr, 100e-12, 2200.0, 1e-6, 100e-12);

        // fixed tone network: slope resistor, bass and mid set wide open and low, treble at zero. Node 0 feeds the diodes and stage 2.
        auto& t = stack;
        t.begin();
        t.cap (t.Drv, 3, 220e-12, sr); t.res (3, 0, 330e3);
        t.res (t.Drv, 1, 100e3); t.cap (1, 0, 100e-9, sr); t.cap (1, 2, 47e-9, sr);
        t.res (0, 2, 1e6); t.res (2, t.Gnd, 15e3);
        t.cap (0, 4, 2.2e-9, sr); t.res (4, t.Gnd, 1e6);
        t.finish();

        // resonant low boost: an electronic inductor (about 32 H) against 56 nF in the feedback of the last stage
        auto& l = low;
        const double gm = 0.013;
        l.begin();
        l.cap (l.Drv, 0, 56e-9, rate); l.res (0, 2, 1200.0); l.cap (0, 1, 56e-9, rate);
        l.res (1, l.Gnd, 470e3); l.res (1, 2, 300.0 / gm); l.source (2, 1, 2, gm); l.res (2, l.Gnd, 10e3);
        l.finish();

        set (0.3f, 0.5f);
        clear();
    }

    // Knob positions, 0 to 1. GAIN has the slow start of an audio-taper control: halfway is 15% of the track.
    void set (float gain, float tone) noexcept
    {
        const double r = 250e3 * (std::pow (32.1, (double) gain) - 1.0) / 31.1;
        one.setFeedback (22e3 + r); two.setFeedback (33e3 + r);

        auto& n = post;                                  // nodes: 0 after the treble cut, 1 top of TONE, 2 wiper, 3 bottom
        n.begin();
        n.res (n.Drv, 0, 5600.0); n.cap (n.Drv, 0, 6.8e-9, sr); n.cap (0, n.Gnd, 5.6e-9, sr);
        n.cap (0, 1, 18e-9, sr); n.cap (3, n.Gnd, 18e-9, sr);
        n.res (1, 2, 30.0 + 10e3 * (1.0 - tone)); n.res (2, 3, 30.0 + 10e3 * tone); n.res (2, n.Gnd, 100e3);
        n.finish();
    }

    void clear() noexcept { one.clear(); two.clear(); stack.clear(); post.clear(); low.clear(); upF.clear(); downF.clear(); hpX = hpY = z1 = z2 = 0; }

    // in: engine units, returns volts at the pedal's output with LEVEL fully up
    inline float tick (float in) noexcept
    {
        double x = (double) in * kVolts;
        if (! (std::fabs (x) < 3.5)) x = x > 0.0 ? 3.5 : x < 0.0 ? -3.5 : 0.0;      // also turns a NaN into silence
        hpY = inK * (hpY + x - hpX); hpX = x;

        double a, b;
        upF.up (hpY, a, b);
        a = gainStages (a); b = gainStages (b);
        const double u = downF.down (a, b);

        low.pre(); low.solve (u);
        const double i = low.gIn * u + low.iIn;
        low.commit (u);
        const double kz = 2.2e-9 * rate, z = (i + kz * (2.0 * z1 - 0.5 * z2)) / (1.0 / 6800.0 + 1.5 * kz);
        z2 = z1; z1 = z;
        return (float) (u + z);
    }

    DriveStage one, two;

private:
    inline double gainStages (double x) noexcept
    {
        stack.pre();
        const double a = one.tick (x, stack.gIn, stack.iIn);
        stack.solve (a);
        clampDiodes();
        stack.commit (a);

        post.pre();
        const double b = two.tick (stack.v[4], post.gIn, post.iIn);
        post.solve (b); post.commit (b);

        return post.v[2];
    }

    // Two silicon diodes in series each way. They only catch the strongest low notes at high GAIN.
    inline void clampDiodes() noexcept
    {
        const double open = stack.v[0], mag = std::fabs (open);
        if (mag < 0.7) return;
        const double r = stack.inv[0][0], is = 4.0e-9, vt = 2.0 * 1.9 * 0.02585;
        double v = std::min (mag, vt * std::log ((mag - 0.4) / (r * is) + 1.0));
        for (int k = 0; k < 8; ++k)
        {
            const double i = is * (std::exp (v / vt) - 1.0), dv = (v + r * i - mag) / (1.0 + r * (i + is) / vt);
            v -= dv;
            if (std::fabs (dv) < 1.0e-6) break;
        }
        stack.inject (0, (open > 0 ? -1.0 : 1.0) * (mag - v) / r);
    }

    double rate = 192000, sr = 384000, inK = 1, hpX = 0, hpY = 0, z1 = 0, z2 = 0;
    LinearNet<5, 4> stack;
    LinearNet<4, 4> post;
    LinearNet<3, 2> low;
    HalfBand upF, downF;
};
} // namespace kahol
