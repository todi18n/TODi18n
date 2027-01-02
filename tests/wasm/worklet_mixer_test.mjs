// Runs the AudioWorklet mixer (the JS string in src/port/audio/worklet_audio_backend.cpp) against a mocked worklet scope.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';
const cpp = readFileSync(new URL('../../src/port/audio/worklet_audio_backend.cpp', import.meta.url), 'utf8');
const src = cpp.match(/R"JS\(([\s\S]*?)\)JS"/)[1];
let Cls;
globalThis.AudioWorkletProcessor = class { constructor() { this.port = { postMessage() {} }; } };
globalThis.registerProcessor = (n, c) => { Cls = c; };
globalThis.sampleRate = 44100;
new Function(src + '\n;globalThis.__x = 0;')();
const mk = () => { const sab = new SharedArrayBuffer(4 * 32); const p = new Cls({ processorOptions: { sab } }); return { p, ended: new Int32Array(sab) }; };
const run = (p, quanta) => { const L = [], R = []; for (let q = 0; q < quanta; q++) { const o = [new Float32Array(128), new Float32Array(128)]; p.process([], [o]); L.push(...o[0]); R.push(...o[1]); } return { L, R }; };
const pcm16 = (vals, n = 1) => new Int16Array(vals).buffer.slice(0);

// a one-shot mono 16-bit buffer: plays once at gain, then ends and reports its seq
{
  const { p, ended } = mk();
  p.onMessage({ op: 'pcm', ch: 3, bytes: pcm16(new Array(200).fill(16384)), channels: 1, bits: 16, rate: 44100, frames: 200, gain: 0.5 });
  p.onMessage({ op: 'play', ch: 3, loop: false, restart: true, seq: 7 });
  const { L, R } = run(p, 3);
  assert.ok(Math.abs(L[0] - 0.25) < 1e-6 && Math.abs(R[0] - 0.25) < 1e-6);
  assert.equal(L[199], 0.25); assert.equal(L[200], 0);   // exactly 200 frames
  assert.equal(ended[3], 7);
}
// a loop with a region: prefix once (ramp 0..9), then frames 5..9 repeat
{
  const { p } = mk();
  p.onMessage({ op: 'pcm', ch: 0, bytes: pcm16([0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map(v => v * 1000)), channels: 1, bits: 16, rate: 44100, frames: 10, gain: 1 });
  p.onMessage({ op: 'region', ch: 0, begin: 5, end: 10 });
  p.onMessage({ op: 'play', ch: 0, loop: true, restart: true, seq: 1 });
  const { L } = run(p, 1);
  const got = L.slice(0, 16).map(v => Math.round(v * 32768 / 1000));
  assert.deepEqual(got, [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 5, 6, 7, 8, 9, 5]);
}
// pause keeps the position, a resume continues, stop rewinds
{
  const { p } = mk();
  p.onMessage({ op: 'pcm', ch: 1, bytes: pcm16([1000, 2000, 3000, 4000, 5000, 6000]), channels: 1, bits: 16, rate: 44100, frames: 6, gain: 1 });
  p.onMessage({ op: 'play', ch: 1, loop: false, restart: true, seq: 1 });
  p.ch[1].pos = 2; p.onMessage({ op: 'pause', ch: 1 });
  assert.equal(run(p, 1).L[0], 0);
  p.onMessage({ op: 'play', ch: 1, loop: false, restart: false, seq: 1 });
  assert.equal(Math.round(run(p, 1).L[0] * 32768), 3000);
  p.onMessage({ op: 'stop', ch: 1 }); assert.equal(p.ch[1].pos, 0);
}
// half rate, stereo 8-bit: resampled by linear interpolation; channels kept apart; a duplicate shares the data
{
  const { p } = mk();
  p.onMessage({ op: 'pcm', ch: 2, bytes: new Uint8Array([128, 128, 192, 64, 128, 128]).buffer, channels: 2, bits: 8, rate: 22050, frames: 3, gain: 1 });
  p.onMessage({ op: 'dup', dst: 5, src: 2, gain: 1 });
  p.onMessage({ op: 'play', ch: 5, loop: false, restart: true, seq: 2 });
  const { L, R } = run(p, 1);
  assert.ok(Math.abs(L[0]) < 1e-6 && Math.abs(L[1] - 0.25) < 1e-6 && Math.abs(L[2] - 0.5) < 1e-6);   // 0, 0.25, 0.5 (frame 1 is 192 = +0.5)
  assert.ok(Math.abs(R[2] + 0.5) < 1e-6);
  assert.equal(p.ch[5].data, p.ch[2].data);
}
console.log('worklet mixer: ok');
