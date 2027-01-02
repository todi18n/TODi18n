// Headless Chromium driver for the wasm build (docs/WASM-PORT.md): real time, console capture, screenshots, key presses.
// node tools/wasm/browser_run.mjs URL SECONDS out.png [key@seconds[@code] ...]     e.g. Enter@8  ö@20@Semicolon
import { spawn } from 'node:child_process';
import { writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [url, seconds, out, ...keys] = process.argv.slice(2);
const keepProfile = !!process.env.PROFILE;   // PROFILE=dir: reuse a browser profile between runs (IndexedDB persistence tests)
const profile = process.env.PROFILE || mkdtempSync(join(tmpdir(), 'chrome-'));
const port = 9300 + Math.floor(Math.random() * 500);
const chrome = spawn('/usr/bin/chromium', ['--headless=new', '--no-sandbox', ...(process.env.WASM_GPU ? ['--enable-gpu', '--use-gl=angle', '--use-angle=' + process.env.WASM_GPU, '--ignore-gpu-blocklist'] : ['--use-angle=swiftshader', '--enable-unsafe-swiftshader']),
  '--ignore-gpu-blocklist', ...(process.env.CHROME_FLAGS ? process.env.CHROME_FLAGS.split(' ') : []), ...(process.env.NO_AUTOPLAY ? [] : ['--autoplay-policy=no-user-gesture-required']), `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, '--window-size=1000,800', 'about:blank'], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let targets;
for (let i = 0; i < 50; i++) { try { targets = await (await fetch(`http://127.0.0.1:${port}/json`)).json(); if (targets.length) break; } catch {} await sleep(200); }
const ws = new WebSocket(targets.find(t => t.type === 'page').webSocketDebuggerUrl);
await new Promise(r => ws.onopen = r);
let id = 0; const pending = new Map();
const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
ws.onmessage = m => {
  const d = JSON.parse(m.data);
  if (d.id && pending.has(d.id)) { pending.get(d.id)(d.result); pending.delete(d.id); }
  else if (d.method === 'Runtime.consoleAPICalled') console.log(d.params.args.map(a => a.value ?? a.description).join(' '));
  else if (d.method === 'Runtime.exceptionThrown') console.log('EXCEPTION', d.params.exceptionDetails.exception?.description || d.params.exceptionDetails.text);
};
await send('Runtime.enable'); await send('Page.enable');
await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 800, deviceScaleFactor: 1, mobile: false });
// Always: which keydowns the page (SDL) left un-prevented, i.e. would reach the browser (window.__keys: key -> true when preventDefault was called)
await send('Page.addScriptToEvaluateOnNewDocument', { source: `window.__keys = {}; addEventListener('keydown', e => { const k = (e.ctrlKey ? 'Ctrl+' : '') + (e.altKey ? 'Alt+' : '') + (e.shiftKey ? 'Shift+' : '') + e.key; setTimeout(() => { window.__keys[k] = e.defaultPrevented; }, 0); });` });
// AUDIO_PROBE=1: a page-side meter on everything that reaches the AudioContext destination (window.__audio: contexts, state, peak, blocks)
await send('Page.addScriptToEvaluateOnNewDocument', { source: `(() => {
  const st = window.__audio = { contexts: 0, state: '', peak: 0, blocks: 0, started: false, maxGap: 0, lateBlocks: 0, zeroBlocks: 0, maxZeroRun: 0, zeroRun: 0,  sumsq: 0, samples: 0, sampleRate: 0 };
  const AC = window.AudioContext;
  window.AudioContext = function (...a) {
    const ctx = new AC(...a); st.contexts++; st.spSizes = []; const csp = ctx.createScriptProcessor.bind(ctx); ctx.createScriptProcessor = (n, ...r) => { st.spSizes.push(n); return csp(n, ...r); }; st.sampleRate = ctx.sampleRate;
    st.latencies = []; st.baseLatency = ctx.baseLatency; addEventListener('keydown', () => { st.keyAt = performance.now(); st.keyBase = st.avg || 0; }, true);
    const an = ctx.createScriptProcessor(1024, 2, 2); const mute = ctx.createGain(); mute.gain.value = 0; an.connect(mute); mute.connect(ctx.destination);
    an.onaudioprocess = e => { st.blocks++; const tnow = performance.now(); if (st.lastT) { const dt = tnow - st.lastT; if (dt > st.maxGap) st.maxGap = dt; if (dt > 32) { st.lateBlocks++; (st.lateAt = st.lateAt || []).push([Math.round(tnow / 100) / 10, Math.round(dt)]); } } st.lastT = tnow; let bp = 0; for (let c = 0; c < 2; c++) { const d = e.inputBuffer.getChannelData(c); for (let i = 0; i < d.length; i++) { const v = Math.abs(d[i]); if (v > bp) bp = v; st.sumsq += v * v; } st.samples += d.length; } if (bp > st.peak) st.peak = bp; st.avg = (st.avg || 0) * 0.98 + bp * 0.02; if (st.keyAt && bp > 1.6 * st.keyBase + 0.004) { st.latencies.push(Math.round(performance.now() - st.keyAt)); st.keyAt = 0; st.outLatency = ctx.outputLatency; } if (bp > 0) { st.started = true; st.zeroRun = 0; } else if (st.started) { st.zeroBlocks++; if (++st.zeroRun > st.maxZeroRun) st.maxZeroRun = st.zeroRun; } };
    const origConnect = AudioNode.prototype.connect;
    AudioNode.prototype.connect = function (dest, ...r) { const res = origConnect.call(this, dest, ...r); if (dest === ctx.destination && this !== mute) origConnect.call(this, an); return res; };
    setInterval(() => { st.state = ctx.state; }, 200);
    return ctx;
  };
  window.AudioContext.prototype = AC.prototype; window.webkitAudioContext = window.AudioContext;
})();` });
await send('Page.navigate', { url });
if (process.env.CLICK) {   // CLICK=#start: a real mouse click (user activation) on that element, CLICK_AT=seconds (default 6)
  await sleep(+(process.env.CLICK_AT || 6) * 1000);
  const r = await send('Runtime.evaluate', { expression: `(() => { const b = document.querySelector(${JSON.stringify(process.env.CLICK)}).getBoundingClientRect(); return [b.x + b.width / 2, b.y + b.height / 2]; })()`, returnByValue: true });
  const [x, y] = r.result.value;
  for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
  console.log('[clicked ' + process.env.CLICK + ']');
}
const events = keys.map(k => { const [key, at, code] = k.split('@'); return { key, at: +at, code }; });
const start = Date.now();
// CPU_PROFILE=from-to,out.json (seconds): the V8 sampling profiler over that window (wasm function names need --profiling-funcs)
let profWindow = null;
if (process.env.CPU_PROFILE) {
  const [win, file] = process.env.CPU_PROFILE.split(',');
  const [a, b] = win.split('-').map(Number);
  profWindow = { a, b, file };
  await send('Profiler.enable'); await send('Profiler.setSamplingInterval', { interval: 200 });
  setTimeout(() => send('Profiler.start'), Math.max(0, a * 1000 - (Date.now() - start)));
  setTimeout(async () => { const r = await send('Profiler.stop'); writeFileSync(file, JSON.stringify(r.profile)); console.log('[profile written]'); }, Math.max(0, b * 1000 - (Date.now() - start)));
}
// STALL=sec,ms;sec,ms: block the page's main thread (busy loop) for ms milliseconds at those times, to see what still plays
for (const st of (process.env.STALL || '').split(';').filter(Boolean)) {
  const [at, ms] = st.split(',').map(Number);
  setTimeout(() => { send('Runtime.evaluate', { expression: `(() => { const t = performance.now(); while (performance.now() - t < ${ms}); })()` }); console.log(`[stall ${ms} ms at ${at}s]`); }, Math.max(0, at * 1000 - (Date.now() - start)));
}
for (const e of events.sort((a, b) => a.at - b.at)) {
  await sleep(Math.max(0, e.at * 1000 - (Date.now() - start)));
  const named = { Enter: 13, Escape: 27, Backspace: 8, Tab: 9, ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Shift: 16, ' ': 32, F1: 112, F2: 113, F3: 114, F4: 115, F5: 116, F6: 117, F7: 118, F8: 119, F9: 120, F10: 121, F11: 122, F12: 123 };
  const ascii = /^[a-zA-Z0-9]$/.test(e.key);
  const code = named[e.key] ?? (ascii ? e.key.toUpperCase().charCodeAt(0) : 0);
  for (const type of ['keyDown', 'keyUp']) {
    if (type === 'keyUp') await sleep(+(process.env.KEY_HOLD_MS || 120));   // the game samples held keys once per frame
    await send('Input.dispatchKeyEvent', { type, key: e.key, code: e.code || (named[e.key] && e.key.length > 1 ? e.key : e.key === ' ' ? 'Space' : ascii ? 'Key' + e.key.toUpperCase() : ''), windowsVirtualKeyCode: code, text: type === 'keyDown' && e.key.length === 1 && e.key !== ' ' ? e.key : type === 'keyDown' && e.key === ' ' ? ' ' : undefined });
  }
  console.log(`[key ${e.key} at ${((Date.now() - start) / 1000).toFixed(1)}s]`);
}
await sleep(Math.max(0, seconds * 1000 - (Date.now() - start)));
const shot = await send('Page.captureScreenshot', { format: 'png' });
writeFileSync(out, Buffer.from(shot.data, 'base64'));
if (process.env.READ_FS) {   // READ_FS=/file.png: also copy a file out of the virtual FS (headless --screenshot results)
  const r = await send('Runtime.evaluate', { expression: `Array.from(Module.FS.readFile(${JSON.stringify(process.env.READ_FS)}))`, returnByValue: true });
  if (r.result?.value) writeFileSync(process.env.READ_FS_OUT || '/tmp/fs_out.bin', Buffer.from(r.result.value)); else console.log('READ_FS failed', JSON.stringify(r).slice(0, 300));
}
if (process.env.EVAL) { const r = await send('Runtime.evaluate', { expression: process.env.EVAL, returnByValue: true, awaitPromise: true }); console.log('EVAL', JSON.stringify(r.result?.value ?? r)); }
chrome.kill(); await sleep(500); if (!keepProfile) rmSync(profile, { recursive: true, force: true }); process.exit(0);
