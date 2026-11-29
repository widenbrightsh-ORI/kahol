import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
const p = await b.newPage();
await p.goto('about:blank');
const r = await p.evaluate(async () => {
  const out = {};
  for (const os of ['none', '2x', '4x']) {
    const ctx = new OfflineAudioContext(1, 4800, 48000);
    const buf = ctx.createBuffer(1, 4800, 48000); buf.getChannelData(0)[100] = 0.5;
    const s = ctx.createBufferSource(); s.buffer = buf;
    const w = ctx.createWaveShaper(); const c = new Float32Array(1025); for (let i = 0; i < 1025; i++) c[i] = Math.tanh(2 * (i / 512 - 1)); w.curve = c; w.oversample = os;
    s.connect(w).connect(ctx.destination); s.start();
    const d = (await ctx.startRendering()).getChannelData(0);
    let mi = 0; for (let i = 0; i < d.length; i++) if (Math.abs(d[i]) > Math.abs(d[mi])) mi = i;
    out[os] = mi - 100;
  }
  // convolver latency
  { const ctx = new OfflineAudioContext(1, 4800, 48000);
    const buf = ctx.createBuffer(1, 4800, 48000); buf.getChannelData(0)[100] = 0.5;
    const ir = ctx.createBuffer(1, 9600, 48000); ir.getChannelData(0)[0] = 1;
    const s = ctx.createBufferSource(); s.buffer = buf; const cv = ctx.createConvolver(); cv.normalize = false; cv.buffer = ir;
    s.connect(cv).connect(ctx.destination); s.start();
    const d = (await ctx.startRendering()).getChannelData(0);
    let mi = 0; for (let i = 0; i < d.length; i++) if (Math.abs(d[i]) > Math.abs(d[mi])) mi = i; out.conv = mi - 100; }
  // shaper with nonzero curve at 0 and silent input
  { const ctx = new OfflineAudioContext(1, 4800, 48000);
    const g = ctx.createGain(); const w = ctx.createWaveShaper(); const c = new Float32Array(3); c[0]=-1;c[1]=-1;c[2]=0; w.curve=c;
    const cs = ctx.createConstantSource(); cs.offset.value = 0; cs.start(); cs.connect(w);
    const one = ctx.createConstantSource(); one.offset.value = 1; one.start(); const vca = ctx.createGain(); one.connect(vca); w.connect(vca.gain); vca.connect(ctx.destination);
    const d = (await ctx.startRendering()).getChannelData(0); out.silentShaper = d[2000]; }
  out.fp = !!document.featurePolicy;
  return out;
});
console.log(JSON.stringify(r));
await b.close();
