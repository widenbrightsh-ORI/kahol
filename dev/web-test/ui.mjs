import { open } from './lib.mjs';
const { b, p, errs } = await open();
const log = [];
const st = async () => p.evaluate(() => ({ status: document.getElementById('tbStatus').textContent, rate: document.getElementById('tbRate').textContent, lat: document.getElementById('tbLat').textContent, src: document.getElementById('tbSrc').textContent, os: document.getElementById('tbOs').textContent, msg: document.getElementById('msg').textContent, mIn: document.getElementById('mIn').style.width, mOut: document.getElementById('mOut').style.width, preset: document.getElementById('presetSel').value }));
// demo start
await p.click('#power'); await p.waitForTimeout(1500); log.push(['demo running', await st()]);
// toggle every pedal and switch while running, move knobs by keyboard
for (const id of ['lift', 'sweep', 'amber', 'duo', 'slap', 'comp', 'trem', 'echo', 'room']) { await p.click('#on-' + id); await p.waitForTimeout(80); }
for (const id of ['s-lift-grit', 's-sweep-down', 's-sweep-fast', 's-sweep-hi', 's-duo-open', 's-trem-harm', 's-echo-ping', 's-room-hall', 's-glass-bright']) { await p.click('#' + id); await p.waitForTimeout(60); }
for (const kid of ['k-comp-amt-SQUEEZE', 'k-in-gate', 'k-spring-decay-SPRING', 'k-room-decay-ROOM', 'k-amber-gain-AMBER', 'k-glass-vol-GLASS']) { await p.focus('#' + kid); for (let i = 0; i < 6; i++) await p.keyboard.press('ArrowUp'); }
await p.waitForTimeout(700); log.push(['all on', await st()]);
// amps
for (const a of ['head', 'edge', 'trio', 'glass']) { await p.click('#tab-' + a); await p.waitForTimeout(250); }
// knob drag
const kb = await p.locator('#k-out-master').boundingBox();
await p.mouse.move(kb.x + 30, kb.y + 30); await p.mouse.down(); await p.mouse.move(kb.x + 30, kb.y + 60, { steps: 5 }); await p.mouse.up();
log.push(['master after drag', await p.getAttribute('#k-out-master', 'aria-valuetext')]);
await p.dblclick('#k-out-master'); log.push(['master after dblclick', await p.getAttribute('#k-out-master', 'aria-valuetext')]);
// cab drag
const cb = await p.locator('#cabPad').boundingBox();
await p.mouse.move(cb.x + cb.width * .6, cb.y + cb.height * .3); await p.mouse.down(); await p.mouse.move(cb.x + cb.width * .7, cb.y + cb.height * .2, { steps: 4 }); await p.mouse.up();
log.push(['cab', await p.textContent('#cabPos'), await p.textContent('#cabDist')]);
// presets
for (const name of ['Slow Burn Lead', 'Drift', 'Trio Wide']) { await p.selectOption('#presetSel', name); await p.waitForTimeout(500); }
log.push(['preset trio', await st()]);
// save preset
await p.click('#saveBtn'); await p.fill('#saveName', 'My Tone'); await p.click('#saveOk'); log.push(['saved', (await st()).preset, await p.isVisible('#delBtn')]);
// tuner
await p.click('#tunerBtn'); await p.waitForTimeout(600); log.push(['tuner', await p.textContent('#tNote'), await p.textContent('#tHz')]);
await p.click('#tunerBtn');
// live with fake device
await p.click('[data-src=live]'); await p.waitForTimeout(1500); log.push(['live', await st(), await p.locator('#devSel option').count()]);
await p.click('#hqSw'); await p.waitForTimeout(300); log.push(['live hq', await st()]);
// file source without file
await p.click('[data-src=file]'); await p.waitForTimeout(500); log.push(['file none', await st()]);
// stop/start
await p.click('[data-src=demo]'); await p.click('#power'); await p.waitForTimeout(300); log.push(['restart', await st()]);
await p.keyboard.press('Escape');
// reload: state restored
await p.reload(); await p.waitForTimeout(500); log.push(['after reload', await st(), await p.getAttribute('#tab-trio', 'aria-selected')]);
await p.setViewportSize({ width: 390, height: 800 }); await p.waitForTimeout(300);
log.push(['mobile overflow', await p.evaluate(() => document.documentElement.scrollWidth - window.innerWidth)]);
await p.screenshot({ path: 'mobile.png', fullPage: true });
for (const l of log) console.log(JSON.stringify(l));
console.log('errors', JSON.stringify(errs));
await b.close();
