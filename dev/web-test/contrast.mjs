import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
{ const src = readFileSync('/home/claude/kahol/index.html', 'utf8'); const inc = readFileSync('/home/claude/kahol/test/fontface.inc', 'utf8');
  const marker = 'rel="stylesheet">'; const i = src.indexOf(marker); writeFileSync('/home/claude/kahol/test/fontcheck2.html', src.slice(0, i + marker.length) + '\n' + inc + src.slice(i + marker.length)); }
mkdirSync('/home/claude/kahol/test/clips', { recursive: true });
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--allow-file-access-from-files'] });
for (const scheme of ['light', 'dark']) {
  const p = await b.newPage({ viewport: { width: 1280, height: 900 }, colorScheme: scheme, deviceScaleFactor: 2 });
  await p.goto('file:///home/claude/kahol/test/fontcheck2.html'); await p.waitForTimeout(500);
  await p.addStyleTag({ content: '*{transition:none!important;animation:none!important}' });
  const clip = async (name, sel, pick = 0) => {
    const r = await p.evaluate(({ sel, pick }) => { const e = [...document.querySelectorAll(sel)].filter(x => x.offsetParent !== null)[pick]; if (!e) return null; e.scrollIntoView({ block: 'center' }); const r = e.getBoundingClientRect(); return { x: r.left + scrollX, y: r.top + scrollY, width: r.width, height: r.height }; }, { sel, pick });
    if (!r) { console.log('missing', name); return; }
    writeFileSync(`/home/claude/kahol/test/clips/${scheme}_${name}.png`, await p.screenshot({ clip: r, fullPage: true }));
  };
  await clip('module-switch-inactive', '.mods .sw span:not(.act)');
  await clip('tab-sub-unselected', '.amp-tabs button[aria-selected=false] small');
  await clip('tab-sub-selected', '.amp-tabs button[aria-selected=true] small');
  for (const a of ['glass', 'head', 'edge']) { await p.click('#tab-' + a); await p.waitForTimeout(80); await clip('tile-' + a + '-switch-inactive', '.tile-' + a + ' .sw span:not(.act)'); await clip('tile-' + a + '-switch-inactive-last', '.tile-' + a + ' .sw:last-of-type span:not(.act)'); }
  await p.close();
}
await b.close();
