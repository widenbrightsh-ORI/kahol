// Conservative check: the engine header must survive the macros that <windows.h> defines.
#include <windows.h>
#include "../Source/KaholDSP.h"
int main() { kahol::Rig r; r.prepare (48000, 2); kahol::Params p; r.setParams (p); float b[64] = {}; float l[64], rr[64]; r.processFront (b, 64); r.processBack (b, l, rr, 64); r.processMaster (l, rr, 64); char t[32]; kahol::formatValue (kahol::FmtInDb, 0.5f, t, sizeof t); return kahol::presets().size() == 7 ? 0 : 1; }
