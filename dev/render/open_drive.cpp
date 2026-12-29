// Measurements of the OPEN side of DUO (Source/OpenDrive.h), the pedal alone.
//  1. small-signal response in dB at GAIN 0, 5 and 10 with TONE at noon, and at both ends of TONE. The trace of the real circuit
//     this was built from shows, at GAIN 5: a bump at 125 Hz, 35 dB from 700 Hz to 5 kHz, 31 dB at 20 kHz.
//  2. harmonics of a 500 Hz sine, by input voltage
//  3. kOpenLevelDb for KaholDSP.h: the level that keeps the pedal at the loudness OPEN had before it became a circuit, over GAIN
// Build: g++ -std=c++17 -O2 -I Source dev/render/open_drive.cpp -o /tmp/open && /tmp/open
#include "KaholDSP.h"
#include <cstdio>
#include <random>
using namespace kahol;
static const double sr = 192000;   // what the plugin runs the pedals at

// Level of each harmonic of a sine, in volts, once the circuit has settled
static std::vector<double> harmonics (float gain, float tone, double f, double volts, int count)
{
    OpenDrive d; d.prepare (sr); d.set (gain, tone);
    const int per = (int) std::lround (sr / f), skip = per * (int) std::ceil (f * 0.2), n = skip + per * (int) std::ceil (f * 0.1);
    std::vector<double> c ((size_t) count + 1), s (c), h (c);
    for (int i = 0; i < n; ++i)
    {
        const double y = d.tick ((float) (volts / OpenDrive::kVolts * std::sin (2 * kPi * i / per)));
        if (i >= skip) for (int k = 1; k <= count; ++k) { c[(size_t) k] += y * std::cos (2 * kPi * k * i / per); s[(size_t) k] += y * std::sin (2 * kPi * k * i / per); }
    }
    for (int k = 1; k <= count; ++k) h[(size_t) k] = 2 * std::hypot (c[(size_t) k], s[(size_t) k]) / (n - skip);
    return h;
}

// Plucked fifths and octaves, -8 dBFS peak: the riff the amps' level tables were made with (dynamics.cpp), at the pedal's rate
static std::vector<float> riff()
{
    const double base = 48000;
    std::vector<float> out ((size_t) (base * 4.5), 0.0f), up;
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1, 1);
    const int roots[] = { 40, 43, 45, 47, 40, 38, 45, 52 };
    for (int k = 0; k < 16; ++k)
        for (int d : { 0, 7, 12 })
        {
            const int len = (int) (base / (440.0 * std::pow (2.0, (roots[k % 8] + d - 69) / 12.0)));
            std::vector<float> buf ((size_t) len); for (auto& v : buf) v = u (rng);
            const size_t start = (size_t) ((0.1 + k * 0.26) * base);
            float prev = 0; int i = 0;
            for (size_t s = start; s < std::min (out.size(), start + (size_t) (0.5 * base)); ++s)
            { const float c = buf[(size_t) i]; buf[(size_t) i] = 0.996f * 0.5f * (c + prev); prev = c; out[s] += c; if (++i >= len) i = 0; }
        }
    float pk = 0; for (float v : out) pk = std::max (pk, std::fabs (v));
    Biquad lp; lp.set (Biquad::LP, sr, 18000, -3.0);
    for (float v : out) for (int j = 0; j < 4; ++j) up.push_back ((float) lp.tick (v * fromDb (-8.0f) / pk));
    return up;
}

int main()
{
    const double freqs[] = { 50, 80, 125, 200, 400, 1000, 3000, 6000, 10000, 16000 };
    std::printf ("response, dB   "); for (double f : freqs) std::printf ("%7.0f", f); std::printf ("\n");
    const float knobs[][2] = { { 0, .5f }, { .5f, .5f }, { 1, .5f }, { .5f, 0 }, { .5f, 1 } };
    for (auto& k : knobs)
    {
        std::printf ("GAIN %2.0f TONE %-2.0f", k[0] * 10, k[1] * 10);
        for (double f : freqs) std::printf ("%7.1f", 20 * std::log10 (harmonics (k[0], k[1], f, 1e-5, 1)[1] / 1e-5));
        std::printf ("\n");
    }
    std::printf ("\nharmonics of 500 Hz, dB under the fundamental (2nd to 7th)\n");
    for (float g : { 0.f, .25f, .5f, .75f, 1.f }) for (double v : { .03, .1, .3, 1. })
    {
        const auto h = harmonics (g, .5f, 500, v, 9); double e = 0;
        for (size_t k = 2; k < h.size(); ++k) e += h[k] * h[k];
        std::printf ("GAIN %4.1f  %.2f V in: %.2f V out, THD %4.1f%% ", g * 10, v, h[1], 100 * std::sqrt (e) / h[1]);
        for (size_t k = 2; k < 8; ++k) std::printf (" %4.0f", 20 * std::log10 (h[k] / h[1]));
        std::printf ("\n");
    }
    // loudness (above 100 Hz) of the earlier OPEN with the riff, LEVEL gain left out, GAIN 0 to 10 in steps of 2
    static const float before[6] = { -25.81f, -24.25f, -23.34f, -23.38f, -24.50f, -26.54f };
    const auto r = riff();
    std::printf ("\nkOpenLevelDb = {");
    for (int i = 0; i < 6; ++i)
    {
        OpenDrive d; d.prepare (sr); d.set ((float) i * 0.2f, 0.5f);
        Biquad hp; hp.set (Biquad::HP, sr, 100, -3.0); double e = 0;
        for (float v : r) { const double y = hp.tick (d.tick (v)); e += y * y; }
        std::printf (" %.2ff,", before[i] - 10 * std::log10 (e / (double) r.size()));
    }
    std::printf (" }\n");
    return 0;
}
