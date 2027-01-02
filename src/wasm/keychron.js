// Key lights on a Keychron C3 Pro 8K from the browser (WebHID, Chromium only): the JavaScript side of src/port/tools/keychron_hid.h
// (same protocol, docs/KEYCHRON-LEDS.md). The game hands over the lines of the key light stream ("K <index>:<level> ..." / "-", led_sink.h)
// and this writes the colours over the keyboard's Raw HID interface (usage page 0xFF60) with Keychron's per-key colour command
// (0xA8 0x0A, 9 LEDs per packet). RAM only, never the save command; the colours the keyboard had (and its own effect) are put back when
// the keys stop glowing, on disconnect and on pagehide.
(function () {
  const LEDS = 100, PER_KEY_EFFECT = 23, ON_LEVEL = 90;
  const RED = [0, 255, 255], WHITE = [0, 0, 255];
  // The game's key table (index = position on a US keyboard) -> LED of the C3 Pro 8K ISO; -1: not identified.
  const LED = [26, 17, 18, 19, 20, 21, 22, 23, 24, 25, 51, 69, 16, 62, 67, 72, 53, 36, 28, 54, 55, 56, 27, 41, 57, 58, 44, 45, 59, 71,
    70, 42, 43, 73, 34, 37, 52, 74, 38, 40, 68, 35, 66, 39, 65, 60, 61, -1, -1, -1, 46, 63, 75, 64];
  const FILTER = { vendorId: 0x3434, productId: 0x0531, usagePage: 0xFF60, usage: 0x61 };

  // "K 12:105 50:75" -> the colours of all LEDs; "-" (or anything else) -> null: the keyboard is not guiding.
  function litState(line) {
    if (!line || line[0] !== 'K') return null;
    const state = Array.from({ length: LEDS }, () => WHITE);
    for (const item of line.slice(1).split(' ')) {
      const [i, level] = item.split(':').map(Number);
      if (Number.isInteger(i) && i >= 0 && i < LED.length && LED[i] >= 0 && level >= ON_LEVEL) state[LED[i]] = RED;
    }
    return state;
  }

  class Keyboard {
    constructor(device) { this.dev = device; this.waiter = null; this.pending = null; this.running = false; this.closed = false; this.base = []; this.shown = []; this.effect = this.effectBase = -1; }
    // Opens the device and reads the colours and the effect it has now; throws when it does not answer Keychron's command (other firmware).
    async start() {
      if (!this.dev.opened) await this.dev.open();
      this.dev.addEventListener('inputreport', this.onReport = e => {
        const w = this.waiter; this.waiter = null;
        if (w) w(new Uint8Array(e.data.buffer, e.data.byteOffset, e.data.byteLength));
      });
      for (let s = 0; s < LEDS; s += 9) {
        const n = Math.min(9, LEDS - s), r = await this.query([0xA8, 0x09, s, n]);
        if (!r || r[0] !== 0xA8) throw new Error('the keyboard does not answer the per-key colour command');
        for (let i = 0; i < n; i++) this.base.push([r[3 + i * 3], r[4 + i * 3], r[5 + i * 3]]);
      }
      this.shown = this.base.map(c => c.slice());
      const e = await this.query([0x08, 3, 2]);
      this.effectBase = this.effect = e && e[0] === 0x08 ? e[3] : -1;
    }
    // One 32-byte command, the 32-byte answer (null after a second).
    async query(bytes) {
      const cmd = new Uint8Array(32); cmd.set(bytes);
      const answer = new Promise(res => { this.waiter = res; setTimeout(() => { if (this.waiter === res) { this.waiter = null; res(null); } }, 1000); });
      try { await this.dev.sendReport(0, cmd); } catch (e) { this.waiter = null; return null; }
      return answer;
    }
    async useEffect(perKey) {
      const want = perKey ? PER_KEY_EFFECT : this.effectBase;
      if (want >= 0 && want !== this.effect) { await this.query([0x07, 3, 2, want]); this.effect = want; }
    }
    // Only the 9-LED chunks that differ from what the keyboard shows are sent.
    async show(state) {
      for (let s = 0; s < LEDS; s += 9) {
        const n = Math.min(9, LEDS - s);
        if (state.slice(s, s + n).every((c, i) => c.every((v, k) => v === this.shown[s + i][k]))) continue;
        const cmd = [0xA8, 0x0A, s, n];
        for (let i = 0; i < n; i++) cmd.push(...state[s + i]);
        await this.query(cmd);
        for (let i = 0; i < n; i++) this.shown[s + i] = state[s + i].slice();
      }
    }
    // The newest line wins; lines that arrive while the keyboard is being written are merged into one.
    set(line) { this.pending = line; if (!this.running && !this.closed) this.pump(); }
    async pump() {
      this.running = true;
      while (this.pending !== null && !this.closed) {
        const line = this.pending; this.pending = null;
        const state = litState(line);
        if (state) { await this.useEffect(true); await this.show(state); }
        else { await this.show(this.base); await this.useEffect(false); }
      }
      this.running = false;
    }
    async restore() { await this.show(this.base); await this.useEffect(false); }
    async close() {
      this.closed = true;
      try { await this.restore(); } catch (e) { /* unplugged */ }
      this.dev.removeEventListener('inputreport', this.onReport);
      try { await this.dev.close(); } catch (e) { /* unplugged */ }
    }
  }

  globalThis.TodKeychron = { FILTER, litState, Keyboard };
})();
