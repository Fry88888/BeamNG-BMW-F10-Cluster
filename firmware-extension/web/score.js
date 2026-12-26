// The reference track and its cues share one sample clock. No recording or
// timeline is uploaded. External files use frequency analysis only.
window.score = (() => {
  const beatMs = 500, intro = 4, rate = 24000;
  const notes = [
    'EEE-EEE-EGCDE---', 'FFFFFEEEEDDED-G-',
    'EEE-EEE-EGCDE---', 'FFFFFEEEGGFDC---'
  ].join('');
  const end = intro + notes.length;
  const meta = {
    title: '铃儿响叮当 · 台架钟琴版', version: 'K1', offsetMs: 0,
    durationMs: (end + 4) * beatMs, bpm: 120,
    // Beat, fuel, oil, light, sustained accent. Discrete accents change only
    // at phrase boundaries. The three slow channels interpolate between rows.
    keys: [[0,0,0,0,0], [4,24,18,65,0], [20,46,39,75,1],
           [36,62,60,82,0], [52,78,75,93,2], [64,88,85,100,1],
           [68,55,55,65,0], [72,0,0,0,0]]
  };
  const unit = x => Math.min(1, Math.max(0, x));
  const smooth = x => unit(x) ** 2 * (3 - 2 * unit(x));
  const percent = x => Math.round(100 * unit(x));
  const tau = Math.PI * 2;

  function sample() {
    const n = rate * meta.durationMs / 1000;
    const track = new Float32Array(n);
    const samplesPerBeat = rate * beatMs / 1000;
    function voice(at, length, hz, level, drum = false) {
      const start = at * samplesPerBeat;
      for (let i = 0; i < length * samplesPerBeat && start + i < n; ++i) {
        const t = i / rate;
        const phase = tau * hz * t;
        const gain = Math.min(1, t * 180) * (1 - i / (length * samplesPerBeat)) ** 2;
        track[start + i] += level * gain * (drum ?
          Math.sin(phase + 8 * (1 - Math.exp(-28 * t))) :
          Math.sin(phase) + 0.34 * Math.sin(phase * 2.01) + 0.16 * Math.sin(phase * 3.95));
      }
    }
    const pitch = {C: 523.25, D: 587.33, E: 659.25, F: 698.46, G: 783.99};
    for (let i = 0; i < intro; ++i) voice(i, 2, pitch['CEGE'[i]], .06 + .024 * i);
    for (let i = 0; i < notes.length; ++i) {
      const b = i + intro, note = notes[i];
      if (note !== '-') {
        voice(b, notes[i + 1] === '-' ? 2.9 : 1.5, pitch[note], i >= 32 ? .24 : .21);
        if (i >= 32) voice(b, 1.3, pitch[note] / 2, .13);
      }
      if (!(i % 2)) {
        voice(b, .72, 63, .25, true);
        voice(b, 1.96, pitch['CCCCFFGGCCCCFFGC'[Math.floor(i / 4)]] / 4, .14);
      }
      if (i % 2 || i >= 48) voice(b, .6, 2387, .065);
      if (i >= 48 && i < 60) voice(b + .5, .4, 1860, .045);
    }
    [pitch.C, pitch.E, pitch.G].forEach(hz => voice(end, 4, hz, .13));

    // PCM16 mono WAV, built locally only after the user selects this preset.
    const data = new DataView(new ArrayBuffer(44 + n * 2));
    const ascii = (i, text) => [...text].forEach((c, k) => data.setUint8(i + k, c.charCodeAt(0)));
    const u32 = (i, value) => data.setUint32(i, value, true);
    const u16 = (i, value) => data.setUint16(i, value, true);
    ascii(0, 'RIFF'); u32(4, 36 + n * 2); ascii(8, 'WAVEfmt '); u32(16, 16);
    u16(20, 1); u16(22, 1); u32(24, rate); u32(28, rate * 2); u16(32, 2); u16(34, 16);
    ascii(36, 'data'); u32(40, n * 2);
    for (let i = 0; i < n; ++i) data.setInt16(44 + 2 * i, 32767 * Math.tanh(track[i]), true);
    return new Blob([data.buffer], {type:'audio/wav'});
  }

  function cue(ms) {
    const b = unit((ms - meta.offsetMs) / meta.durationMs) * meta.durationMs / beatMs;
    let i = 0;
    while (i + 2 < meta.keys.length && b >= meta.keys[i + 1][0]) ++i;
    const a = meta.keys[i], z = meta.keys[i + 1];
    const k = smooth((b - a[0]) / (z[0] - a[0]));
    const slow = j => Math.round(a[j] + (z[j] - a[j]) * k);
    const result = {fuel:slow(1), oil:slow(2), light:slow(3), group:0, accent:a[4]};
    let speed, rpm;
    if (b < intro) {
      speed = .46 * smooth((b - .5) / 3.5);
      rpm = .52 * smooth((b - 1) / 3);
    } else if (b >= end) {
      speed = rpm = .70 * smooth((end + 4 - b) / 4);
    } else {
      const t = b - intro;
      const pulse = Math.exp(-2.8 * (t % 1));
      const down = Math.exp(-1.9 * (t % 2));
      const lift = smooth(t / 48);
      speed = .14 + .34 * down + .16 * lift;
      rpm = .19 + .12 * lift + .3 * pulse + .14 * Math.sin(Math.PI * t / 2);
      if (t >= 48) speed = rpm = .42 + .3 * down + .17 * Math.sin(Math.PI * t / 4);
      if (t % 1 < .44) result.group = t >= 48 && t % 4 < 1 ? 4 : t % 2 < 1 ? 1 : 2;
      if (t >= 32 && t < 48 && t % 8 < .44) result.group = 3;
    }
    return {...result, speed:percent(speed), rpm:percent(rpm)};
  }

  // Analyze successive spectra at their playback timestamps, not HTTP arrival
  // times. The floor follows downwards faster than it rises. Peaks decay over
  // ~1.5 s and long energy controls the two slow gauges. No melody inference.
  class Analyzer {
    constructor() {
      this.prev = null;
      this.floor = [0,0,0];
      this.peak = [.25,.25,.25];
      this.energy = [0,0,0];
      this.level = 0;
      this.onset = -1000;
      this.side = 0;
      this.bellSide = 2;
      this.accent = 0;
    }

    frame(ms, spectrum, sampleRate, gain = 3, latency = 0) {
      if (this.prev !== null && ms < this.prev) Object.assign(this, new Analyzer());
      const dt = this.prev === null ? 100 : Math.min(1000, Math.max(1, ms - this.prev));
      this.prev = ms;
      const band = (lo, hi) => {
        const bins = 2 * spectrum.length / sampleRate;
        const first = Math.max(1, Math.ceil(lo * bins));
        const last = Math.min(spectrum.length, Math.ceil(hi * bins));
        let sum = 0;
        for (let i = first; i < last; ++i) sum += (spectrum[i] / 255) ** 2;
        return Math.sqrt(sum / Math.max(1, last - first));
      };
      const previous = this.energy;
      const rms = [band(35,180), band(180,2100), band(2600,9800)];
      this.energy = rms.map((v, i) => {
        const time = v > this.floor[i] ? 4200 : 240;
        this.floor[i] += (v - this.floor[i]) * (1 - Math.exp(-dt / time));
        const signal = Math.max(0, v - this.floor[i] * .84 - .045);
        this.peak[i] = Math.max(.22, signal, this.peak[i] * Math.exp(-dt / 1500));
        return unit(gain / 3 * signal / this.peak[i]);
      });
      const [bass, mid, high] = this.energy;
      const kick = bass - previous[0] > .19;
      const bell = high - previous[2] > .18;
      this.level += ((bass + mid + high) / 3 - this.level) * (1 - Math.exp(-dt / 1700));
      if ((kick || bell) && ms - this.onset >= 190) {
        this.onset = ms;
        if (bell && !kick) this.bellSide = 3 - this.bellSide;
        this.side = kick && bell ? 4 : kick ? 3 : this.bellSide;
      }
      if (this.level > .60) this.accent = 1;
      else if (this.level < .35) this.accent = 0;
      if (Math.max(...rms) < .05) {
        this.side = 0;
        this.accent = 0;
        return {speed:0, rpm:0, oil:0, fuel:0, light:0, group:0, accent:0};
      }
      // Keep a transient in the latest pending frame for one measured RTT.
      const hold = Math.min(260, Math.max(140, latency + 20));
      return {
        speed:percent(.72 * bass + .13 * mid), rpm:percent(.70 * mid + .16 * bass),
        oil:percent(.92 * this.level), fuel:percent(.15 + .72 * this.level),
        light:percent(.20 + .33 * this.level + .42 * Math.max(high, bass)),
        group:ms - this.onset < hold ? this.side : 0, accent:this.accent
      };
    }
  }
  return {sample, cue, meta, Analyzer};
})();
