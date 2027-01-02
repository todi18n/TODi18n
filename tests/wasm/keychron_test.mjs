// node tests/wasm/keychron_test.mjs: src/wasm/keychron.js against a mock WebHID device that behaves like the C3 Pro 8K's Raw HID interface.
import assert from 'node:assert';
import '../../src/wasm/keychron.js';
const { litState, Keyboard } = globalThis.TodKeychron;

class Mock {
  constructor() { this.opened = false; this.leds = Array.from({ length: 100 }, (_, i) => [i, 200, 100]); this.effect = 5; this.listeners = []; this.log = []; }
  async open() { this.opened = true; }
  async close() { this.opened = false; }
  addEventListener(t, f) { this.listeners.push(f); }
  removeEventListener(t, f) { this.listeners = this.listeners.filter(x => x !== f); }
  async sendReport(id, data) {
    assert.strictEqual(id, 0); assert.strictEqual(data.length, 32);
    const r = new Uint8Array(32); r[0] = data[0];
    if (data[0] === 0xA8 && data[1] === 0x09) { for (let i = 0; i < data[3]; i++) r.set(this.leds[data[2] + i], 3 + i * 3); }
    else if (data[0] === 0xA8 && data[1] === 0x0A) { this.log.push('leds ' + data[2]); for (let i = 0; i < data[3]; i++) this.leds[data[2] + i] = [data[4 + i * 3], data[5 + i * 3], data[6 + i * 3]]; }
    else if (data[0] === 0x08) r[3] = this.effect;
    else if (data[0] === 0x07) { this.effect = data[3]; this.log.push('effect ' + data[3]); }
    const view = new DataView(r.buffer);
    setTimeout(() => this.listeners.forEach(f => f({ data: view })), 0);
  }
}
const idle = () => new Promise(r => setTimeout(r, 50));

// the stream lines
assert.strictEqual(litState('-'), null);
assert.strictEqual(litState('K')[26].join(), '0,0,255');            // nothing glows: all white
assert.strictEqual(litState('K 0:100')[26].join(), '0,255,255');    // key 0 -> LED 26, red
assert.strictEqual(litState('K 0:50')[26].join(), '0,0,255');       // below the on level
assert.strictEqual(litState('K 47:100').filter(c => c.join() === '0,255,255').length, 0);   // key without an LED

const dev = new Mock(), original = dev.leds.map(c => c.slice());
const kb = new Keyboard(dev);
await kb.start();
assert.strictEqual(kb.effectBase, 5);
kb.set('K 0:100 1:100'); await idle();
assert.strictEqual(dev.effect, 23);
assert.deepStrictEqual(dev.leds[26], [0, 255, 255]); assert.deepStrictEqual(dev.leds[17], [0, 255, 255]); assert.deepStrictEqual(dev.leds[0], [0, 0, 255]);
dev.log.length = 0; kb.set('K 0:100 1:100'); await idle();
assert.deepStrictEqual(dev.log, [], 'an unchanged state sends nothing');
kb.set('-'); await idle();
assert.deepStrictEqual(dev.leds, original); assert.strictEqual(dev.effect, 5);
kb.set('K 0:100'); kb.set('K 2:100'); kb.set('K 3:100'); await idle();   // merged: the newest wins
assert.deepStrictEqual(dev.leds[19], [0, 255, 255]); assert.deepStrictEqual(dev.leds[26], [0, 0, 255]);
await kb.close();
assert.deepStrictEqual(dev.leds, original); assert.strictEqual(dev.effect, 5); assert.strictEqual(dev.opened, false);

const silent = new Mock(); silent.sendReport = async () => {};
await assert.rejects(() => new Keyboard(silent).start(), /does not answer/);
console.log('keychron_test: ok');
