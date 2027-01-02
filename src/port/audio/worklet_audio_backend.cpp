// Sound output for the browser: the channels are mixed in an AudioWorklet (its own thread), not on the page's main thread.
// The game thread only sends commands (open a PCM buffer, play, pause, gain, loop region); whatever the main thread is busy with
// (a scene change, a long frame), the sounds already playing and the looping music run on without a gap. Same channel behaviour as
// sdl_audio_backend.cpp (one independent voice per DirectSound channel, rewind on Play, resume after Pause, loop region with a
// prefix that plays once); mixing is float, linear resampling from the file's rate to the context's (44.1 kHz).
#ifdef __EMSCRIPTEN__

#include "sdl_audio_backend.h"
#include "loop_region.h"

#include <emscripten.h>

#include <algorithm>
#include <cstring>

#include "game/sound_table.h"

namespace port {

namespace {

// The mixer runs in the worklet scope. Strings of JS, because the processor has to be a module of its own.
const char* kProcessorSource = R"JS(
class TodMixer extends AudioWorkletProcessor {
  constructor(options) {
    super();
    this.ended = new Int32Array(options.processorOptions.sab);
    this.ch = [];
    this.frames = 0;
    this.lastStat = 0; this.peak = 0; this.zeroRun = 0; this.maxZeroRun = 0; this.zeroQuanta = 0;
    this.port.onmessage = e => this.onMessage(e.data);
  }
  onMessage(m) {
    const c = this.ch;
    switch (m.op) {
      case 'pcm': c[m.ch] = { data: m.bits === 8 ? new Uint8Array(m.bytes) : new Int16Array(m.bytes), bits: m.bits, n: m.channels, rate: m.rate,
                              frames: m.frames, pos: 0, playing: false, loop: false, rb: 0, re: 0, gain: m.gain, seq: 0 }; break;
      case 'dup': { const s = c[m.src]; if (s) c[m.dst] = { data: s.data, bits: s.bits, n: s.n, rate: s.rate, frames: s.frames, pos: 0, playing: false, loop: false, rb: 0, re: 0, gain: m.gain, seq: 0 }; break; }
      case 'release': c[m.ch] = undefined; break;
      case 'play': { const x = c[m.ch]; if (!x) break; if (m.restart) { x.pos = 0; x.loop = m.loop; } x.seq = m.seq; x.playing = true; break; }
      case 'pause': { const x = c[m.ch]; if (x) x.playing = false; break; }
      case 'stop': { const x = c[m.ch]; if (x) { x.playing = false; x.pos = 0; } break; }
      case 'gain': { const x = c[m.ch]; if (x) x.gain = m.gain; break; }
      case 'region': { const x = c[m.ch]; if (x) { x.rb = m.begin; x.re = m.end; } break; }
    }
  }
  process(inputs, outputs) {
    const out = outputs[0], L = out[0], R = out[1] || out[0], len = L.length;
    L.fill(0); if (R !== L) R.fill(0);
    const ratio = sampleRate;
    let anyPlaying = false;
    for (const x of this.ch) {
      if (!x || !x.playing) continue;
      anyPlaying = true;
      const step = x.rate / ratio, region = x.loop && x.rb < x.re;
      const end = region ? x.re : x.frames, restart = region ? x.rb : 0, d = x.data, n = x.n, g = x.gain;
      const scale = x.bits === 8 ? 1 / 128 : 1 / 32768, bias = x.bits === 8 ? 128 : 0;
      let pos = x.pos;
      for (let i = 0; i < len; i++) {
        if (pos >= end) {
          if (x.loop) pos = restart + (pos - end);
          else { x.playing = false; this.mark(x); break; }
        }
        const i0 = pos | 0, f = pos - i0;
        let i1 = i0 + 1; if (i1 >= end) i1 = x.loop ? restart : i0;
        let l, r;
        if (n === 1) { const a = (d[i0] - bias) * scale, b = (d[i1] - bias) * scale; l = r = a + (b - a) * f; }
        else { const a0 = (d[i0 * n] - bias) * scale, b0 = (d[i1 * n] - bias) * scale, a1 = (d[i0 * n + 1] - bias) * scale, b1 = (d[i1 * n + 1] - bias) * scale;
               l = a0 + (b0 - a0) * f; r = a1 + (b1 - a1) * f; }
        L[i] += l * g; if (R !== L) R[i] += r * g;
        pos += step;
      }
      x.pos = pos;
    }
    let qp = 0; for (let i = 0; i < len; i++) { const v = Math.abs(L[i]); if (v > qp) qp = v; }
    if (qp > this.peak) this.peak = qp;
    if (anyPlaying && qp === 0) { if (++this.zeroRun > this.maxZeroRun) this.maxZeroRun = this.zeroRun; this.zeroQuanta++; } else this.zeroRun = 0;
    this.frames += len;
    if (this.frames - this.lastStat >= 22050) { this.lastStat = this.frames; this.port.postMessage({ peak: this.peak, maxZeroRun: this.maxZeroRun, zeroQuanta: this.zeroQuanta, playing: this.ch.filter(x => x && x.playing).length, open: this.ch.filter(x => x).length, frames: this.frames }); }
    return true;
  }
  mark(x) { const i = this.ch.indexOf(x); if (i >= 0) Atomics.store(this.ended, i, x.seq); }
}
registerProcessor('tod-mixer', TodMixer);
)JS";

// Main-thread side. Everything hangs off Module.todAudio.
EM_JS(int, TodAudioInit, (const char* source, int channels), {
  // Synchronous: the worklet module loads in the background and messages posted before it is ready are queued
  // (there is no Asyncify to wait with, docs/WASM-PORT.md section 4).
  try {
    if (typeof AudioWorkletNode === 'undefined' || typeof SharedArrayBuffer === 'undefined') return 0;
    const ctx = new (window.AudioContext || window.webkitAudioContext)({ sampleRate: 44100, latencyHint: 'interactive' });
    const url = URL.createObjectURL(new Blob([UTF8ToString(source)], { type: 'text/javascript' }));
    const sab = new SharedArrayBuffer(4 * channels);
    const a = Module.todAudio = { ctx, node: null, queue: [], ended: new Int32Array(sab), stats: {} };
    a.post = (msg, transfer) => { if (a.node) a.node.port.postMessage(msg, transfer); else a.queue.push([msg, transfer]); };
    ctx.audioWorklet.addModule(url).then(() => {
      URL.revokeObjectURL(url);
      if (Module.todAudio !== a) return;   // closed meanwhile
      const node = new AudioWorkletNode(ctx, 'tod-mixer', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2], processorOptions: { sab } });
      node.connect(ctx.destination);
      node.port.onmessage = e => { a.stats = e.data; };
      a.node = node;
      for (const [msg, transfer] of a.queue) node.port.postMessage(msg, transfer);
      a.queue = [];
    }).catch(e => console.error('audio worklet', e));
    const resume = () => { if (ctx.state !== 'running') ctx.resume(); };
    for (const ev of ['pointerdown', 'keydown', 'touchstart']) addEventListener(ev, resume, { capture: true });
    resume();
    return 1;
  } catch (e) { console.error('audio worklet', e); return 0; }
});
EM_JS(void, TodAudioPcm, (int ch, const uint8_t* data, int bytes, int channels, int bits, int rate, int frames, float gain), {
  const copy = HEAPU8.slice(data, data + bytes).buffer;
  Module.todAudio.post({ op: 'pcm', ch, bytes: copy, channels, bits, rate, frames, gain }, [copy]);
});
EM_JS(void, TodAudioDup, (int dst, int src, float gain), { Module.todAudio.post({ op: 'dup', dst, src, gain }); });
EM_JS(void, TodAudioRelease, (int ch), { Module.todAudio.post({ op: 'release', ch }); Module.todAudio.ended[ch] = 0; });
EM_JS(void, TodAudioPlay, (int ch, int loop, int restart, int seq), { Module.todAudio.post({ op: 'play', ch, loop: !!loop, restart: !!restart, seq }); });
EM_JS(void, TodAudioPause, (int ch), { Module.todAudio.post({ op: 'pause', ch }); });
EM_JS(void, TodAudioStop, (int ch), { Module.todAudio.post({ op: 'stop', ch }); });
EM_JS(void, TodAudioGain, (int ch, float gain), { Module.todAudio.post({ op: 'gain', ch, gain }); });
EM_JS(void, TodAudioRegion, (int ch, int begin, int end), { Module.todAudio.post({ op: 'region', ch, begin, end }); });
EM_JS(int, TodAudioEnded, (int ch), { return Atomics.load(Module.todAudio.ended, ch); });
EM_JS(void, TodAudioClose, (), { const a = Module.todAudio; if (a) { if (a.node) a.node.disconnect(); a.ctx.close(); Module.todAudio = undefined; } });

class WorkletBackend final : public AudioOutput {
public:
    ~WorkletBackend() override { if (init_) TodAudioClose(); }
    const char* Name() const override { return "worklet"; }
    bool Init(const std::string& gameDir) override {
        dir_ = gameDir;
        init_ = TodAudioInit(kProcessorSource, game::kSndChannels) != 0;
        return init_;
    }
    bool Open(int ch, const std::string& path, bool streamed) override {
        Channel& c = ch_[ch];
        if (!init_ || c.open) return false;
        std::vector<uint8_t> d;
        if (!ReadSoundBytes(dir_, path, d)) return false;
        game::WavInfo w;
        if (!game::ParseWavHeader(d.data(), d.size(), w) || w.formatTag != 1) return false;
        if (w.bitsPerSample != 8 && w.bitsPerSample != 16) return false;
        if (w.channels != 1 && w.channels != 2) return false;
        size_t n = w.dataSize;
        if (w.dataOffset + n > d.size()) n = d.size() - w.dataOffset;
        const size_t frameBytes = std::max<size_t>(1, w.blockAlign);
        n = n / frameBytes * frameBytes;
        c = Channel{};
        c.open = true;
        c.streamed = streamed;
        c.frames = n / frameBytes;
        c.rate = w.sampleRate;
        c.gain = gain_[ch];
        TodAudioPcm(ch, d.data() + w.dataOffset, int(n), w.channels, w.bitsPerSample, int(w.sampleRate), int(c.frames), c.gain);
        return true;
    }
    bool Duplicate(int src, int dst) override {
        if (ch_[dst].open || !ch_[src].open || ch_[src].streamed) return false;
        ch_[dst] = Channel{};
        ch_[dst].open = true;
        ch_[dst].frames = ch_[src].frames;
        ch_[dst].rate = ch_[src].rate;
        ch_[dst].gain = gain_[dst];
        TodAudioDup(dst, src, ch_[dst].gain);
        return true;
    }
    bool SetLoopRegion(int ch, uint32_t startFrame, uint32_t endFrame, uint32_t sourceRate) override {
        Channel& c = ch_[ch];
        if (!c.open || c.queued) return false;
        PcmLoopRegion region;
        if (!ResolveLoopRegion(startFrame, endFrame, sourceRate, c.rate, c.frames, region)) return false;
        TodAudioRegion(ch, int(region.begin), int(region.end));
        return true;
    }
    bool Play(int ch, bool loop) override {
        Channel& c = ch_[ch];
        if (!c.open) return false;
        const bool resume = c.queued && !c.running;
        const bool restart = !resume || c.loop != loop;
        if (restart) { c.loop = loop; c.queued = true; c.seq = ++seq_; }
        TodAudioPlay(ch, loop, restart, c.seq);
        c.running = true;
        return true;
    }
    void Pause(int ch) override {
        Channel& c = ch_[ch];
        if (c.open && c.running) TodAudioPause(ch);
        c.running = false;
    }
    void Stop(int ch) override {
        Channel& c = ch_[ch];
        if (!c.open) return;
        TodAudioStop(ch);
        c.queued = c.running = false;
        c.seq = 0;
    }
    void Release(int ch) override {
        if (ch_[ch].open) TodAudioRelease(ch);
        ch_[ch] = Channel{};
    }
    bool IsPlaying(int ch) override {
        const Channel& c = ch_[ch];
        return c.open && c.running && c.seq != 0 && TodAudioEnded(ch) != c.seq;
    }
    void SetGain(int ch, float gain) override {
        gain_[ch] = gain;
        if (ch_[ch].open) { ch_[ch].gain = gain; TodAudioGain(ch, gain); }
    }

private:
    struct Channel {
        bool open = false, streamed = false, queued = false, running = false, loop = false;
        size_t frames = 0;
        uint32_t rate = 0;
        float gain = 1.0f;
        int seq = 0;   // the start the worklet reports back when a one-shot ends
    };
    std::string dir_;
    bool init_ = false;
    int seq_ = 0;
    Channel ch_[game::kSndChannels];
    float gain_[game::kSndChannels] = {};   // set in the constructor below
public:
    WorkletBackend() { std::fill(std::begin(gain_), std::end(gain_), 1.0f); }
};

}  // namespace

std::unique_ptr<AudioOutput> CreateWorkletAudio() { return std::make_unique<WorkletBackend>(); }

}  // namespace port

#endif
