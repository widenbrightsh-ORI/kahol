#include "../Source/KaholDSP.h"
#include <fstream>
using namespace kahol;
static std::vector<float> loadF32 (const std::string& path) { std::ifstream f (path, std::ios::binary | std::ios::ate); std::vector<float> v ((size_t) f.tellg() / 4); f.seekg (0); f.read ((char*) v.data(), (std::streamsize) (v.size() * 4)); return v; }
static void cmp (const char* name, const std::vector<float>& ref, const std::vector<float>& mine)
{ double e = 0, r = 0; for (size_t i = 0; i < ref.size(); ++i) { const double d = mine[i] - ref[i]; e += d * d; r += (double) ref[i] * ref[i]; } std::printf ("%-8s error %.1f dB rel\n", name, 10 * std::log10 (e / r + 1e-30)); }
int main()
{
    cmp ("plate", loadF32 ("ref/ir_plate.f32"), roomIR (48000, 2.2f, false, 11));
    cmp ("hall", loadF32 ("ref/ir_hall.f32"), roomIR (48000, 2.2f, true, 23));
    SpringTank t; t.prepare (48000); t.setDecay (2.2f); const float g = SpringTank::unitEnergyGain (48000, 2.2f);
    std::vector<float> s (6000); for (int n = 0; n < 6000; ++n) s[(size_t) n] = t.tick (n == 0 ? 1.0f : 0.0f) * g;
    cmp ("spring", loadF32 ("ref/ir_spring.f32"), s);
    return 0;
}
