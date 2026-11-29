import { chromium } from '/opt/npm-tools/node_modules/playwright/index.mjs';
const b = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required'] });
const p = await b.newPage({ viewport: { width: 1280, height: 900 } });
const errs = []; p.on('console', m => { if (m.type() === 'error') errs.push(m.text()); }); p.on('pageerror', e => errs.push('PAGEERR ' + e.message));
await p.goto('file:///home/claude/kahol/index.html'); await p.evaluate(() => localStorage.clear()); await p.reload(); await p.waitForTimeout(500);
const ok = []; const check = (name, cond, extra = '') => ok.push(`${cond ? 'PASS' : 'FAIL'}  ${name} ${extra}`);
const st = () => p.evaluate(() => ({ preset: document.getElementById('presetSel').value, active: [...document.querySelectorAll('.slot')].findIndex(e => e.getAttribute('aria-pressed') === 'true'), names: [...document.querySelectorAll('.slot span')].map(e => e.textContent), amp: document.querySelector('.amp-tabs [aria-selected=true] b').textContent, gate: document.getElementById('k-in-gate').getAttribute('aria-valuetext'), input: document.getElementById('k-in-gain').getAttribute('aria-valuetext'), out: document.getElementById('k-out-master').getAttribute('aria-valuetext'), store: document.getElementById('storeBtn').getAttribute('aria-pressed') }));
let s = await st();
check('first run: slot 1 active, Glass Clean', s.active === 0 && s.preset === 'Glass Clean' && s.amp === 'GLASS');
check('default names', s.names.join('|') === 'Glass Clean|Trio Wide|Edge Rhythm|Slow Burn Lead|Stack Crunch|Wall of Rhythm|Hot Rod Lead|Drift', s.names.join('|'));
// set input, output and gate away from defaults
for (const [id, n] of [['k-in-gain', 4], ['k-out-master', 3], ['k-in-gate', 5]]) { await p.focus('#' + id); for (let i = 0; i < n; i++) await p.keyboard.press('ArrowUp'); }
const base = await st();
check('utility edits keep the sound name', base.preset === 'Glass Clean' && base.active === 0, JSON.stringify([base.input, base.gate, base.out]));
await p.locator('body').click({ position: { x: 5, y: 400 } });
await p.keyboard.press('7'); await p.waitForTimeout(200); s = await st();
check('key 7 loads Hot Rod Lead on STACK', s.active === 6 && s.preset === 'Hot Rod Lead' && s.amp === 'STACK');
check('factory sound keeps INPUT, GATE and OUTPUT', s.input === base.input && s.gate === base.gate && s.out === base.out, JSON.stringify([s.input, s.gate, s.out]));
// edit, then store on slot 3 with the Store button
await p.focus('#k-stack-gain-STACK'); for (let i = 0; i < 4; i++) await p.keyboard.press('ArrowUp');
s = await st(); check('editing clears the active slot and the name', s.active === -1 && s.preset === '');
const gainAfter = await p.getAttribute('#k-stack-gain-STACK', 'aria-valuetext');
await p.click('#storeBtn'); s = await st(); check('Store arms', s.store === 'true');
await p.click('.slot:nth-child(3)'); await p.waitForTimeout(100); s = await st();
check('stored on slot 3, shows feedback then name', s.active === 2 && s.store === 'false', s.names[2]);
await p.waitForTimeout(1100); s = await st(); check('slot 3 is named Sound A3', s.names[2] === 'Sound A3', s.names[2]);
// change gate, load another slot, come back: own slot restores its gate
await p.focus('#k-in-gate'); for (let i = 0; i < 6; i++) await p.keyboard.press('ArrowDown'); const gateLow = (await st()).gate;
await p.locator('body').click({ position: { x: 5, y: 400 } });
await p.keyboard.press('1'); await p.waitForTimeout(150); s = await st(); check('key 1 loads Glass Clean and keeps the changed gate', s.amp === 'GLASS' && s.gate === gateLow, s.gate);
await p.keyboard.press('3'); await p.waitForTimeout(150); s = await st();
check('own slot restores its gate and gain', s.amp === 'STACK' && s.gate === base.gate && (await p.getAttribute('#k-stack-gain-STACK', 'aria-valuetext')) === gainAfter && s.active === 2, s.gate);
check('own slot keeps INPUT and OUTPUT', s.input === base.input && s.out === base.out);
// hold to store on slot 8
await p.keyboard.press('2'); await p.waitForTimeout(150);
const bb = await p.locator('.slot:nth-child(8)').boundingBox();
await p.mouse.move(bb.x + 20, bb.y + 20); await p.mouse.down(); await p.waitForTimeout(800); await p.mouse.up(); await p.waitForTimeout(1100); s = await st();
check('hold stores the current sound on slot 8', s.names[7] === 'Trio Wide' && s.active === 7 && s.amp === 'TRIO', s.names[7]);
// short click still loads
await p.click('.slot:nth-child(4)'); await p.waitForTimeout(150); s = await st(); check('click loads slot 4', s.active === 3 && s.preset === 'Slow Burn Lead');
// persistence
await p.waitForTimeout(600); await p.reload(); await p.waitForTimeout(500); s = await st();
check('board and active slot survive a reload', s.names[2] === 'Sound A3' && s.names[7] === 'Trio Wide' && s.active === 3 && s.preset === 'Slow Burn Lead');
// keys do not fire while typing a name
await p.click('#saveBtn'); await p.fill('#saveName', 'Tone 5'); await p.keyboard.press('5'); s = await st(); check('digits typed in the name field do not switch sounds', s.active === 3);
await p.click('#saveOk'); s = await st(); check('own sound saved', s.preset === 'Tone 55' || s.preset === 'Tone 5', s.preset);
// own preset carries its gate; an old one without gate keeps the current gate
await p.evaluate(() => { const u = JSON.parse(localStorage.getItem('kahol.user.v1')); u.push({ name: 'Old One', s: { 'amp.sel': 'edge' } }); localStorage.setItem('kahol.user.v1', JSON.stringify(u)); });
await p.waitForTimeout(600); await p.reload(); await p.waitForTimeout(500);
const g0 = (await st()).gate; await p.focus('#k-in-gate'); for (let i = 0; i < 3; i++) await p.keyboard.press('ArrowUp'); const g1 = (await st()).gate;
await p.selectOption('#presetSel', 'Old One'); await p.waitForTimeout(150); s = await st(); check('old own sound without a gate keeps the current gate', s.gate === g1 && s.amp === 'EDGE', s.gate);
await p.selectOption('#presetSel', s.names.includes('Tone 55') ? 'Tone 55' : (await p.evaluate(() => [...document.querySelectorAll('#presetSel optgroup[label=Yours] option')][0].value))); await p.waitForTimeout(150); s = await st();
check('own sound restores its gate', s.gate === g0, `${s.gate} vs ${g0}`);
// Escape cancels Store
await p.click('#storeBtn'); await p.keyboard.press('Escape'); s = await st(); check('Escape cancels Store', s.store === 'false');
console.log(ok.join('\n')); console.log('errors:', JSON.stringify(errs));
await b.close();
