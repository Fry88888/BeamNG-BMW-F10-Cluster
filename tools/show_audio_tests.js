// Node-only, no browser, network or physical output. Optionally export fixtures
// for the desktop browser and a later synchronized bench recording.
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
global.window = {};
require('../firmware-extension/web/score.js');
const score = window.score;

const blank = {speed:0,rpm:0,fuel:0,oil:0,light:0,group:0,accent:0};
function check(frame) {
  assert.deepEqual(Object.keys(frame).sort(), Object.keys(blank).sort());
  for (const [k,v] of Object.entries(frame)) {
    assert(Number.isInteger(v) && v >= 0 && v <= (k === 'group' ? 4 : k === 'accent' ? 2 : 100));
  }
}
function spectrum(bass, mid, high) {
  return Uint8Array.from({length:1024}, (_, i) => {
    const hz = i * 48000 / 2048;
    return hz < 180 ? bass : hz < 2100 ? mid : hz > 2600 ? high : 0;
  });
}
function analysis() {
  const silence = spectrum(0,0,0);
  const a = new score.Analyzer();
  for (let t = 0; t < 2000; t += 100) assert.deepEqual(a.frame(t, silence, 48000), blank);
  let beats = 0;
  for (let t = 2000; t < 32000; t += 100) {
    const b = t % 500 === 0;
    const f = a.frame(t, b ? spectrum(235,12,0) : silence, 48000);
    check(f);
    if (b) {
      assert(f.speed > f.rpm && f.rpm > 0 && f.group === 3);
      ++beats;
    } else assert.deepEqual(f, blank);
  }
  assert.equal(beats, 60);
  const mid = a.frame(32000, spectrum(0,230,0), 48000);
  assert(mid.rpm > mid.speed && mid.speed > 0);
  const bell = a.frame(32100, spectrum(0,2,240), 48000);
  assert(bell.group === 1 || bell.group === 2);
  a.frame(32150, silence, 48000);
  assert.equal(a.frame(32200, spectrum(0,2,240), 48000).group, 0);
  const bell2 = a.frame(32400, spectrum(0,2,240), 48000);
  assert(bell2.group === 0);
  a.frame(32500, silence, 48000);
  assert.notEqual(a.frame(32600, spectrum(0,2,240), 48000).group, bell.group);
  assert.deepEqual(a.frame(10, silence, 48000), blank);
  const lagged = new score.Analyzer();
  lagged.frame(0, spectrum(235,12,0), 48000);
  assert.equal(lagged.frame(190, spectrum(100,12,0), 48000, 3, 210).group, 3);
  assert.equal(lagged.frame(280, spectrum(100,12,0), 48000, 3, 210).group, 0);
  const loud = spectrum(224,193,157);
  const start = a.frame(200, loud, 48000);
  let finish;
  for (let t = 300; t <= 5000; t += 100) {
    finish = a.frame(t, loud, 48000);
    check(finish);
  }
  assert(finish.fuel > start.fuel && finish.oil > start.oil);
  assert.deepEqual(a.frame(5100, silence, 48000), blank);
}

function fixture(name) {
  const rate = 24000, channels = name === 'alternate' ? 2 : 1;
  const n = rate * 8, frames = n * channels * 2, file = Buffer.alloc(frames + 44);
  file.write('RIFF',0); file.writeUInt32LE(frames + 36,4); file.write('WAVEfmt ',8);
  file.writeUInt32LE(16,16); file.writeUInt16LE(1,20); file.writeUInt16LE(channels,22);
  file.writeUInt32LE(rate,24); file.writeUInt32LE(rate * channels * 2,28);
  file.writeUInt16LE(channels * 2,32); file.writeUInt16LE(16,34);
  file.write('data',36); file.writeUInt32LE(frames,40);
  for (let i = 0; i < n; ++i) {
    const t = i / rate, phase = t % .5;
    const gain = name === 'silence' ? 0 : name === 'click' ? Math.exp(-22 * phase) : .6;
    const value = Math.round(Math.sin(2 * Math.PI * 90 * t) * gain * 23000);
    const ch = channels === 2 ? Math.floor(t) % 2 : 0;
    file.writeInt16LE(value, 44 + 2 * (i * channels + ch));
  }
  return file;
}

// Exercise the production peak follower with the fixture channels after
// speaker mixing. The actual WebAudio graph still needs a browser test.
function stereo(files) {
  const source = fs.readFileSync(path.join(__dirname,'../firmware-extension/web/music.js'), 'utf8');
  const first = source.indexOf('function stereoFrame(');
  assert(first >= 0);
  const channels = [new Float32Array(1024),new Float32Array(1024)];
  const stereoFrame = require('node:vm').runInNewContext(
    '(' + source.slice(first,source.indexOf('\n}',first) + 2) + ')',
    {samples:new Float32Array(1024),
     analysers:channels.map(input => ({getFloatTimeDomainData:out => out.set(input)}))});
  const render = (key, second, mode) => {
    const n = files[key].readUInt16LE(22);
    for (const [channel, input] of channels.entries()) {
      for (let i = 0; i < input.length; ++i) {
        const index = ((second * 24000 + i) * n + channel % n) * 2;
        input[i] = files[key].readInt16LE(44 + index) / 32768;
      }
    }
    return stereoFrame({peaks:[0,0],mode}, 2);
  };
  const empty = render('silence',0,'stereo');
  assert(!empty.left && !empty.right);
  const mono = render('mono',0,'stereo');
  assert(mono.left > 0 && mono.left === mono.right);
  for (let i = 0; i < 8; ++i) {
    const f = render('alternate',i,'stereo');
    assert(i % 2 ? f.right && !f.left : f.left && !f.right);
    const mirror = render('alternate',i,'mirror');
    assert(mirror.left && mirror.left === mirror.right);
  }
}

async function reference() {
  const wav = Buffer.from(await score.sample().arrayBuffer());
  assert.equal(wav.toString('ascii', 0, 4), 'RIFF');
  assert.equal(wav.readUInt16LE(22), 1);
  assert.equal(wav.readUInt32LE(40) * 1000 / wav.readUInt32LE(28), score.meta.durationMs);
  const {durationMs,offsetMs,bpm} = score.meta;
  assert.equal(durationMs, 36000);
  assert.equal(offsetMs, 0);
  assert.equal(bpm, 120);
  for (let i = 44; i < wav.length; i += 24000) {
    let max = 0;
    for (let j = i; j < i + 24000; j += 2) max = Math.max(max, Math.abs(wav.readInt16LE(j)));
    assert(max > 100 && max < 32767);
  }
  const groups = new Set(), accents = new Set();
  for (let ms = 0; ms <= durationMs; ms += 10) {
    const frame = score.cue(ms);
    check(frame);
    groups.add(frame.group); accents.add(frame.accent);
    assert.deepEqual(frame, score.cue(ms)); // exact seek replay, no integrated clock
  }
  assert.deepEqual(groups, new Set([0,1,2,3,4]));
  assert.deepEqual(accents, new Set([0,1,2]));
  assert.deepEqual(score.cue(-25), blank);
  assert.deepEqual(score.cue(durationMs + 25), blank);
  assert.equal(score.cue(2000).group, 1);
  assert.equal(score.cue(18000).group, 3);
  assert.equal(score.cue(26000).group, 4);
  assert.equal(score.cue(34000).group, 0);
  const files = {K1:wav};
  for (const name of ['silence','mono','alternate','click']) files[name] = fixture(name);
  for (let i = 0; i < 24000 * 8; ++i) {
    assert.equal(files.silence.readInt16LE(44 + i * 2), 0);
    const left = files.alternate.readInt16LE(44 + i * 4);
    const right = files.alternate.readInt16LE(46 + i * 4);
    const mono = files.mono.readInt16LE(44 + i * 2);
    assert.equal(left + right, mono);
    assert.equal(Math.floor(i / 24000) % 2 ? left : right, 0);
  }
  stereo(files);
  if (process.argv[2] === '--export') {
    const dir = process.argv[3];
    fs.mkdirSync(dir, {recursive:true});
    for (const [key, data] of Object.entries(files))
      fs.writeFileSync(path.join(dir, key + '.wav'), data, {flag:'wx'});
  }
}
analysis();
reference().then(() => console.log('PASS: beat response, silence, band separation, refractory gap, K1 WAV, 3601 cue samples and five generated fixtures, stereo/mirror peaks'));
