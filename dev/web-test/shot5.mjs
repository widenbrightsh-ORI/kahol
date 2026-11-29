import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
import { readFileSync, writeFileSync } from 'node:fs';
{ const src = readFileSync('/home/claude/kahol/index.html', 'utf8'); const inc = readFileSync('/home/claude/kahol/test/fontface.inc', 'utf8');
  const marker = 'rel="stylesheet">'; const i = src.indexOf(marker); writeFileSync('/home/claude/kahol/test/fontcheck2.html', src.slice(0, i + marker.length) + '\n' + inc + src.slice(i + marker.length)); }
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--allow-file-access-from-files'] });
for (const [name, scheme, w, hgt, what] of [['c_light', 'light', 1280, 620, 'top'], ['c_dark', 'dark', 1280, 620, 'top'], ['c_phone', 'light', 390, 900, 'top'], ['c_guide', 'light', 1280, 900, 'guide'], ['c_guide_dark_phone', 'dark', 390, 900, 'guide']]) {
  const p = await b.newPage({ viewport: { width: w, height: hgt }, colorScheme: scheme, deviceScaleFactor: w < 500 ? 2 : 1 });
  await p.goto('file:///home/claude/kahol/test/fontcheck2.html'); await p.evaluate(() => { try { localStorage.clear(); } catch (e) {} }); await p.reload(); await p.waitForTimeout(600);
  await p.keyboard.press('Shift+Digit2'); await p.keyboard.press('1'); await p.waitForTimeout(300);
  if (what === 'guide') { await p.click('#guideBtn'); await p.waitForTimeout(900); }
  else { const y = await p.evaluate(() => document.querySelector('.session').getBoundingClientRect().top + scrollY - 16); await p.evaluate(y => window.scrollTo(0, y), y); await p.waitForTimeout(400); }
  await p.screenshot({ path: `${name}.png` });
  await p.close();
}
await b.close();
