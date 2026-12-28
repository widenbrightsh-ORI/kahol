// The drives in front of the amp, simulated from their circuits: AMBER, the MID side of DUO, and FUZZ. (The OPEN side of DUO is in
// OpenDrive.h, which also has the network solver used here.) All of them take the guitar in volts, see OpenDrive::kVolts, and
// run at the engine's oversampled rate. Component values are those of the classic circuits; where a value is a guess, it says so.
#pragma once

#include "OpenDrive.h"

namespace kahol
{
constexpr double kThermal = 0.02585;

// Two diodes back to back across a source of `open` volts with `r` ohms behind it: the voltage they let through. `last` is the
// answer of the sample before, a good place to start from.
inline double diodePair (double open, double r, double is, double nVt, double last) noexcept
{
    const double t = 1.0 / nVt, ri = r * is, span = 3.0 * nVt;
    double v = open > 0.0 ? std::max (last, 0.0) : std::min (last, 0.0);
    if (std::fabs (v) > std::fabs (open)) v = open;
    for (int k = 0; k < 12; ++k)
    {
        const double e = std::exp (v * t), d = 1.0 / e;
        const double dv = (v + ri * (e - d) - open) / (1.0 + ri * t * (e + d));
        v -= dv > span ? span : dv < -span ? -span : dv;        // from below, a full step could land far up the exponential
        if (std::fabs (dv) < 2.0e-5) break;                     // the error left is about the square of the last step
    }
    return v;
}

// Track of an audio-taper control: a slow start, 15% at half way.
inline double audioTaper (double knob) noexcept { return (std::pow (32.1, knob) - 1.0) / 31.1; }

//==============================================================================
// AMBER: an op-amp stage that cuts its own lows and pushes the mids (2 to about 140 times around 1 kHz) into a pair of germanium
// diodes, with the clean guitar mixed back in under it. GAIN moves two things at once, as on the real one: the gain, and how much of
// the clean mids is left, while the clean lows stay. That mix is why chords stay readable with the gain up. The stages, diodes, mixer
// and TREBLE use the known values. The network that shapes the clean path is not traced; it is set so that GAIN 0 plays flat.
struct AmberDrive
{
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        auto& c = clip;                                  // nodes: 0 after the coupling capacitor, 1 the diodes, 2 the mixer's side, 3 its treble branch
        c.begin();
        c.cap (c.Drv, 0, 1e-6, sr); c.res (0, 1, 1e3); c.cap (1, 2, 1e-6, sr);
        c.res (2, c.Gnd, 47e3); c.res (2, 3, 22e3); c.cap (3, c.Gnd, 2.2e-9, sr);
        c.finish();
        auto& d = dry;                                   // the clean path, lifted above 500 Hz to undo the mixer's low-pass
        d.begin(); d.cap (d.Drv, 0, 4.7e-9, sr); d.res (0, d.Gnd, 5.6e3); d.finish();
        kLow = 1.0 - std::exp (-1.0 / (1500.0 * 1e-6 * sr));
        kHp = std::exp (-2.0 * 3.14159265358979323846 * 1.6 / sr);
        set (0.35f, 0.5f);
        clear();
    }
    void set (float gain, float treble) noexcept
    {
        const double g = gain;
        auto& p = pre;                                   // nodes: 0 after the input capacitor, 1 the op amp's input
        p.begin(); p.cap (p.Drv, 0, 100e-9, sr); p.res (0, p.Gnd, 50.0 + 100e3 * g); p.cap (0, 1, 68e-9, sr); p.res (1, p.Gnd, 10e3); p.finish();
        auto& l = leg;                                   // from the op amp's other input to ground
        l.begin(); l.res (l.Drv, 0, 15e3); l.cap (l.Drv, 0, 82e-9, sr); l.res (0, l.Gnd, 2e3 + 100e3 * (1.0 - g)); l.finish();
        cleanMid = 1.0 - 0.7 * g;
        const double t = treble;
        ga = 1.0 / (1.8e3 + 10e3 * (1.0 - t)); gb = 1.0 / (4.7e3 + 10e3 * t);
    }
    void clear() noexcept { pre.clear(); leg.clear(); clip.clear(); dry.clear(); f1 = f2 = m1 = m2 = w1 = w2 = low = hx = hy = d1 = 0; }

    // volts in, volts out with LEVEL fully up
    inline double tick (double in) noexcept
    {
        hy = kHp * (hy + in - hx); hx = in;
        const double x = hy;
        low += kLow * (x - low);

        pre.pre(); pre.solve (x); pre.commit (x);
        const double p = pre.v[1];
        leg.pre(); leg.solve (p);
        const double i = leg.gIn * p + leg.iIn;
        leg.commit (p);
        const double kf = 390e-12 * sr;
        double f = (i + kf * (2.0 * f1 - 0.5 * f2)) / (1.0 / 422e3 + 1.5 * kf), o = p + f;
        if (o > 3.9) { o = 3.9; f = o - p; } else if (o < -3.9) { o = -3.9; f = o - p; }     // the op amp's 9 V supply
        f2 = f1; f1 = f;

        clip.pre(); clip.solve (o);
        const double at = clip.v[1], r = clip.inv[1][1], v = diodePair (at, r, 2.0e-7, 1.3 * kThermal, d1);
        d1 = v;
        clip.inject (1, (v - at) / r);
        clip.commit (o);

        const double c = low + cleanMid * (x - low);
        dry.pre(); dry.solve (c); dry.commit (c);
        const double sum = clip.v[2] / 47e3 + (clip.v[2] - clip.v[3]) / 22e3 + c / 65e3 + dry.v[0] / 5.6e3;
        const double km = 820e-12 * sr;
        const double m = clampd ((sum + km * (2.0 * m1 - 0.5 * m2)) / (1.0 / 392e3 + 1.5 * km), 8.5);
        m2 = m1; m1 = m;

        const double kw = 3.9e-9 * sr, h = kw * (2.0 * w1 - 0.5 * w2), q = 1.0 + 100e3 * gb;
        const double w = (m * (ga - gb) + h * q) / (ga + gb + 1.5 * kw * q);
        const double y = m + 100e3 * (1.5 * kw * w - h);
        w2 = w1; w1 = w;
        return clampd (y, 8.5);
    }

private:
    static double clampd (double v, double lim) noexcept { return v > lim ? lim : v < -lim ? -lim : v; }
    double sr = 192000, cleanMid = 1, ga = 1, gb = 1, kLow = 0, kHp = 0;
    double f1 = 0, f2 = 0, m1 = 0, m2 = 0, w1 = 0, w2 = 0, low = 0, hx = 0, hy = 0, d1 = 0;
    LinearNet<2, 2> pre;
    LinearNet<1, 1> leg, dry;
    LinearNet<4, 3> clip;
};

//==============================================================================
// DUO, MID: an op-amp stage with silicon diodes inside its feedback loop. The diodes only squeeze what the stage adds, so the clean
// guitar always rides on top, and below 720 Hz the stage adds less and less: that is the mid hump and the tight low end.
struct MidDrive
{
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        kHp = std::exp (-2.0 * 3.14159265358979323846 * 15.6 / sr);
        set (0.3f, 0.5f);
        clear();
    }
    void set (float gain, float tone) noexcept
    {
        gf = 1.0 / (51e3 + 500e3 * audioTaper (gain));
        // The tone control sits between the two inputs of the second op amp, so one end cuts the highs and the other gives them back.
        const double a = 900.0 + 20e3 * tone, b = 900.0 + 20e3 * (1.0 - tone), kp = 0.22e-6 * sr, kw = 0.22e-6 * sr;
        ga = 1.0 / a; gb = 1.0 / b;
        gw = 1.0 / (220.0 + 1.0 / (1.5 * kw));
        const double a11 = 1e-3 + 1e-4 + 1.5 * kp + ga, a12 = -ga, a21 = -(ga + gb), a22 = ga + gb + gw, det = 1.0 / (a11 * a22 - a12 * a21);
        i11 = a22 * det; i12 = -a12 * det; i21 = -a21 * det; i22 = a11 * det;
    }
    void clear() noexcept { q1 = q2 = f1 = f2 = p1 = p2 = w1 = w2 = hx = hy = 0; }

    inline double tick (double in) noexcept
    {
        hy = kHp * (hy + in - hx); hx = in;
        const double kg = 47e-9 * sr, q = (2.0 * q1 - 0.5 * q2) / 1.5;
        const double i = (hy - q) / (4700.0 + 1.0 / (1.5 * kg));
        q2 = q1; q1 = hy - i * 4700.0;
        const double kf = 51e-12 * sr, r = 1.0 / (gf + 1.5 * kf);
        const double f = diodePair ((i + kf * (2.0 * f1 - 0.5 * f2)) * r, r, 2.52e-9, 1.752 * kThermal, f1);
        f2 = f1; f1 = f;
        const double o = hy + f;

        const double k = 0.22e-6 * sr, e = (2.0 * w1 - 0.5 * w2) / 1.5;
        const double b1 = o * 1e-3 + k * (2.0 * p1 - 0.5 * p2), b2 = gw * e;
        const double p = i11 * b1 + i12 * b2, w = i21 * b1 + i22 * b2;
        p2 = p1; p1 = p;
        w2 = w1; w1 = w - (w - e) * gw * 220.0;
        return p + 1000.0 * (p - w) * gb;
    }

private:
    double sr = 192000, kHp = 0, gf = 1, ga = 1, gb = 1, gw = 1, i11 = 1, i12 = 0, i21 = 0, i22 = 1;
    double q1 = 0, q2 = 0, f1 = 0, f2 = 0, p1 = 0, p2 = 0, w1 = 0, w2 = 0, hx = 0, hy = 0;
};

//==============================================================================
// FUZZ: two transistors, a dozen parts. It has next to no input impedance, so it does not take the guitar's voltage but its current, and
// what limits that current is the pickup itself. The engine only gets a voltage, so the pickup is put back in front of it: coil,
// resistance, cable and volume control (kCoil and so on, a typical guitar). Without it the fuzz is harsh and stays dirty at any
// volume. The guitar's volume control adds a lot of resistance when it is turned down, which is what cleans the real thing up; that
// position is guessed from how strong the guitar has been over the last moments, so turning it down (or playing softly for a while) clears the sound.
//
// Solved per sample for the four free voltages (both transistors complete, so also when they are shut or saturated).
struct FuzzPair
{
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        hold = 0; att = 1.0 - std::exp (-1.0 / (0.002 * sr)); rel = 1.0 - std::exp (-1.0 / (0.35 * sr));
        kOut = std::exp (-2.0 * 3.14159265358979323846 * 32.0 / sr);
        set (0.7f, 0.5f, false);
        clear();
    }

    // bias: 0.5 is a healthy pedal. Below it the battery dies: the sound spits, then gates. Above it the second transistor runs hot and fat.
    void set (float fuzz, float bias, bool silicon) noexcept
    {
        si = silicon;
        const double f = fuzz, b = bias;
        is = si ? 2.0e-14 : 1.0e-6; ib1 = 1.0 / (si ? 220.0 : 80.0); ib2 = 1.0 / (si ? 300.0 : 120.0); ibr = si ? 0.25 : 0.1;
        cbc = si ? 6e-12 : 90e-12;
        const double low = b < 0.5 ? 1.0 - 2.0 * b : 0.0, high = b > 0.5 ? 2.0 * b - 1.0 : 0.0;
        vcc = 9.0 - 4.4 * low;
        const double r3 = (si ? 5.6e3 : 8.2e3) * (1.0 + 0.9 * low + 1.2 * high);
        gc1 = 1.0 / 33e3; gc2 = 1.0 / (r3 + kTap);
        upper = 5.0 + 1000.0 * (1.0 - f); gLower = 1.0 / (1.0 + 1000.0 * f);
    }

    void clear() noexcept
    {
        // resting point, with every capacitor open
        vb = si ? 0.62 : 0.12; vc = 2.0 * vb; ve = vb; vk = 0.5 * vcc;
        const double ge = 1.0 / (upper + 1.0 / gLower);
        for (int i = 0; i < 200; ++i) if (step (1.0e-9, 0.0, 0.0, 0.0, 0.0, ge, 0.0)) break;
        const double w = ve * ge / gLower;
        coil1 = coil2 = 0; jack1 = jack2 = 0; in1 = in2 = -vb; m1 = m2 = vb - vc; n1 = n2 = vc - vk; e1 = e2 = w;
        lastOut = (vcc - vk) * gc2 * kTap; out = 0;
    }

    inline double tick (double x) noexcept
    {
        const double a = std::fabs (x);
        hold += (a > hold ? att : rel) * (a - hold);
        const double full = std::min (1.0, hold * (1.0 / 0.22)), knob = 60e3 * (1.0 - full) * (1.0 - full);

        // the guitar as seen by the pedal: x behind (coil and volume control) beside cable and pot, then the input capacitor
        const double zl = 1.5 * kCoil * sr, gl = 1.0 / (kCoilOhm + knob + zl), jl = gl * kCoil * sr * (2.0 * coil1 - 0.5 * coil2);
        const double kc = kCable * sr, gp = 1.0 / kPot;
        const double gs = gl + 1.5 * kc + gp, js = jl - kc * (2.0 * jack1 - 0.5 * jack2);       // current out of the guitar: gs (x - v) + js
        const double ki = kIn * sr, qi = (2.0 * in1 - 0.5 * in2) / 1.5;                             // qi: what the input capacitor remembers, guitar side minus base
        const double g = 1.0 / (1.0 / gs + 1.0 / (1.5 * ki)), e = x + js / gs - qi;

        const double km = cbc * sr, hm = km * (2.0 * m1 - 0.5 * m2), hn = km * (2.0 * n1 - 0.5 * n2);
        const double kw = kEmitter * sr, gw = gLower + 1.5 * kw, hw = kw * (2.0 * e1 - 0.5 * e2);
        const double ge = 1.0 / (upper + 1.0 / gw), je = ge * hw / gw;
        for (int i = 0; i < 16; ++i) if (step (g, e, 1.5 * km, hm, hn, ge, je)) break;
        if (! (std::fabs (vb) < 30.0 && std::fabs (vc) < 30.0 && std::fabs (ve) < 30.0 && std::fabs (vk) < 30.0)) { clear(); return 0.0; }

        const double i = g * (e - vb), v = vb + qi + i / (1.5 * ki);                               // current into the pedal, voltage at the jack
        in2 = in1; in1 = v - vb;
        const double il = gl * (x - v) + jl;
        coil2 = coil1; coil1 = il; jack2 = jack1; jack1 = x - v;
        m2 = m1; m1 = vb - vc; n2 = n1; n1 = vc - vk;
        const double w = ve - upper * (ge * ve - je);
        e2 = e1; e1 = w;

        const double o = (vcc - vk) * gc2 * kTap;                                                  // the tap on the second collector
        out = kOut * (out + o - lastOut); lastOut = o;
        return si ? out : -out;                                                                    // the germanium one is built upside down
    }
    double vb = 0, vc = 0, ve = 0, vk = 0;
   #ifdef KAHOL_DRIVE_COUNT
    long iterations = 0;
   #endif

private:
    static constexpr double kCoil = 3.0, kCoilOhm = 7.5e3, kCable = 500e-12, kPot = 330e3, kIn = 2.2e-6, kEmitter = 20e-6, kTap = 470.0, kBack = 1.0 / 100e3;

    static inline double expo (double v) noexcept { return std::exp (std::min (v / kThermal, 60.0)); }

    // one Newton step; true once it has settled
    inline bool step (double g, double e, double gm, double hm, double hn, double ge, double je) noexcept
    {
        const double t = 1.0 / kThermal;
        const double f1 = is * expo (vb), r1 = is * expo (vb - vc), f2 = is * expo (vc - ve), r2 = is * expo (vc - vk);
        const double br = 1.0 + ibr;
        const double ic1 = f1 - is - (r1 - is) * br, ibq1 = (f1 - is) * ib1 + (r1 - is) * ibr;
        const double ic2 = f2 - is - (r2 - is) * br, ibq2 = (f2 - is) * ib2 + (r2 - is) * ibr;
        const double c1 = gm * (vb - vc) - hm, c2 = gm * (vc - vk) - hn;

        // currents leaving each node: base 1, collector 1 (base 2), emitter 2, collector 2
        const double Fb = ibq1 + kBack * (vb - ve) - g * (e - vb) + c1;
        const double Fc = ic1 + (vc - vcc) * gc1 + ibq2 - c1 + c2;
        const double Fe = -ic2 - ibq2 + kBack * (ve - vb) + ge * ve - je;
        const double Fk = ic2 + (vk - vcc) * gc2 - c2;

        const double df1 = f1 * t, dr1 = r1 * t, df2 = f2 * t, dr2 = r2 * t;
        const double bb = df1 * ib1 + dr1 * ibr + kBack + g + gm, bc = -dr1 * ibr - gm, be = -kBack;
        const double cb = df1 - dr1 * br - gm, cc = dr1 * br + gc1 + df2 * ib2 + dr2 * ibr + 2.0 * gm, ce = -df2 * ib2, ck = -dr2 * ibr - gm;
        const double eb = -kBack, ec = -df2 + dr2 * br - df2 * ib2 - dr2 * ibr, ee = df2 + df2 * ib2 + kBack + ge, ek = -dr2 * br + dr2 * ibr;
        const double kc = df2 - dr2 * br - gm, ke = -df2, kk = dr2 * br + gc2 + gm;

        // collector 2 first, then emitter 2, which leaves two unknowns
        const double ik = 1.0 / kk, cc_ = cc - ck * kc * ik, ce_ = ce - ck * ke * ik, Fc_ = Fc - ck * Fk * ik;
        const double ec_ = ec - ek * kc * ik, ee_ = ee - ek * ke * ik, Fe_ = Fe - ek * Fk * ik;
        const double ie = 1.0 / ee_;
        const double bb2 = bb - be * eb * ie, bc2 = bc - be * ec_ * ie, Fb2 = Fb - be * Fe_ * ie;
        const double cb2 = cb - ce_ * eb * ie, cc2 = cc_ - ce_ * ec_ * ie, Fc2 = Fc_ - ce_ * Fe_ * ie;
        const double det = 1.0 / (bb2 * cc2 - bc2 * cb2);
        const double db = -(Fb2 * cc2 - Fc2 * bc2) * det, dc = -(bb2 * Fc2 - cb2 * Fb2) * det;
        const double de = -(Fe_ + eb * db + ec_ * dc) * ie, dk = -(Fk + kc * dc + ke * de) * ik;

        // no junction may jump far up its exponential in one step
        const double up = std::max (std::max (db, db - dc), std::max (dc - de, dc - dk)), most = std::max (std::max (std::fabs (db), std::fabs (dc)), std::max (std::fabs (de), std::fabs (dk)));
        double s = up > 0.09 ? 0.09 / up : 1.0;
        if (most * s > 2.0) s = 2.0 / most;
        vb += s * db; vc += s * dc; ve += s * de; vk += s * dk;
       #ifdef KAHOL_DRIVE_COUNT
        ++iterations;
       #endif
        return most < 1.0e-3;
    }

    bool si = false;
    double sr = 192000, is = 1e-6, ib1 = 0.01, ib2 = 0.01, ibr = 0.2, cbc = 0, vcc = 9, gc1 = 1, gc2 = 1, upper = 1, gLower = 1;
    double coil1 = 0, coil2 = 0, jack1 = 0, jack2 = 0, in1 = 0, in2 = 0, m1 = 0, m2 = 0, n1 = 0, n2 = 0, e1 = 0, e2 = 0, lastOut = 0, out = 0, kOut = 0;
    double hold = 0, att = 1, rel = 1;
};
} // namespace kahol
