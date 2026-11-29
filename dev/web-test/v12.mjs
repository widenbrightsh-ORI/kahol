import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required'] });
const p = await b.newPage({ viewport: { width: 1280, height: 900 } });
const errs = []; p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); }); p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
await p.goto('file:///home/claude/kahol/index.html'); await p.evaluate(() => localStorage.clear()); await p.reload(); await p.waitForTimeout(500);
const out = []; const check = (name, cond, extra = '') => out.push(`${cond ? 'PASS' : 'FAIL'}  ${name} ${extra}`);
const st = () => p.evaluate(() => ({ preset: document.getElementById('presetSel').value, active: [...document.querySelectorAll('.slot')].findIndex(e => e.getAttribute('aria-pressed') === 'true'),
  names: [...document.querySelectorAll('.slot span')].map(e => e.textContent), bank: [...document.querySelectorAll('#bankSeg button')].findIndex(e => e.getAttribute('aria-pressed') === 'true'),
  amp: document.querySelector('.amp-tabs [aria-selected=true] b').textContent, input: document.getElementById('k-in-gain').getAttribute('aria-valuetext'),
  gtr: [...document.querySelectorAll('#gtrSeg button')].findIndex(e => e.getAttribute('aria-pressed') === 'true'), gtrNames: [...document.querySelectorAll('#gtrSeg button')].map(e => e.textContent),
  match: document.getElementById('matchRead').textContent, guide: document.getElementById('guide').open }));
const blur = () => p.locator('body').click({ position: { x: 5, y: 500 } });
let s = await st();
check('starts on bank A, guitar 1', s.bank === 0 && s.gtr === 0 && s.gtrNames.join('|') === 'GTR 1|GTR 2|GTR 3', JSON.stringify(s.gtrNames));
await blur();
// banks
await p.keyboard.press('Shift+Digit2'); s = await st();
check('Shift 2 shows bank B with its own sounds', s.bank === 1 && s.names[0] === 'Edge of Breakup' && s.names[7] === 'Slap Shuffle' && s.active === -1, s.names.join('|'));
await p.keyboard.press('4'); await p.waitForTimeout(150); s = await st();
check('key 4 on bank B loads Amber Touch', s.preset === 'Amber Touch' && s.active === 3 && s.amp === 'GLASS');
await p.keyboard.press('Shift+Digit1'); s = await st();
check('Shift 1 back to bank A, nothing lit there', s.bank === 0 && s.active === -1 && s.names[0] === 'Glass Clean');
await p.click('#bankSeg button:nth-child(2)'); s = await st(); check('bank button B', s.bank === 1 && s.active === 3);
// store on bank B slot 7 by the Store button
await p.focus('#k-amber-gain-AMBER'); for (let i = 0; i < 5; i++) await p.keyboard.press('ArrowUp'); await blur();
await p.click('#storeBtn'); await p.keyboard.press('7'); await p.waitForTimeout(1100); s = await st();
check('stored on B7 and named Sound B7', s.names[6] === 'Sound B7' && s.active === 6, s.names[6]);
await p.keyboard.press('Shift+Digit1'); s = await st(); check('bank A slot 7 untouched', s.names[6] === 'Hot Rod Lead');
// amp keys, also with a Hebrew layout (same physical keys)
for (const [code, amp] of [['KeyS', 'STACK'], ['KeyH', 'HEADROOM'], ['KeyE', 'EDGE'], ['KeyT', 'TRIO'], ['KeyG', 'GLASS']]) { await p.keyboard.press(code); await p.waitForTimeout(80); check('key ' + code.slice(3) + ' selects ' + amp, (await st()).amp === amp); }
await p.evaluate(() => document.dispatchEvent(new KeyboardEvent('keydown', { key: 'ד', code: 'KeyS', bubbles: true }))); await p.waitForTimeout(80);
check('the S key with a Hebrew layout selects STACK', (await st()).amp === 'STACK');
// guitars
const in0 = (await st()).input;
await p.focus('#k-in-gain'); for (let i = 0; i < 6; i++) await p.keyboard.press('ArrowUp'); const in1 = (await st()).input; await blur();
await p.keyboard.press('0'); s = await st(); check('key 0 takes guitar 2, which starts at the default INPUT', s.gtr === 1 && s.input === in0, s.input);
await p.focus('#k-in-gain'); for (let i = 0; i < 3; i++) await p.keyboard.press('ArrowDown'); const in2 = (await st()).input; await blur();
await p.keyboard.press('1'); await p.waitForTimeout(150); s = await st(); check('loading a sound leaves INPUT alone', s.input === in2 && s.preset === 'Glass Clean');
await p.click('#gtrSeg button:nth-child(1)'); s = await st(); check('guitar 1 has its own INPUT back', s.gtr === 0 && s.input === in1, s.input);
await p.click('#gtrSeg button:nth-child(2)'); s = await st(); check('guitar 2 has its own INPUT back', s.gtr === 1 && s.input === in2, s.input);
await p.click('#gtrRenBtn'); await p.fill('#gtrName', 'Les Paul Custom'); await p.keyboard.press('Enter'); s = await st();
check('rename, cut to 8 characters', s.gtrNames[1] === 'Les Paul', s.gtrNames[1]);
await p.waitForTimeout(700); await p.reload(); await p.waitForTimeout(500); s = await st();
check('guitars, bank and INPUT survive a reload', s.gtr === 1 && s.gtrNames[1] === 'Les Paul' && s.input === in2 && s.bank === 0);
// level matching needs audio
await p.click('#matchBtn'); s = await st(); check('matching asks for audio first', s.match.includes('הפעל'), s.match);
await p.click('#power'); await p.waitForTimeout(1200);
await p.click('#matchBtn'); await p.waitForTimeout(800); s = await st(); check('matching counts down', s.match.includes('Les Paul') && /\d/.test(s.match), s.match);
await p.waitForTimeout(5200); s = await st();
const db = parseFloat(s.input); check('matching set INPUT from the demo riff (peak -7.5 dBFS, target -8)', s.match.includes('כוון') && Math.abs(db - (-0.5)) < 0.6, `${s.input} | ${s.match}`);
await p.click('#gtrSeg button:nth-child(1)'); s = await st(); check('the other guitar kept its INPUT', s.input === in1);
await p.click('#power');
await p.click('#guideBtn'); await p.waitForTimeout(300); s = await st(); check('guide opens', s.guide);
console.log(out.join('\n')); console.log('errors:', JSON.stringify(errs));
await b.close();
