// Plays a dry guitar file through one sound and writes the result, or prints measurements of the effects after the microphone.
//   effects play in.wav out.wav "<factory sound>" [key=value ...]    16/24/32 bit PCM or float in. Keys are those of KAHOL_FLOATS and
//                                                                    KAHOL_BOOLS; unknown keys are skipped, so older engines can be
//                                                                    built from the same file for a before and after.
//   effects cpu                                                      cost of each effect alone, share of one core
// Build: g++ -std=c++17 -O2 -I Source dev/render/effects.cpp -o /tmp/effects
#include "KaholDSP.h"
#include <chrono>
#include <cstdlib>
#include <string>
using namespace kahol;

static std::vector<float> readWav (const char* path, int& sr)
{
    std::vector<float> out; FILE* f = std::fopen (path, "rb"); if (f == nullptr) return out;
    char id[5] {}; std::uint32_t size = 0; int ch = 1, bits = 16, fmt = 1; std::fseek (f, 12, SEEK_SET);
    while (std::fread (id, 1, 4, f) == 4 && std::fread (&size, 4, 1, f) == 1)
    {
        std::vector<unsigned char> d (size); if (std::fread (d.data(), 1, size, f) != size) break;
        if (std::string (id) == "fmt ") { fmt = d[0]; ch = d[2]; std::memcpy (&sr, &d[4], 4); bits = d[14]; }
        if (std::string (id) == "data")
            for (size_t i = 0, b = (size_t) bits / 8; i + b * (size_t) ch <= d.size(); i += b * (size_t) ch)
            {
                if (fmt == 3) { float v; std::memcpy (&v, &d[i], 4); out.push_back (v); continue; }
                std::int32_t v = 0; std::memcpy (reinterpret_cast<char*> (&v) + 4 - b, &d[i], b); out.push_back ((float) v / 2147483648.0f);
            }
        if (size & 1) std::fseek (f, 1, SEEK_CUR);
    }
    std::fclose (f); return out;
}

static void writeWav (const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen (path, "wb"); const std::uint32_t n = (std::uint32_t) L.size() * 4, riff = 36 + n, sixteen = 16, rate = (std::uint32_t) sr, bytes = rate * 4;
    const std::uint16_t pcm = 1, two = 2, four = 4, bits = 16;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f); std::fwrite (&sixteen, 4, 1, f); std::fwrite (&pcm, 2, 1, f); std::fwrite (&two, 2, 1, f);
    std::fwrite (&rate, 4, 1, f); std::fwrite (&bytes, 4, 1, f); std::fwrite (&four, 2, 1, f); std::fwrite (&bits, 2, 1, f); std::fwrite ("data", 1, 4, f); std::fwrite (&n, 4, 1, f);
    for (size_t i = 0; i < L.size(); ++i) for (float v : { L[i], R[i] }) { const auto s = (std::int16_t) std::lround (clampf (v, -1.0f, 1.0f) * 32767.0f); std::fwrite (&s, 2, 1, f); }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    if (argc > 4 && std::string (argv[1]) == "play")
    {
        int sr = 48000; const auto in = readWav (argv[2], sr);
        Params p; for (const auto& pr : presets()) if (std::string (pr.name) == argv[4]) p = applyPreset (pr, Params());
        for (int a = 5; a < argc; ++a)
        {
            const std::string s (argv[a]); const auto eq = s.find ('='); const std::string key = s.substr (0, eq); const float v = (float) std::atof (s.c_str() + eq + 1);
            for (int i = 0; i < NF; ++i) if (key == kFloats[i].key) p.f[i] = v;
            for (int i = 0; i < NB; ++i) if (key == kBools[i].key) p.b[i] = v > 0.5f;
        }
        const int os = 4; Rig rig; rig.prepare (sr, os); rig.setParams (p);
        Biquad u1, d1; u1.set (Biquad::LP, sr * os, sr * 0.42, -3.0); d1 = u1; Biquad u2 = u1, d2 = u1;
        std::vector<float> L (in.size()), R (in.size());
        for (size_t at = 0; at < in.size(); at += 128)
        {
            const int n = (int) std::min<size_t> (128, in.size() - at); float up[128 * 4], mono[128];
            for (int i = 0; i < n * os; ++i) up[i] = (float) u2.tick (u1.tick (i % os ? 0.0 : (double) os * in[at + (size_t) (i / os)]));
            rig.processFront (up, n * os);
            for (int i = 0; i < n * os; ++i) { const double y = d2.tick (d1.tick (up[i])); if (i % os == 0) mono[i / os] = (float) y; }
            rig.processBack (mono, L.data() + at, R.data() + at, n); rig.processMaster (L.data() + at, R.data() + at, n);
        }
        writeWav (argv[3], L, R, sr); return 0;
    }

    const double sr = 48000; const int n = (int) sr * 10; std::vector<float> x ((size_t) n), L (x), R (x);
    for (int i = 0; i < n; ++i) x[(size_t) i] = 0.2f * (float) (std::sin (i * 0.03) + std::sin (i * 0.041)) * std::exp (-(float) (i % 24000) / 9000.0f);
    const int on[] = { -1, compOn, tremOn, springOn, chorusOn, echoOn, shimOn }; double base = 0;
    for (int e : on)
    {
        Params p; p.b[springOn] = false; if (e >= 0) p.b[e] = true;
        double best = 1e9;
        for (int t = 0; t < 3; ++t)
        {
            Rig rig; rig.prepare (sr, 1); rig.setParams (p); const auto t0 = std::chrono::steady_clock::now();
            for (int at = 0; at < n; at += 128) rig.processBack (x.data() + at, L.data() + at, R.data() + at, std::min (128, n - at));
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
        if (e < 0) base = best;
        std::printf ("%-8s %.2f%% of a core\n", e < 0 ? "nothing" : kBools[e].label, 100.0 * (e < 0 ? best : best - base) / 10.0);
    }
    return 0;
}
