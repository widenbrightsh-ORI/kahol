import { open } from './lib.mjs';
const { b, p, errs } = await open();
const log = [];
await p.evaluate(() => { try { localStorage.clear(); } catch (e) {} }); await p.reload(); await p.waitForTimeout(400);
// knob drag
await p.locator('#k-out-master').scrollIntoViewIfNeeded();
let kb = await p.locator('#k-out-master').boundingBox();
await p.mouse.move(kb.x + 30, kb.y + 30); await p.mouse.down(); await p.mouse.move(kb.x + 30, kb.y + 64, { steps: 6 }); await p.mouse.up();
log.push(['master after drag down 34px', await p.getAttribute('#k-out-master', 'aria-valuetext')]);
await p.dblclick('#k-out-master'); log.push(['after dblclick', await p.getAttribute('#k-out-master', 'aria-valuetext')]);
await p.locator('#cabPad').scrollIntoViewIfNeeded();
const cb = await p.locator('#cabPad').boundingBox();
await p.mouse.move(cb.x + cb.width * .6, cb.y + cb.height * .3); await p.mouse.down(); await p.mouse.move(cb.x + cb.width * .75, cb.y + cb.height * .2, { steps: 4 }); await p.mouse.up();
log.push(['cab after drag', await p.textContent('#cabPos'), await p.textContent('#cabDist')]);
await p.focus('#cabPad'); await p.keyboard.press('ArrowLeft'); await p.keyboard.press('ArrowDown'); log.push(['cab after keys', await p.textContent('#cabPos'), await p.textContent('#cabDist')]);
await p.screenshot({ path: 'cab.png', clip: { x: cb.x - 10, y: cb.y - 10, width: cb.width + 20, height: cb.height + 20 } });
// pitch detector
log.push(['pitch', await p.evaluate(() => { const sr = 48000, r = []; for (const f of [82.41, 110, 196, 329.63, 440, 880]) { const x = new Float32Array(4096); for (let i = 0; i < x.length; i++) x[i] = .2 * Math.sin(2 * Math.PI * f * i / sr) + .1 * Math.sin(4 * Math.PI * f * i / sr + 1) + .05 * Math.sin(6 * Math.PI * f * i / sr); r.push(f + '->' + KAHOL.pitch(x, sr).toFixed(2)); } return r.join('  '); })]);
// live meter over time
await p.evaluate(() => window.scrollTo(0, 0));
await p.click('[data-src=live]'); await p.click('#power');
let mx = 0; for (let i = 0; i < 30; i++) { await p.waitForTimeout(100); mx = Math.max(mx, parseFloat(await p.evaluate(() => document.getElementById('mIn').style.width)) || 0); }
log.push(['live input meter max %', mx, await p.textContent('#tbLat'), await p.textContent('#msg')]);
await p.click('#power');
for (const l of log) console.log(JSON.stringify(l));
console.log('errors', JSON.stringify(errs));
await b.close();
