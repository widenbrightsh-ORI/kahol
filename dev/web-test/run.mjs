import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required'] });
const p = await b.newPage({ viewport: { width: 1280, height: 900 } });
const errs = [];
p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
await p.goto('file:///home/claude/kahol/index.html');
await p.waitForTimeout(800);
const res = await p.evaluate(async (arg) => {
  const { buildRig, makeDemo, DEFAULTS, PRESETS } = window.KAHOL;
  const sr = 48000, demo = makeDemo(sr);
  const stat = (d) => { let s = 0, pk = 0, dc = 0, nan = 0; for (let i = 0; i < d.length; i++) { const v = d[i]; if (!isFinite(v)) nan++; s += v * v; dc += v; if (Math.abs(v) > pk) pk = Math.abs(v); } return { rms: +(10 * Math.log10(s / d.length + 1e-12)).toFixed(1), pk: +(20 * Math.log10(pk + 1e-9)).toFixed(1), dc: +(dc / d.length).toFixed(4), nan }; };
  const band = (d, f0, f1) => { // crude band energy via Goertzel on a few freqs
    let e = 0; const N = Math.min(d.length, 1 << 16), off = 48000; for (let f = f0; f < f1; f *= 1.12) { const w = 2 * Math.PI * f / sr, c = 2 * Math.cos(w); let s1 = 0, s2 = 0; for (let i = 0; i < N; i++) { const s0 = d[off + i] + c * s1 - s2; s2 = s1; s1 = s0; } e += s1 * s1 + s2 * s2 - c * s1 * s2; } return +(10 * Math.log10(e / N / N + 1e-15)).toFixed(1); };
  const render = async (over, os = '4x', input = demo) => {
    const ctx = new OfflineAudioContext(2, Math.round(sr * 7), sr);
    const S = { ...DEFAULTS, ...over };
    const rig = buildRig(ctx, S); rig.out.connect(ctx.destination); rig.applyAll(); rig.setOversample(os);
    const buf = ctx.createBuffer(1, input.length, sr); buf.copyToChannel(input, 0);
    const src = ctx.createBufferSource(); src.buffer = buf; src.loop = true; src.connect(rig.src); src.start();
    const out = await ctx.startRendering();
    return [out.getChannelData(0), out.getChannelData(1)];
  };
  const R = { demo: stat(demo), rows: [] };
  const cases = arg.cases || [
    ...['glass', 'head', 'edge', 'stack', 'trio'].map(a => ['amp ' + a + ' (spring off)', { 'amp.sel': a, 'spring.on': false }]),
    ...PRESETS.map(pr => ['preset ' + pr.name, pr.s]),
  ];
  for (const [name, over] of cases) {
    const t0 = performance.now(); const [L, Rr] = await render(over);
    R.rows.push({ name, ...stat(L), rmsR: stat(Rr).rms, lo: band(L, 80, 250), mid: band(L, 400, 1200), hi: band(L, 2500, 5000), air: band(L, 8000, 14000), ms: Math.round(performance.now() - t0) });
  }
  return R;
}, {});
console.log('demo', JSON.stringify(res.demo));
for (const r of res.rows) console.log(JSON.stringify(r));
console.log('errors:', JSON.stringify(errs));
await p.screenshot({ path: 'shot.png', fullPage: true });
await b.close();
