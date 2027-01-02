// Two game pages in one headless Chromium play a network session against each other (docs/NETWORK-WASM.md): the host creates a session,
// the client joins, and this script carries the two connection codes between the pages the way two players would by pasting them.
//   PROFILE=/tmp/chrome-prof node tools/wasm/net_two.mjs URL SECONDS out-prefix     (URL without query; the script adds the game arguments)
import { spawn } from 'node:child_process';
import { writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const [base, seconds, outPrefix] = process.argv.slice(2);
const keepProfile = !!process.env.PROFILE;
const profile = process.env.PROFILE || mkdtempSync(join(tmpdir(), 'chrome-'));
const port = 9300 + Math.floor(Math.random() * 500);
const chrome = spawn('/usr/bin/chromium', ['--headless=new', '--no-sandbox', '--enable-gpu', '--use-gl=angle', '--use-angle=gl', '--ignore-gpu-blocklist',
  '--autoplay-policy=no-user-gesture-required', '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows',
  ...(process.env.CHROME_FLAGS ? process.env.CHROME_FLAGS.split(' ') : []), `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`, '--window-size=1000,800', 'about:blank'], { stdio: 'ignore' });
const sleep = ms => new Promise(r => setTimeout(r, ms));
for (let i = 0; i < 50; i++) { try { await (await fetch(`http://127.0.0.1:${port}/json/version`)).json(); break; } catch {} await sleep(200); }

async function page(name, url) {
  // a window of its own: a background tab stops its animation frames, and the game loop runs on them
  const bws = new WebSocket((await (await fetch(`http://127.0.0.1:${port}/json/version`)).json()).webSocketDebuggerUrl);
  await new Promise(r => bws.onopen = r);
  const created = await new Promise(r => { bws.onmessage = m => r(JSON.parse(m.data)); bws.send(JSON.stringify({ id: 1, method: 'Target.createTarget', params: { url: 'about:blank', newWindow: true, width: 800, height: 700 } })); });
  const t = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(x => x.id === created.result.targetId);
  const ws = new WebSocket(t.webSocketDebuggerUrl);
  await new Promise(r => ws.onopen = r);
  let id = 0; const pending = new Map();
  const send = (method, params = {}) => new Promise(r => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
  const lines = [];
  ws.onmessage = m => {
    const d = JSON.parse(m.data);
    if (d.id && pending.has(d.id)) { pending.get(d.id)(d.result); pending.delete(d.id); }
    else if (d.method === 'Runtime.consoleAPICalled') { const l = d.params.args.map(a => a.value ?? a.description).join(' '); lines.push(l); if (/network|desync|FAIL|abort/i.test(l)) console.log(`[${name}] ${l}`); }
    else if (d.method === 'Runtime.exceptionThrown') console.log(`[${name}] EXCEPTION`, d.params.exceptionDetails.exception?.description || d.params.exceptionDetails.text);
  };
  await send('Runtime.enable'); await send('Page.enable'); await send('Emulation.setFocusEmulationEnabled', { enabled: true });
  await send('Emulation.setDeviceMetricsOverride', { width: 800, height: 700, deviceScaleFactor: 1, mobile: false });
  await send('Page.navigate', { url });
  const ev = async expr => (await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true })).result?.value;
  const key = async (k, code, vk) => { for (const type of ['keyDown', 'keyUp']) { if (type === 'keyUp') await sleep(150); await send('Input.dispatchKeyEvent', { type, key: k, code, windowsVirtualKeyCode: vk, nativeVirtualKeyCode: vk }); } };
  const shot = async f => writeFileSync(f, Buffer.from((await send('Page.captureScreenshot', { format: 'png' })).data, 'base64'));
  const closeWindow = () => bws.send(JSON.stringify({ id: 2, method: 'Target.closeTarget', params: { targetId: created.result.targetId } }));
  return { name, send, ev, key, shot, lines, closeWindow, crash: () => send('Page.crash').catch(() => {}), close: () => ws.close() };
}

const q = '?autostart=1&args=--typing,--network&stun=' + (process.env.STUN || 'none');
const host = await page('host', base + q), client = await page('client', base + q);
await sleep(15000);   // both games load their files and reach the NETWORK CONNECTION screen
await host.shot(outPrefix + '-host-menu.png');
await host.key('ArrowDown', 'ArrowDown', 40); await sleep(300);
await host.key('Enter', 'Enter', 13);                               // Create Session
await client.key('Enter', 'Enter', 13);                             // Join Session
await sleep(1500);
const ta = async (p, i) => p.ev(`document.querySelectorAll('#net textarea')[${i}] && document.querySelectorAll('#net textarea')[${i}].value`);
let offer = '';
for (let i = 0; i < 40 && !/^[zp]/.test(offer || ''); ++i) { offer = await ta(host, 0); await sleep(250); }
console.log('offer code:', (offer || '').length, 'characters');
await client.ev(`(() => { const t = document.querySelectorAll('#net textarea')[0]; t.value = ${JSON.stringify(offer)}; [...document.querySelectorAll('#net button')].find(b => b.textContent === 'Create reply').click(); })()`);
let answer = '';
for (let i = 0; i < 40 && !/^[zp]/.test(answer || ''); ++i) { answer = await ta(client, 1); await sleep(250); }
console.log('answer code:', (answer || '').length, 'characters');
if (process.env.ACCEPT_DELAY) {   // ACCEPT_DELAY=seconds: the host is slow to paste the reply (a real person swaps the codes by chat)
  await sleep(+process.env.ACCEPT_DELAY * 1000);
  console.log('client before the reply reached the host:', JSON.stringify(await client.ev('Module.todNet.state(0)')), JSON.stringify(await client.ev('Module.todNet.debug && Module.todNet.debug(0)')));
}
await host.ev(`(() => { const t = document.querySelectorAll('#net textarea')[1]; t.value = ${JSON.stringify(answer)}; [...document.querySelectorAll('#net button')].find(b => b.textContent === 'Connect').click(); })()`);
await sleep(8000);
await host.key('Enter', 'Enter', 13); await client.key('Enter', 'Enter', 13);   // skip the intro on both
await sleep(Math.max(1, +seconds) * 1000);
if (process.env.LEAVE) {   // LEAVE=close|crash: the client goes away mid-game; how long until the host's game notices?
  const t0 = Date.now();
  if (process.env.LEAVE === 'crash') client.crash(); else client.closeWindow();
  let s = 1;
  for (let i = 0; i < 160 && s === 1; ++i) { await sleep(250); s = await host.ev('Module.todNet.state(0)').catch(() => 1); }
  console.log(`host noticed after ${((Date.now() - t0) / 1000).toFixed(1)} s (state ${s})`);
  await sleep(1500); await host.shot(outPrefix + '-host-after.png');
  chrome.kill(); process.exit(0);
}

await host.shot(outPrefix + '-host.png'); await client.shot(outPrefix + '-client.png');
const st = async p => p.ev(`JSON.stringify({ panel: !document.getElementById('net').classList.contains('hidden'), peers: [0,1,2,3].map(i => Module.todNet.state && Module.todNet.debug(i)).filter(Boolean).map(d => d.conn + '/' + d.rel + '/' + d.dg) })`);
console.log('host', await st(host)); console.log('client', await st(client));
host.close(); client.close(); chrome.kill(); await sleep(500);
if (!keepProfile) rmSync(profile, { recursive: true, force: true });
process.exit(0);
