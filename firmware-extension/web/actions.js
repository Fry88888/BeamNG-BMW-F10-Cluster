const saveForms = {'/api/bench/options':'options','/api/bench/settings':'settings',
  '/api/bench/fuel-calibration':'fuel-curve','/api/bench/language':'language'};
async function send(path, params) {
  const form = saveForms[path];
  if (form) dirty.delete(form);
  try {
    const r = await fetch(path, {method:'POST',signal:AbortSignal.timeout(5000), headers:{'X-CarCluster-Bench':'1'}, body:new URLSearchParams(params)});
    if (!r.ok) throw Error(await r.text());
    const confirmed = await status(form);
    el('result').textContent = confirmed ? '已执行' : '命令已接受，状态尚未确认';
  } catch (e) {
    if (form) dirty.add(form);
    el('result').textContent = '操作未完成 · ' + e.message;
  }
}
el('options').addEventListener('submit', event => {
  event.preventDefault();
  const values = {};
  for (const key of ['followLights','ignitionLink','autoShift','cruiseLink','legacyWarnings'])
    values[key] = Number(event.currentTarget.elements.namedItem(key).checked);
  values.faultMask = faultBoxes.reduce((mask,box,i) => mask | (box.checked ? 1 << i : 0),0);
  send('/api/bench/options', values);
});
el('reset-sweep').addEventListener('click',() => {
  el('curve').value = 0;
  el('duration').value = 3600;
  el('amplitude').value = 90;
});
let clearNotice;
new MutationObserver(() => {
  clearTimeout(clearNotice);
  if (el('result').textContent) clearNotice = setTimeout(() => el('result').textContent = '',4500);
}).observe(el('result'),{childList:true});
document.querySelectorAll('button[data-action]').forEach(button =>
  button.addEventListener('click', async () => {
    if (button.dataset.action === 'stop' || button.dataset.action === 'live') {
      await stopMusic();
      clearTimeout(manualTimer);
      manualTimer = manualPending = undefined;
      await manualInFlight;
      if(button.dataset.action==='live') dirty.delete('manual');
    }
    const params = {action:button.dataset.action};
    if (params.action === 'sweep') {
      for (const key of ['curve','duration','amplitude']) {
        if (!el(key).checkValidity()) {
          el('sweep').open = true;
          el(key).reportValidity();
          return;
        }
        params[key] = el(key).value;
      }
    }
    send('/api/bench/action', params);
  }));
el('settings').addEventListener('submit', event => {
  event.preventDefault();
  const form = event.currentTarget;
  const data = new FormData(form);
  data.set('metric', form.elements.metric.checked ? '1' : '0');
  data.set('tyreGlobal', form.elements.tyreGlobal.checked ? '1' : '0');
  data.set('startupQuiet', form.elements.startupQuiet.checked ? '1' : '0');
  data.set('keepAlive', String(keepAliveMask()));
  send('/api/bench/settings', data);
});
el('manual').addEventListener('submit', event => {
  event.preventDefault();
  queueManual(true);
});
el('fuel-curve').addEventListener('submit', event => {
  event.preventDefault();
  const data = new FormData(event.currentTarget);
  for (const keys of [['empty','half','full'],['rightEmpty','rightHalf','rightFull']]) {
    const [a,b,c] = keys.map(k => Number(data.get(k)));
    if ((a-b)*(b-c) <= 0) {
      el('result').textContent = '每侧的半箱值须严格位于空箱与满箱之间';
      return;
    }
  }
  send('/api/bench/fuel-calibration', data);
});
el('language').addEventListener('submit', event => {
  event.preventDefault();
  send('/api/bench/language', new FormData(event.currentTarget, event.submitter));
});
async function pollStatus() {
  const ok = await status();
  if (ok) {
    const serial = statusSerial;
    for (let i=0; i<5; ++i) {
      await new Promise(resolve => setTimeout(resolve,140));
      if (document.hidden || playback || serial !== statusSerial) break;
      const revision = mixRevision;
      try {
        const response = await fetch('/api/bench/gauges',{cache:'no-store',signal:AbortSignal.timeout(700)});
        if (!response.ok) break;
        const [speed,rpm,oil,fuel,gear,displayGearNumber] = await response.json();
        if (serial !== statusSerial) break;
        paintReadings({speed,rpm,oil,fuel,gear,displayGearNumber,settings:lampDeviceStatus.settings},revision);
      } catch { break; }
    }
  }
  setTimeout(pollStatus,document.hidden ? 2500 : ok && !playback ? 140 : 750);
}
const keepAliveSpecs = [
  '0x381 网关握手', '0x130 ICM', '0x0C4 转向角', '0x0AA 轮速', '0x3D0 电池', '0x368 胎压',
];
const keepAliveBoxes = [];
for (const name of keepAliveSpecs) {
  const label = document.createElement('label');
  label.className = 'check';
  const input = document.createElement('input');
  input.type = 'checkbox';
  input.dataset.bit = keepAliveBoxes.length;
  const text = document.createElement('span');
  text.textContent = name;
  label.append(input, text);
  el('keepalive-list').append(label);
  keepAliveBoxes.push(input);
}
function keepAliveMask() {
  return keepAliveBoxes.reduce((mask, box) => mask | (box.checked ? 1 << Number(box.dataset.bit) : 0), 0);
}
function syncKeepAlive(mask) {
  for (const box of keepAliveBoxes) box.checked = Boolean(mask & (1 << Number(box.dataset.bit)));
}
document.querySelectorAll('button[data-lamp]').forEach(button =>
  button.addEventListener('click', async () => {
    const lamp = (lampDeviceStatus?.lamps || []).find(item => item.name === button.dataset.lamp);
    if (!lamp) { el('result').textContent = '灯清单尚未加载，请稍候'; return; }
    await send('/api/bench/lamp', {id:lamp.id, on:button.dataset.lampOn});
  }));
function openLinkedPanel() {
  const panel = el(location.hash.slice(1));
  if (!panel) return;
  for (let parent = panel; parent; parent = parent.parentElement) {
    if (parent.tagName === 'DETAILS') parent.open = true;
  }
  panel.scrollIntoView({block:'start'});
}
window.addEventListener('hashchange', openLinkedPanel);
for (const link of document.querySelectorAll('a[href^="#"]')) {
  link.addEventListener('click', () => { if (link.hash === location.hash) openLinkedPanel(); });
}
openLinkedPanel();
pollStatus();
