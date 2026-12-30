// Runs the engine in the browser's audio thread, 64 samples at a time.
// Outputs 8 channels: the stereo mix on 1 + 2, or loop n on channel n; the Blippoo joins 1 + 2 or has two of its own.
class RecursiveFeedback extends AudioWorkletProcessor {
  constructor(o) {
    super();
    this.x = new WebAssembly.Instance(new WebAssembly.Module(o.processorOptions.wasm), {}).exports;
    this.x.rf_init();
    const f = (p, n) => new Float32Array(this.x.memory.buffer, p, n);
    this.params = f(this.x.rf_params(), 268);
    this.in = [0, 1].map((c) => f(this.x.rf_in(c), 64));
    this.out = [...Array(12)].map((_, c) => f(this.x.rf_out(c), 64));
    this.held = this.out.map(() => new Float32Array(64));
    this.trace = [...Array(8)].map((_, s) => f(this.x.rf_trace(s), 16 * 96));
    this.at = 0; this.separate = false; this.blip = 0; this.peakIn = 0; this.peak = new Float32Array(8); this.last = 0; this.rec = null;
    this.port.onmessage = ({ data: m }) => {
      if (m.params) { this.params.set(m.params); this.x.rf_apply(); this.separate = m.separate; this.blip = m.blip; this.ready = true; }
      if (m.clear !== undefined) this.x.rf_clear(m.clear);
      if (m.retune !== undefined) this.x.rf_retune(m.retune);
      if (m.record !== undefined) { if (this.rec) this.flush(); this.rec = m.record ? { n: m.record, buf: new Float32Array(4096 * m.record), at: 0 } : null; if (!m.record) this.port.postMessage({ recorded: true }); }
    };
  }
  flush() { const r = this.rec, b = r.buf.slice(0, r.at); r.at = 0; if (b.length) this.port.postMessage({ audio: b }, [b.buffer]); }
  process([input], [out]) {
    if (!this.ready) return true;
    const l = input[0], r = input[1] || l, n = out[0].length, first = this.separate ? 2 : 0, used = this.separate ? 8 : 2;
    for (let i = 0; i < n; i++) {
      const a = this.at;
      for (let c = 0; c < out.length; c++) out[c][i] = c < used ? this.held[first + c][a] : 0;
      if (this.blip) for (let c = 0; c < 2; c++) if (this.blip + c < out.length) out[this.blip + c][i] = this.held[10 + c][a];
      this.in[0][a] = l ? l[i] : 0; this.in[1][a] = r ? r[i] : 0;
      this.peakIn = Math.max(this.peakIn, Math.abs(this.in[0][a]), Math.abs(this.in[1][a]));
      if (++this.at === 64) { this.at = 0; this.x.rf_tick(); if (!this.blip) this.x.rf_join(first); for (let c = 0; c < 12; c++) this.held[c].set(this.out[c]); }
      for (let c = 0; c < out.length; c++) this.peak[c] = Math.max(this.peak[c], Math.abs(out[c][i]));
      if (this.rec) { const q = this.rec; for (let c = 0; c < q.n; c++) q.buf[q.at++] = out[c][i]; if (q.at === q.buf.length) this.flush(); }
    }
    if (currentTime - this.last > 0.04) {
      this.last = currentTime;
      this.port.postMessage({ meters: new Float32Array(this.x.memory.buffer, this.x.rf_meters(), 56).slice(), pins: new Float32Array(this.x.memory.buffer, this.x.rf_pins(), 131).slice(), trace: this.trace.map((t) => t.slice()), peakIn: this.peakIn, peak: this.peak.slice() });
      this.peakIn = 0; this.peak.fill(0);
    }
    return true;
  }
}
registerProcessor('recursive-feedback', RecursiveFeedback);
