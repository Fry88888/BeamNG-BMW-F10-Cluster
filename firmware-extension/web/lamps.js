const lampInputs = new Map();
function showLamps(lamps) {
  for (const lamp of lamps) {
    const record = lampRecord(String(lamp.id));
    if (unresponsive(String(lamp.id), lamp)) {
      lampInputs.get(lamp.id)?.label.remove();
      lampInputs.delete(lamp.id);
      continue;
    }
    if (!lampInputs.has(lamp.id)) {
      const label = document.createElement('label');
      const input = document.createElement('input');
      const text = document.createElement('span');
      input.type = 'checkbox';
      input.addEventListener('change', async () => {
        input.disabled = true;
        await send('/api/bench/lamp', {id:lamp.id, on:input.checked ? '1' : '0'});
        input.disabled = false;
        await status();
      });
      label.append(input, text);
      el(lamp.candidate ? 'lamps-warnings' : 'lamps-base').append(label);
      lampInputs.set(lamp.id, { label, input, text });
    }
    const {input, text} = lampInputs.get(lamp.id);
    if (!input.disabled) input.checked = lamp.on;
    text.textContent = lamp.name + (lamp.observed === '未验证' || !lamp.observed ? ' · 实验' : record?.result === '只有液晶提示' ? ' · 小屏' : '') +
      (lamp.pending && lamp.on ? ' · 待发送' : lamp.override ? ' · 手动' : '');
    text.title = record?.note || '';
  }
}
const lampStorageKey = 'carcluster-lamp-test-9291408-01-v1';
let lampRecords = {};
try { lampRecords = JSON.parse(localStorage.getItem(lampStorageKey) || '{}') || {}; } catch {}
const lampCases = new Map();
let lampDeviceStatus;
let lampBusy = false;
let thresholdCount = 0;
const maxThresholds = 12;

function unresponsive(key, lamp) {
  return key === 'start-stop' || lamp?.observed === '没反应' ||
    lampCases.get(key)?.observation?.result === '没反应' || lampRecords[key]?.result === '没反应';
}
function targetSelect(value, allowOff, offLabel = '不联动') {
  const select = document.createElement('select');
  select.dataset.lampTarget = '';
  if (allowOff) select.add(new Option(offLabel, '-1'));
  for (const lamp of lampDeviceStatus.lamps) {
    if (!unresponsive(String(lamp.id), lamp)) select.add(new Option(lamp.name + (lamp.observed === '未验证' || !lamp.observed ? ' · 实验' : ''), lamp.id));
  }
  if (value !== undefined && ![...select.options].some(option => option.value === String(value))) {
    const old = new Option('旧设置（灯无反应）', value);
    old.disabled = true;
    select.add(old);
  }
  if (value !== undefined) select.value = value;
  return select;
}
function labelFor(text, field) {
  const label = document.createElement('label');
  label.append(text, field);
  return label;
}
function addThreshold(rule = {rpm:0, value:80}) {
  if (thresholdCount >= maxThresholds) return;
  const row = document.createElement('div');
  row.className = 'grid';
  const kind = document.createElement('select');
  kind.add(new Option('车速（km/h）', '0'));
  kind.add(new Option('转速（rpm）', '1'));
  kind.value = rule.rpm;
  const value = document.createElement('input');
  value.type = 'number';
  value.required = true;
  value.min = 1;
  value.value = rule.value;
  const updateLimit = () => { value.max = kind.value === '1' ? 10000 : 300; };
  kind.addEventListener('change', updateLimit);
  updateLimit();
  const target = targetSelect(rule.target, false);
  const behavior = document.createElement('select');
  behavior.add(new Option('常亮', 'steady'));
  behavior.add(new Option('闪烁', 'blink'));
  behavior.value = rule.blink ? 'blink' : 'steady';
  const period = document.createElement('input');
  period.type = 'number';
  period.min = 500;
  period.max = 5000;
  period.step = 100;
  period.required = true;
  period.value = rule.periodMs ?? 1500;
  const updatePeriod = () => { period.disabled = behavior.value !== 'blink'; };
  behavior.addEventListener('change', updatePeriod);
  updatePeriod();
  const remove = document.createElement('button');
  remove.type = 'button';
  remove.textContent = '删除';
  remove.addEventListener('click', () => {
    row.remove();
    --thresholdCount;
    el('add-threshold').disabled = false;
  });
  row.append(labelFor('读数', kind), labelFor('达到', value), labelFor('指示灯', target), labelFor('效果', behavior),
    labelFor('周期 ms', period), remove);
  el('thresholds').append(row);
  el('add-threshold').disabled = ++thresholdCount >= maxThresholds;
}
function loadLampConfig(s) {
  if (el('lamp-mapping').childElementCount) return;
  for (const source of s.lampSources) {
    el('lamp-mapping').append(labelFor(source.name, targetSelect(source.target, true)));
  }
  for (const rule of s.thresholds) addThreshold(rule);
  el('add-threshold').disabled = thresholdCount >= maxThresholds;
  el('save-lamp-config').disabled = false;
}
el('add-threshold').addEventListener('click', () => addThreshold());
el('lamp-config').addEventListener('submit', async event => {
  event.preventDefault();
  const button = el('save-lamp-config');
  button.disabled = true;
  const targets = Array.from(el('lamp-mapping').querySelectorAll('select'), field => Number(field.value));
  const rules = Array.from(el('thresholds').children, row => {
    const [rpm, value, target, behavior, period] = row.querySelectorAll('select, input');
    return {rpm:Number(rpm.value), value:Number(value.value), target:Number(target.value),
      blink:behavior.value === 'blink', periodMs:Number(period.value)};
  });
  try {
    const response = await fetch('/api/bench/lamp-config', {method:'POST',
      headers:{'X-CarCluster-Bench':'1', 'Content-Type':'application/json'}, body:JSON.stringify({targets,rules})});
    if (!response.ok) throw Error(await response.text());
    el('lamp-config-result').textContent = '已保存并应用';
    await status();
  } catch (error) { el('lamp-config-result').textContent = `保存失败：${error.message}`; }
  finally { button.disabled = false; }
});
function lampRecord(key) {
  return lampRecords[key] || lampCases.get(key)?.observation;
}
function loadLampCases(lamps, startStopLampId) {
  if (lampCases.size || !lamps.length) return;
  for (const lamp of lamps) {
    lampCases.set(String(lamp.id), {name:lamp.name, id:lamp.id,
      observation:lamp.observed && lamp.observed !== '未验证' ? {result:lamp.observed, note:lamp.observationNote || ''} : undefined,
      method:lamp.candidate && lamp.checkControlId != null ? `Check Control 警告（CC ${lamp.checkControlId}）` : '原车状态报文'});
  }
  lampCases.set('start-stop', {name:'自动启停图标', id:startStopLampId,
    method:'自动启停状态报文（在 6WA 仪表有公开记录，本表待验）'});
  lampCases.set('ignition', {name:'通电时短暂亮灯', method:'手动观察：重上仪表 12 V，记录刚亮起、随后消失的图标。'});
  lampCases.set('self-test', {name:'仪表菜单 02 System Test',
    method:'手动观察：可记录先前「确认后立即退出」的结果。网页不会执行这项自检。'});
  refreshLampCases();
}
function refreshLampCases() {
  const select = el('lamp-case');
  const previous = select.value;
  select.replaceChildren();
  for (const [key, item] of lampCases) {
    if (!unresponsive(key)) select.add(new Option(item.name, key));
  }
  if ([...select.options].some(option => option.value === previous)) select.value = previous;
  selectLampCase();
}
function selectLampCase() {
  const key = el('lamp-case').value;
  const item = lampCases.get(key);
  el('lamp-method').textContent = item?.method ? item.method + (item.observation ? ' · 历史记录 ' + item.observation.result : ' · 未验证') : '';
  el('lamp-observation').value = lampRecord(key)?.result || '';
  el('lamp-note').value = lampRecord(key)?.note || '';
  updateLampTest();
}
function updateLampTest() {
  if (!lampCases.size || !lampDeviceStatus) return;
  let completed = 0;
  for (const option of el('lamp-case').options) {
    const result = lampRecord(option.value)?.result;
    option.textContent = lampCases.get(option.value).name + (result ? ` · ${result}` : '');
    if (result) completed++;
  }
  const item = lampCases.get(el('lamp-case').value);
  const active = lampDeviceStatus.lampTest >= 0;
  const target = [...lampCases.values()].find(entry => entry.id === lampDeviceStatus.lampTest);
  const driving = lampDeviceStatus.age >= 0 && lampDeviceStatus.age < 2000;
  el('lamp-run').disabled = lampBusy || active || item?.id === undefined || driving;
  el('lamp-cancel').disabled = lampBusy || !active;
  el('lamp-case').disabled = el('lamp-next').disabled = lampBusy || active;
  el('lamp-save').disabled = lampBusy;
  el('lamp-progress').textContent = `已记录 ${completed}/${lampCases.size} 项` +
    (active ? ` · 正在测试：${target?.name || '灯光'}` : driving ? ' · 请先退出驾驶' : ' · 等待测试');
}
async function commandLampTest(id) {
  lampBusy = true;
  updateLampTest();
  try {
    const response = await fetch('/api/bench/lamp-test', {method:'POST',
      headers:{'X-CarCluster-Bench':'1'}, body:new URLSearchParams({id})});
    if (!response.ok) throw Error(await response.text());
    el('lamp-saved').textContent = id < 0 ? '测试已结束' : '命令已发送，请看实体仪表';
    await status();
    return true;
  } catch (e) { el('lamp-saved').textContent = `操作未完成：${e.message}`; return false; }
  finally { lampBusy = false; updateLampTest(); }
}
function nextLampCase() {
  const list = [...el('lamp-case').options].map(option => option.value);
  const index = list.indexOf(el('lamp-case').value);
  const next = [...list.slice(index + 1), ...list.slice(0, index)].find(key => !lampRecord(key)?.result);
  if (next === undefined) return;
  el('lamp-case').value = next;
  selectLampCase();
}
el('lamp-case').addEventListener('change', selectLampCase);
el('lamp-run').addEventListener('click', () => commandLampTest(lampCases.get(el('lamp-case').value).id));
el('lamp-cancel').addEventListener('click', () => commandLampTest(-1));
el('lamp-next').addEventListener('click', nextLampCase);
function refreshLampRecords() {
  showLamps(lampDeviceStatus.lamps);
  for (const select of el('lamp-config').querySelectorAll('[data-lamp-target]')) {
    const updated = targetSelect(select.value, select.options[0]?.value === '-1', select.options[0]?.text);
    const selected = updated.value;
    select.replaceChildren(...updated.options);
    select.value = selected;
  }
  refreshLampCases();
}
el('lamp-save').addEventListener('click', async () => {
  const key = el('lamp-case').value;
  const result = el('lamp-observation').value;
  if (!result) { el('lamp-saved').textContent = '请选择实际看到的效果'; return; }
  lampRecords[key] = {result, note:el('lamp-note').value.trim(), time:new Date().toISOString()};
  let saved = true;
  try { localStorage.setItem(lampStorageKey, JSON.stringify(lampRecords)); } catch { saved = false; }
  const stillListed = !unresponsive(key);
  if (lampDeviceStatus?.lampTest >= 0 && !await commandLampTest(-1)) return;
  if (lampDeviceStatus) refreshLampRecords();
  el('lamp-saved').textContent = saved ? '已保存效果' : '浏览器无法保存，请在关闭页面前导出';
  if (stillListed) nextLampCase();
  updateLampTest();
});
el('lamp-import').addEventListener('change', async event => {
  const input = event.currentTarget;
  const file = input.files[0];
  if (!file) return;
  try {
    if (!lampCases.size) throw Error('请等页面读到仪表灯清单');
    if (file.size > 65536) throw Error('文件超过 64 KB');
    const data = JSON.parse(await file.text());
    if (data.cluster !== '9291408-01' || !Array.isArray(data.tests)) throw Error('记录与本仪表不匹配');
    const results = new Set([...el('lamp-observation').options].map(option => option.value).filter(Boolean));
    let added = 0;
    for (const entry of data.tests) {
      if (!entry || typeof entry.key !== 'string' || !lampCases.has(entry.key) ||
          !results.has(entry.result) || lampRecords[entry.key]?.result) continue;
      lampRecords[entry.key] = {
        result:entry.result,
        note:typeof entry.note === 'string' ? entry.note.slice(0, 200) : '',
        time:typeof entry.time === 'string' ? entry.time.slice(0, 40) : ''
      };
      ++added;
    }
    refreshLampRecords();
    selectLampCase();
    updateLampTest();
    localStorage.setItem(lampStorageKey, JSON.stringify(lampRecords));
    el('lamp-saved').textContent = `已导入 ${added} 项，已记录的项目继续保留`;
  } catch (error) { el('lamp-saved').textContent = `导入记录失败：${error.message}`; }
  finally { input.value = ''; }
});
el('lamp-export').addEventListener('click', () => {
  const rows = [...lampCases].map(([key, item]) => ({
    key, name:item.name, method:item.method, ...(lampRecord(key) || {result:'未记录'})}));
  const url = URL.createObjectURL(new Blob([JSON.stringify({cluster:'9291408-01', tests:rows}, null, 2)],
    {type:'application/json'}));
  const download = document.createElement('a');
  download.href = url;
  download.download = 'BMW-9291408-01-lamp-tests.json';
  download.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
});
