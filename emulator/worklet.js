// Runs the app's WebAssembly inside the audio thread, 64 samples at a time,
// with one control() pass per block — the same rhythm as the Wingie2.
class Wingie2Processor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const { module, ramBytes } = options.processorOptions;
    this.inst = new WebAssembly.Instance(module, {});
    this.x = this.inst.exports;
    this.ramBytes = ramBytes;
    this.reset(ramBytes);
    this.lastPost = 0;
    this.peak = [0, 0, 0, 0];
    this.port.onmessage = (e) => this.onMessage(e.data);
    this.port.postMessage({ t: 'hello', name: this.cstr(this.x.w2_app_name()), chunks: this.chunks });
  }
  reset(ramBytes) {
    const x = this.x;
    this.chunks = x.w2_init(ramBytes);
    this.N = x.w2_block();
    this.mem = () => x.memory.buffer;
    this.inPtr = [x.w2_in_ptr(0), x.w2_in_ptr(1)];
    this.outPtr = [x.w2_out_ptr(0), x.w2_out_ptr(1)];
    this.outBuf = [new Float32Array(this.N), new Float32Array(this.N)];
    this.inBuf = [new Float32Array(this.N), new Float32Array(this.N)];
    this.inFill = 0;
    if (this.panel) this.applyPanel();
  }
  onMessage(m) {
    const x = this.x;
    if (m.t === 'panel') { this.user = m.p; this.sync(); }
    else if (m.t === 'reset') this.reset(m.ramBytes);
  }
  // Apply the UI's panel, but keep any button pressed until at least one control
  // tick has seen it, so quick taps (or two events in one audio quantum) aren't lost.
  sync() {
    const u = this.user, prev = this.panel;
    const p = { key: [u.key[0].slice(), u.key[1].slice()], mode: u.mode.slice(), oct: u.oct.slice(), fader: u.fader.slice(), lineIn: u.lineIn };
    this.seen = this.seen || {};
    for (let s = 0; s < 2; s++) {
      for (let k = 0; k < 12; k++) {
        const id = 'k' + s + '_' + k;
        if (prev && prev.key[s][k] && !p.key[s][k] && !this.seen[id]) p.key[s][k] = true;
        if (p.key[s][k] && !(prev && prev.key[s][k])) this.seen[id] = false;
      }
      const id = 'm' + s;
      if (prev && prev.mode[s] && !p.mode[s] && !this.seen[id]) p.mode[s] = true;
      if (p.mode[s] && !(prev && prev.mode[s])) this.seen[id] = false;
    }
    this.panel = p;
    this.applyPanel();
  }
  afterTick() {
    const p = this.panel, u = this.user;
    if (!p) return;
    let stale = false;
    for (let s = 0; s < 2; s++) {
      for (let k = 0; k < 12; k++) if (p.key[s][k]) { this.seen['k' + s + '_' + k] = true; if (!u.key[s][k]) stale = true; }
      if (p.mode[s]) { this.seen['m' + s] = true; if (!u.mode[s]) stale = true; }
    }
    if (stale) this.sync();
  }
  applyPanel() {
    const x = this.x, p = this.panel;
    for (let s = 0; s < 2; s++) {
      for (let k = 0; k < 12; k++) x.w2_set_key(s, k, p.key[s][k] ? 1 : 0);
      x.w2_set_mode(s, p.mode[s] ? 1 : 0);
      x.w2_set_oct(s, p.oct[s]);
    }
    for (let i = 0; i < 3; i++) x.w2_set_fader(i, p.fader[i]);
    x.w2_set_line(p.lineIn ? 1 : 0);
  }
  cstr(ptr) {
    const b = new Uint8Array(this.mem(), ptr, 200);
    let s = '';
    for (let i = 0; i < b.length && b[i]; i++) s += String.fromCharCode(b[i]);
    return s;
  }
  process(inputs, outputs) {
    const x = this.x, N = this.N;
    const input = inputs[0], out = outputs[0];
    const frames = out[0].length;
    const inL = input && input[0], inR = input && (input[1] || input[0]);
    for (let i = 0; i < frames; i++) {
      // one block of latency: output the block computed last time
      out[0][i] = this.outBuf[0][this.inFill];
      if (out[1]) out[1][i] = this.outBuf[1][this.inFill];
      // gather input into a 64-sample block; run the app when it is full
      this.inBuf[0][this.inFill] = inL ? inL[i] : 0;
      this.inBuf[1][this.inFill] = inR ? inR[i] : 0;
      this.inFill++;
      if (this.inFill === N) {
        this.inFill = 0;
        const mem = this.mem();
        new Float32Array(mem, this.inPtr[0], N).set(this.inBuf[0]);
        new Float32Array(mem, this.inPtr[1], N).set(this.inBuf[1]);
        x.w2_tick(Math.floor((currentFrame + i) / sampleRate * 1000));
        this.afterTick();
        this.outBuf[0].set(new Float32Array(mem, this.outPtr[0], N));
        this.outBuf[1].set(new Float32Array(mem, this.outPtr[1], N));
        for (let j = 0; j < N; j++) {
          this.peak[0] = Math.max(this.peak[0], Math.abs(this.inBuf[0][j]));
          this.peak[1] = Math.max(this.peak[1], Math.abs(this.inBuf[1][j]));
          this.peak[2] = Math.max(this.peak[2], Math.abs(this.outBuf[0][j]));
          this.peak[3] = Math.max(this.peak[3], Math.abs(this.outBuf[1][j]));
        }
      }
    }
    if (currentTime - this.lastPost > 0.03) {
      this.lastPost = currentTime;
      this.port.postMessage({
        t: 'status',
        led: [x.w2_led(0), x.w2_led(1)],
        text: [this.cstr(x.w2_status(0)), this.cstr(x.w2_status(1))],
        global: this.cstr(x.w2_global_status()),
        alt: x.w2_alt_active ? x.w2_alt_active() : 0,
        progress: [x.w2_progress(0), x.w2_progress(1)],
        peak: this.peak, chunks: this.chunks,
      });
      this.peak = [0, 0, 0, 0];
    }
    return true;
  }
}
registerProcessor('wingie2', Wingie2Processor);
