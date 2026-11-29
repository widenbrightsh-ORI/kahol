// Dump reference renders from the browser engine (no oversampling) for comparison with the C++ port.
import { open } from './lib.mjs';
import fs from 'fs';
const { b, p, errs } = await open();
const OUT = '/home/claude/kahol-plugin/test/ref';
fs.mkdirSync(OUT, { recursive: true });
const cases = {
  glass: { 'spring.on': false },
  head: { 'amp.sel': 'head', 'spring.on': false },
  edge: { 'amp.sel': 'edge', 'spring.on': false, 'edge.gain': .8, 'edge.thick': true, 'edge.bright': true },
  trio: { 'amp.sel': 'trio', 'spring.on': false },
  headhot: { 'amp.sel': 'head', 'spring.on': false, 'head.gain': 1, 'head.master': .9, 'head.boost': true, 'head.bright': true },
  lift: { 'spring.on': false, 'lift.on': true, 'lift.level': .7, 'lift.grit': true },
  sweep: { 'spring.on': false, 'sweep.on': true },
  sweepdown: { 'spring.on': false, 'sweep.on': true, 'sweep.down': true, 'sweep.hi': true, 'sweep.fast': false, 'sweep.sens': .8 },
  amber: { 'spring.on': false, 'amber.on': true, 'amber.gain': .6, 'amber.treble': .7 },
  duomid: { 'spring.on': false, 'duo.on': true, 'duo.gain': .6 },
  duoopen: { 'spring.on': false, 'duo.on': true, 'duo.gain': .6, 'duo.open': true, 'duo.tone': .7 },
  slap: { 'spring.on': false, 'slap.on': true, 'slap.fb': .5, 'slap.blend': .6 },
  gate: { 'spring.on': false, 'in.gate': .9, 'in.gain': .5 },
  comp: { 'spring.on': false, 'comp.on': true, 'comp.amt': .7 },
  trem: { 'spring.on': false, 'trem.on': true, 'trem.depth': .9 },
  tremamp: { 'spring.on': false, 'trem.on': true, 'trem.depth': .9, 'trem.harm': false, 'trem.speed': .7 },
  spring: { 'spring.on': true, 'spring.mix': .7, 'spring.decay': .5 },
  springlong: { 'spring.on': true, 'spring.mix': .7, 'spring.decay': 1, 'spring.tone': .9 },
  echo: { 'spring.on': false, 'echo.on': true, 'echo.mix': .6, 'echo.fb': .5 },
  ping: { 'spring.on': false, 'echo.on': true, 'echo.mix': .6, 'echo.fb': .5, 'echo.ping': true, 'echo.time': .4, 'echo.tone': .3 },
  cab: { 'spring.on': false, 'cab.pos': .9, 'cab.dist': .8 },
  glasshot: { 'spring.on': false, 'glass.vol': .9, 'glass.bright': false },
  stack: { 'amp.sel': 'stack', 'spring.on': false },
  stacklead: { 'amp.sel': 'stack', 'spring.on': false, 'stack.lead': true, 'stack.gain': .6 },
  stacktight: { 'amp.sel': 'stack', 'spring.on': false, 'stack.lead': true, 'stack.tight': true, 'stack.gain': .85, 'stack.master': .7, 'stack.pres': .7, 'stack.bass': .6, 'stack.mid': .4, 'stack.treble': .65 },
  stacklow: { 'amp.sel': 'stack', 'spring.on': false, 'stack.gain': .13, 'stack.master': .3 },
  wall: { 'amp.sel': 'stack', 'stack.lead': true, 'stack.tight': true, 'stack.gain': .7, 'stack.bass': .58, 'stack.mid': .48, 'stack.treble': .56, 'stack.pres': .55, 'spring.on': false, 'duo.on': true, 'duo.gain': .2 },
  lead: { 'amp.sel': 'head', 'head.gain': .6, 'head.master': .6, 'head.mid': .62, 'head.boost': true, 'amber.on': true, 'amber.gain': .4, 'duo.on': true, 'duo.gain': .35, 'duo.tone': .55, 'spring.mix': .3, 'echo.on': true, 'echo.time': .62, 'echo.fb': .3, 'echo.mix': .22, 'cab.pos': .45, 'amp.level': .4 },
};
const res = await p.evaluate(async (cases) => {
  const demo = KAHOL.makeDemo(48000), out = { demo: Array.from(demo), r: {} };
  for (const [name, over] of Object.entries(cases)) { const [L, R] = await T.render(over, demo, 'none', 9); out.r[name] = [Array.from(L), Array.from(R)]; }
  // room impulse responses for the C++ port check
  out.plate = Array.from(KAHOL.roomIR(48000, 2.2, false, 11)).slice(0, 4000); out.hall = Array.from(KAHOL.roomIR(48000, 2.2, true, 23)).slice(0, 4000);
  out.spring = Array.from(KAHOL.springIR(48000, 2.2)).slice(0, 6000);
  return out;
}, cases);
const w = (name, arr) => fs.writeFileSync(`${OUT}/${name}.f32`, Buffer.from(new Float32Array(arr).buffer));
w('demo', res.demo); w('ir_plate', res.plate); w('ir_hall', res.hall); w('ir_spring', res.spring);
let cfg = '';
for (const [name, [L, R]] of Object.entries(res.r)) { w(name + '_L', L); w(name + '_R', R); cfg += name + ' ' + Object.entries(cases[name]).map(([k, v]) => k + '=' + (v === true ? 1 : v === false ? 0 : v)).join(' ') + '\n'; }
fs.writeFileSync(`${OUT}/cases.txt`, cfg);
console.log('dumped', Object.keys(res.r).length, 'cases; errors', JSON.stringify(errs));
await b.close();
