const audio = el('music-audio');
const timeline = el('timeline');
const audioMode = el('music-mode');
const musicState = el('music-state');
let musicUrl, musicContext, playback, spectrumNode, scoreSample;
let closing = Promise.resolve();
const musicHeaders = {'X-CarCluster-Bench':'1'};
const samples = new Float32Array(1024);
const spectrum = new Uint8Array(1024);
const analysers = [];
function prepareMusic() {
  if (musicContext) return;
  musicContext = new AudioContext();
  const media = musicContext.createMediaElementSource(audio);
  media.connect(musicContext.destination);
  spectrumNode = musicContext.createAnalyser();
  spectrumNode.fftSize = 2048;
  spectrumNode.smoothingTimeConstant = .35;
  spectrumNode.minDecibels = -95;
  spectrumNode.maxDecibels = -10;
  media.connect(spectrumNode);
  const bass = musicContext.createBiquadFilter();
  bass.type = 'lowpass';
  bass.frequency.value = 180;
  // Explicit speaker mixing duplicates mono while retaining true stereo separation.
  bass.channelCount = 2;
  bass.channelCountMode = 'explicit';
  const splitter = musicContext.createChannelSplitter(2);
  media.connect(bass).connect(splitter);
  for (let channel = 0; channel < 2; ++channel) {
    const analyser = musicContext.createAnalyser();
    analyser.fftSize = samples.length;
    splitter.connect(analyser, channel);
    analysers.push(analyser);
  }
}
function stereoFrame(run, gain) {
  const targets = analysers.map((analyser, channel) => {
    analyser.getFloatTimeDomainData(samples);
    const rms = Math.sqrt(samples.reduce((sum, value) => sum + value * value, 0) / samples.length);
    run.peaks[channel] = Math.max(rms, run.peaks[channel] * .82);
    return Math.min(100, Math.round(run.peaks[channel] * gain * 100));
  });
  if (run.mode === 'mirror') targets.fill(Math.max(...targets));
  return {left:targets[0],right:targets[1]};
}
async function postAudio(path, body, keepalive = false) {
  const response = await fetch(path, {method:'POST', headers:musicHeaders,
    body:new URLSearchParams(body), keepalive, signal:AbortSignal.timeout(1250)});
  if (body.action === 'stop' && response.status === 409) return response;
  if (!response.ok) throw Error(await response.text() || '请先退出驾驶并释放手动控制');
  return response;
}
const showPost = (data, keepalive) => postAudio('/api/bench/show',data,keepalive);
function musicFrame(run) {
  if (playback !== run) return;
  if (audio.paused || audio.seeking) { stopMusic('已暂停'); return; }
  const gain = Number(el('music-gain').value);
  const ms = Math.round(audio.currentTime * 1000);
  if (ms === run.previous) {
    if (performance.now() - run.progress >= 1200) stopMusic('播放停滞，已停止输出');
    return;
  }
  if (ms < run.previous) { stopMusic('已跳转，请重新播放'); return; }
  run.previous = ms;
  run.progress = performance.now();
  if (run.session) {
    spectrumNode.getByteFrequencyData(spectrum);
    const targets = run.mode === 'score'
      ? window.score.cue(ms + Math.min(140, Math.round(run.latency / 2)))
      : run.tracker.frame(ms, spectrum, musicContext.sampleRate, gain, run.latency);
    run.pending = {action:'frame',session:run.session,seq:++run.sequence,ms,...targets};
  } else run.pending = stereoFrame(run,gain);
  pumpFrame(run);
}
// A slow response replaces pending work with the latest clock sample, never a backlog.
async function pumpFrame(run) {
  if (playback !== run || run.sending || !run.pending) return;
  const payload = run.pending;
  run.pending = null;
  const sent = performance.now();
  try {
    run.sending = run.session ? showPost(payload) : postAudio('/api/bench/music',payload);
    await run.sending;
    run.accepted = true;
    run.latency = run.latency * .75 + (performance.now() - sent) * .25;
    if (playback === run) musicState.textContent = `播放中 · 往返约 ${Math.round(run.latency)} ms`;
  } catch (error) {
    if (playback === run) stopMusic(error.message);
  } finally {
    run.sending = null;
    if (run.pending) pumpFrame(run);
  }
}
function stopMusic(message = '演出已停止') {
  const run = playback;
  if (!run) return closing;
  playback = null;
  clearInterval(run.timer);
  audio.pause();
  musicState.textContent = message;
  el('music-play').disabled = false;
  closing = (async () => {
    try {
      if (run.starting) await run.starting;
      if (run.session) await showPost({action:'stop',session:run.session},true);
      else {
        if (run.sending) await run.sending.catch(() => {});
        if (run.accepted) await postAudio('/api/bench/action',{action:'stop'},true);
      }
    } catch {
      if (!playback && (run.session || run.accepted)) musicState.textContent = '未确认停止，设备断流保护将在 1.6 秒内接管';
    }
  })();
  return closing;
}
function selectMusic() {
  stopMusic();
  if (musicUrl) URL.revokeObjectURL(musicUrl);
  const mode = audioMode.value;
  const scored = mode === 'score';
  const meta = window.score.meta;
  el('file-label').hidden = el('gain-label').hidden = scored;
  el('music-info').textContent = scored
    ? `${meta.title} · ${meta.version} · ${meta.durationMs / 1000} 秒 · 偏移 ${meta.offsetMs} ms。其他录音请选择随歌。`
    : ({show:'随歌分析低频起音、中频能量和高频瞬态。',mirror:'两根指针同步跟随低频峰值。',stereo:'低频左声道驱动车速，右声道驱动转速。'})[mode] +
      '音频仅在本机播放。';
  const file = scored ? (scoreSample ||= window.score.sample()) : el('music-file').files[0];
  musicUrl = file && URL.createObjectURL(file);
  timeline.value = 0;
  timeline.disabled = true;
  el('position').textContent = '0:00';
  musicState.textContent = scored ? '内置编舞样例已就绪' : file?.name || '退出驾驶后选择本地音频';
  if (musicUrl) audio.src = musicUrl;
  else { audio.removeAttribute('src'); audio.load(); }
}
async function playMusic() {
  if (playback) return;
  if (!musicUrl) { musicState.textContent = '请先选择本地音频文件'; return; }
  const run = playback = {mode:audioMode.value, sequence:0, peaks:[0,0], latency:100, tracker:new window.score.Analyzer()};
  el('music-play').disabled = true;
  try {
    prepareMusic();
    const ready = musicContext.resume();
    await Promise.all([closing, ready]);
    if (playback !== run) return;
    if (audio.error) throw Error('音频无法解码，请更换录音');
    if (run.mode === 'score' || run.mode === 'show') {
      run.starting = showPost({action:'start'}).then(r => r.json()).then(({session}) => {
        if (!Number.isInteger(session) || session < 1) throw Error('未获得演出会话');
        run.session = session;
      });
      await run.starting;
      if (playback !== run) return;
    }
    await audio.play();
    if (playback !== run) return;
    musicFrame(run);
    if (playback === run) run.timer = setInterval(() => musicFrame(run), 110);
  } catch (error) { if (playback === run) stopMusic(error.message); }
}
function position(seconds) {
  el('position').textContent = Math.floor(seconds / 60) + ':' + String(Math.floor(seconds % 60)).padStart(2,'0');
}
el('music-file').addEventListener('change',selectMusic);
audioMode.addEventListener('change',selectMusic);
el('music-play').addEventListener('click',playMusic);
el('music-stop').addEventListener('click',() => stopMusic());
audio.addEventListener('ended',() => stopMusic('曲终，已交还控制'));
audio.addEventListener('pause',() => { if (audio.paused && !audio.ended) stopMusic('已暂停'); });
audio.addEventListener('error',() => {
  stopMusic('音频无法解码');
  if (musicUrl) musicState.textContent = '音频无法解码，请更换录音';
});
audio.addEventListener('loadedmetadata',() => {
  if (Number.isFinite(audio.duration)) { timeline.max = audio.duration; timeline.disabled = false; }
});
audio.addEventListener('timeupdate',() => {
  if (timeline.matches(':active')) return;
  timeline.value = audio.currentTime;
  position(audio.currentTime);
});
timeline.addEventListener('input',() => { stopMusic('进度已更改，请重新播放'); position(Number(timeline.value)); });
timeline.addEventListener('change',() => { stopMusic(); audio.currentTime = Number(timeline.value); });
window.addEventListener('pagehide',() => stopMusic());
selectMusic();
