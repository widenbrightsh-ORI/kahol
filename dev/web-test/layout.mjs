import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
import { readFileSync, writeFileSync } from 'node:fs';
{ const src = readFileSync('/home/claude/kahol/index.html', 'utf8'); const inc = readFileSync('/home/claude/kahol/test/fontface.inc', 'utf8');
  const marker = 'rel="stylesheet">'; const i = src.indexOf(marker); writeFileSync('/home/claude/kahol/test/fontcheck2.html', src.slice(0, i + marker.length) + '\n' + inc + src.slice(i + marker.length)); }
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--allow-file-access-from-files'] });
const errs = [];
for (const w of [320, 360, 390, 430, 480, 481, 600, 680, 681, 720, 721, 768, 820, 900, 999, 1000, 1024, 1119, 1120, 1280, 1440, 1920]) {
  const p = await b.newPage({ viewport: { width: w, height: 900 } });
  p.on('pageerror', e => errs.push(w + ' ' + e)); p.on('console', m => { if (m.type() === 'error') errs.push(w + ' ' + m.text()); });
  await p.goto('file:///home/claude/kahol/test/fontcheck2.html'); await p.waitForTimeout(350);
  const out = [];
  for (const a of ['glass', 'head', 'edge', 'stack', 'trio']) {
    await p.click('#tab-' + a); await p.waitForTimeout(60);
    out.push(await p.evaluate((a) => {
      const t = document.querySelector('.tile-' + a), fp = t.querySelector('.faceplate');
      const ks = [...fp.querySelectorAll('.knob')], sws = fp.querySelector('.fp-sws'), sep = fp.querySelector('.sep');
      const rows = new Set(ks.map(k => Math.round(k.getBoundingClientRect().top))).size;
      const k0 = ks[0].getBoundingClientRect(); const s = sws && sws.getBoundingClientRect();
      const sepOn = sep && getComputedStyle(sep).display !== 'none';
      const wrapped = s ? s.top > k0.bottom - 4 : false;
      const tr = t.getBoundingClientRect(); const over = [...t.querySelectorAll('*')].some(e => { const r = e.getBoundingClientRect(); return r.width && (r.right > tr.right + .5 || r.left < tr.left - .5); });
      return `${a}:${rows}r${s ? (wrapped ? ' sws-wrap' : ' sws-inline') : ''}${sepOn ? ' sep' : ''}${sepOn && wrapped ? ' !!SEP+WRAP' : ''}${over ? ' !!OVERFLOW' : ''}`;
    }, a));
  }
  const g = await p.evaluate(() => {
    const doc = document.documentElement; const res = { ov: doc.scrollWidth > doc.clientWidth ? '!!HSCROLL ' + doc.scrollWidth : '' };
    res.mods = [...document.querySelectorAll('.mods')].map(m => { const rows = {}; [...m.children].forEach(c => { const y = Math.round(c.getBoundingClientRect().top); rows[y] = (rows[y] || 0) + 1; }); return Object.values(rows).join('+'); }).join(' | ');
    res.knobRows = [...document.querySelectorAll('.mod')].map(m => { const ks = [...m.querySelectorAll('.knob')]; const r = {}; ks.forEach(k => { const y = Math.round(k.getBoundingClientRect().top); r[y] = (r[y] || 0) + 1; }); return Object.values(r).join('/'); }).join(' ');
    res.clip = [...document.querySelectorAll('.mod,.amp-tabs button,.bar-in,.session,.cab,.status,.seg button,.slot,.board,.s-guitar,.s-guitar .ghost')].filter(e => e.scrollWidth > e.clientWidth + 1).map(e => e.className || e.id).join(',');
    const lab = [...document.querySelectorAll('.mods .knobs')].some(kn => { const ls = [...kn.querySelectorAll('.k-label')].map(l => l.getBoundingClientRect()); return ls.some((a, i) => ls.some((b, j) => j > i && Math.abs(a.top - b.top) < 3 && a.right > b.left - 1 && b.right > a.left - 1)); });
    res.lab = lab ? '!!LABEL-COLLIDE' : '';
    const bar = document.querySelector('.bar-in'); res.barH = Math.round(bar.getBoundingClientRect().height);
    const sc = document.getElementById('scope'); const sr = sc.getBoundingClientRect(); res.scope = `${Math.round(sr.width)}x${Math.round(sr.height)} px ${sc.width}x${sc.height}`;
    const seg = [...document.querySelectorAll('#srcSeg button')].map(b => Math.round(b.getBoundingClientRect().height)); res.seg = seg.join('/');
    return res;
  });
  console.log(String(w).padStart(4), g.ov, 'mods', g.mods, '| knobs', g.knobRows, '| bar', g.barH, 'seg', g.seg, '| scope', g.scope, g.clip ? '!!CLIP ' + g.clip : '', g.lab, '\n     ', out.join('  '));
  await p.close();
}
console.log('errors:', errs.length ? errs : 'none');
await b.close();
