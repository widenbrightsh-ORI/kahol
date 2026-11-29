import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
export async function open() {
  const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required', '--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream'] });
  const p = await b.newPage({ viewport: { width: 1280, height: 900 } });
  const errs = [];
  p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
  p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
  await p.goto('file:///home/claude/kahol/index.html');
  await p.waitForTimeout(600);
  await p.evaluate(() => {
    const sr = 48000; window.T = { sr };
    T.render = async (over, input, os = '4x', secs = 4, loop = true) => {
      const { buildRig, DEFAULTS } = window.KAHOL;
      const ctx = new OfflineAudioContext(2, Math.round(sr * secs), sr);
      const S = { ...DEFAULTS, ...over };
      const rig = buildRig(ctx, S); rig.out.connect(ctx.destination); rig.applyAll(); rig.setOversample(os);
      const buf = ctx.createBuffer(1, input.length, sr); buf.copyToChannel(input, 0);
      const src = ctx.createBufferSource(); src.buffer = buf; src.loop = loop; src.connect(rig.src); src.start();
      const out = await ctx.startRendering();
      return [out.getChannelData(0), out.getChannelData(1)];
    };
    T.rms = (d, a = 0, b = d.length) => { let s = 0; for (let i = a; i < b; i++) s += d[i] * d[i]; return 10 * Math.log10(s / (b - a) + 1e-14); };
    T.pk = (d) => { let m = 0; for (let i = 0; i < d.length; i++) m = Math.max(m, Math.abs(d[i])); return 20 * Math.log10(m + 1e-9); };
    T.goertzel = (d, f, a, n) => { const w = 2 * Math.PI * f / sr, c = 2 * Math.cos(w); let s1 = 0, s2 = 0; for (let i = 0; i < n; i++) { const s0 = d[a + i] + c * s1 - s2; s2 = s1; s1 = s0; } return Math.sqrt(Math.max(0, s1 * s1 + s2 * s2 - c * s1 * s2)) * 2 / n; };
    T.sine = (f, amp, secs) => { const x = new Float32Array(Math.round(sr * secs)); for (let i = 0; i < x.length; i++) x[i] = amp * Math.sin(2 * Math.PI * f * i / sr); return x; };
    T.CLEAN = { 'spring.on': false, 'in.gain': 1 / 3, 'out.master': 30 / 36 };  // master 0 dB
    T.thd = (d, f) => { const a = sr, n = sr; const h1 = T.goertzel(d, f, a, n); let s = 0; for (let k = 2; k <= 8; k++) { const h = T.goertzel(d, f * k, a, n); s += h * h; } return { lvl: +(20 * Math.log10(h1 + 1e-12)).toFixed(1), thd: +(100 * Math.sqrt(s) / (h1 + 1e-12)).toFixed(1), h2: +(20 * Math.log10(T.goertzel(d, 2 * f, a, n) / (h1 + 1e-12) + 1e-9)).toFixed(0), h3: +(20 * Math.log10(T.goertzel(d, 3 * f, a, n) / (h1 + 1e-12) + 1e-9)).toFixed(0) }; };
  });
  return { b, p, errs };
}
