// Compares the C++ engine against reference renders exported from the browser version.
#include "../Source/KaholDSP.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
using namespace kahol;

static std::vector<float> loadF32 (const std::string& path)
{
    std::ifstream f (path, std::ios::binary | std::ios::ate);
    std::vector<float> v ((size_t) f.tellg() / 4); f.seekg (0); f.read ((char*) v.data(), (std::streamsize) (v.size() * 4)); return v;
}
static bool setKey (Params& p, const std::string& k, float v)
{
    if (k == "amp.sel") return false;
    for (int i = 0; i < NF; ++i) if (k == kFloats[i].key) { p.f[i] = v; return true; }
    for (int i = 0; i < NB; ++i) if (k == kBools[i].key) { p.b[i] = v > 0.5f; return true; }
    std::printf ("  unknown key %s\n", k.c_str()); return false;
}
int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "ref";
    const double sr = 48000;
    auto demo = loadF32 (dir + "/demo.f32");
    std::ifstream cf (dir + "/cases.txt"); std::string line; double worst = -200;
    while (std::getline (cf, line))
    {
        std::istringstream ss (line); std::string name, tok; ss >> name;
        Params p;
        while (ss >> tok)
        {
            auto eq = tok.find ('='); std::string k = tok.substr (0, eq), v = tok.substr (eq + 1);
            if (k == "amp.sel") { for (int a = 0; a < NumAmps; ++a) if (v == kAmpKeys[a]) p.amp = a; }
            else setKey (p, k, std::stof (v));
        }
        auto refL = loadF32 (dir + "/" + name + "_L.f32"), refR = loadF32 (dir + "/" + name + "_R.f32");
        const int n = (int) refL.size();
        Rig rig; rig.prepare (sr, 1); rig.setParams (p);
        std::vector<float> mono ((size_t) n), L ((size_t) n), R ((size_t) n);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = demo[(size_t) i % demo.size()];
        const int blk = 256;
        for (int i = 0; i < n; i += blk) { const int m = std::min (blk, n - i); rig.processFront (mono.data() + i, m); rig.processBack (mono.data() + i, L.data() + i, R.data() + i, m); rig.processMaster (L.data() + i, R.data() + i, m); }
        if (argc > 2) { std::ofstream o (std::string (argv[2]) + "/" + name + "_L.f32", std::ios::binary); o.write ((const char*) L.data(), n * 4); std::ofstream o2 (std::string (argv[2]) + "/" + name + "_R.f32", std::ios::binary); o2.write ((const char*) R.data(), n * 4); }
        double eL = 0, eR = 0, rL = 0, rR = 0, mx = 0; bool bad = false;
        for (int i = 0; i < n; ++i)
        {
            const double dl = L[(size_t) i] - refL[(size_t) i], dr = R[(size_t) i] - refR[(size_t) i];
            eL += dl * dl; eR += dr * dr; rL += (double) refL[(size_t) i] * refL[(size_t) i]; rR += (double) refR[(size_t) i] * refR[(size_t) i];
            mx = std::max (mx, std::max (std::fabs (dl), std::fabs (dr))); if (! std::isfinite (L[(size_t) i])) bad = true;
        }
        const double errDb = 10 * std::log10 ((eL + eR) / (rL + rR + 1e-30) + 1e-30);
        worst = std::max (worst, errDb);
        std::printf ("%-11s ref %6.1f dBFS   error %7.1f dB rel   max diff %.5f %s\n", name.c_str(), 10 * std::log10 (rL / n + 1e-30), errDb, mx, bad ? "NAN!" : "");
    }
    std::printf ("worst relative error %.1f dB\n", worst);
    return 0;
}
