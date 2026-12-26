function paintSlider(input) {
  const fill=(+input.value - +input.min) / (+input.max - +input.min);
  input.style.setProperty('--fill', (100 * (fill || 0)) + '%');
}
manualForm.addEventListener('input',()=>manualForm.querySelectorAll('input[type=range]').forEach(paintSlider));
const prefs = 'carcluster-theme-9291408-v1';
const root = document.documentElement;
const ownerNames = {...modeNames, game:'游戏联动', idle:'待机', manual:'手动控制',
  original:'原版手动控制', timeout:'游戏断流', lamp:'单灯测试', show:'随歌灯光秀'};
const sources = {game:'游戏',held:'保持',default:'默认',manual:'手动',demo:'演示'};
const ignitions = {off:'已断电',accessory:'附件供电',ready:'点火就绪',running:'运行中',
  coast:'滑行',unknown:'点火未知',idle:'待机',timeout:'断流',manual:'手动',demo:'演示'};
const faults = ['发动机','润滑／油温','蓄电池','水温','制动／过热','转向','DSC'];
const positions = ['左前','右前','左后','右后'];
const faultBoxes = faults.map(name => {
  const box = document.createElement('input');
  box.type = 'checkbox';
  const label = labelFor(name, box);
  label.className = 'check';
  el('fault-bits').append(label);
  return box;
});
function theme(mode) {
  root.dataset.drive = String(mode || 2);
  root.dataset.theme = 'panorama';
  root.dataset.motion = el('motion').checked ? 'on' : 'off';
}
try {
  const pref = JSON.parse(localStorage.getItem(prefs) || '{}');
  el('motion').checked = pref.motion ?? !matchMedia('(prefers-reduced-motion: reduce)').matches;
} catch {}
theme(2);
el('motion').addEventListener('change', () => {
  theme(lampDeviceStatus?.driveMode);
  try { localStorage.setItem(prefs, JSON.stringify({motion:el('motion').checked})); } catch {}
});
// Mirrored scales use the same live limits as the analog instruments.
function rail(node, max, ratio) {
  const rpm = node.id === 'rpm-dial';
  const key = rpm ? 'rev' : 'velocity';
  let g = el(key);
  if (!g || g.dataset.max !== String(max)) {
    const make = (parent,tag,attrs) => {
      const item = document.createElementNS('http://www.w3.org/2000/svg',tag);
      for (const [k,v] of Object.entries(attrs)) item.setAttribute(k,v);
      parent.append(item);
      return item;
    };
    g?.remove();
    g = make(el('rails'),'g',{id:key,'data-max':max});
    const d = 'M116 264 L36 163 Q29 154 36 144 L112 40 Q119 30 132 30 H300';
    const side = make(g,'g',rpm ? {transform:'translate(840) scale(-1 1)'} : {});
    const base = make(side,'path',{d,fill:'none',stroke:'#283e58','stroke-width':9});
    make(side,'path',{d,fill:'none',stroke:'url(#beam)','stroke-width':7,pathLength:1,class:'sweep-line'});
    const span = base.getTotalLength();
    const marker = t => base.getPointAtLength(span*t);
    const count = rpm && max%1000===0 && max<=10000 ? max/1000
      : !rpm && max%40===0 && max<=400 ? max/40 : !rpm && max===260 ? 13 : 8;
    for(let i=0;i<=count*4;i++){
      const t=i/(count*4), p=marker(t), q=marker(t+.001), r=marker(t-.001);
      const len=Math.hypot(q.x-r.x,q.y-r.y)||1;
      const x=(r.y-q.y)/len, y=(q.x-r.x)/len;
      const tick=i%4===0 ? 16 : 10;
      const color=rpm && t>=.85 ? '#ff5063' : tick===16 ? '#e0f4ff' : '#6b8da9';
      make(side,'line',{x1:p.x+x*6,y1:p.y+y*6,x2:p.x+x*tick,y2:p.y+y*tick,stroke:color,'stroke-width':tick===16?2:1});
      if (tick===16 && (count!==13 || (i%8===0 && i!==48) || i===52)) {
        const tx=p.x+x*32;
        make(g,'text',{x:rpm?840-tx:tx,y:p.y+y*32+5,fill:color,'text-anchor':'middle'}).textContent=
          rpm ? +(max*t/1000).toFixed(1) : Math.round(max*t);
      }
    }
    make(side,'circle',{r:4.5,fill:'white',class:'cursor'});
    g.point = marker;
  }
  const c=g.point(ratio), cursor=g.querySelector('.cursor');
  cursor.setAttribute('cx',c.x);cursor.setAttribute('cy',c.y);
  g.querySelector('.sweep-line').style.strokeDasharray=ratio+' 2';
}
function dial(id, value, max) {
  const node = el(id);
  if (root.dataset.theme === 'panorama' && max > 0) rail(node,max,Math.max(0,Math.min(1,value/max)));
  if (Number(node.dataset.max) !== max) {
    const scale = node.querySelector('.scale');
    scale.replaceChildren();
    const rpm = id === 'rpm-dial';
    const step = rpm ? 1000 : 20;
    const major = max % step === 0 && max >= step * 5 ? max / step : 8;
    for (let i = 0; i <= major * 5; ++i) {
      const ratio = i / (major * 5);
      const tick = document.createElement('i');
      tick.style.setProperty('--a', `${270 * ratio - 135}deg`);
      if (rpm && ratio >= .85) tick.classList.add('red');
      scale.append(tick);
      if (i % 5 !== 0) continue;
      tick.classList.add('major');
      const label = document.createElement('b');
      label.style.cssText = tick.style.cssText;
      label.className = tick.className;
      label.append(document.createElement('span'));
      label.firstChild.textContent = Math.round(ratio * max);
      scale.append(label);
    }
    node.dataset.max = max;
  }
  node.style.setProperty('--sweep', `${Math.max(0, Math.min(1, value / max)) * 270}deg`);
}
const ageText = age => age >= 0 ? `${age} ms 前` : '未收到';
const hex = n => n == null ? '—' : '0x' + n.toString(16).toUpperCase();
const readSignal = (valid, state, bit, on='有', off='无') =>
  !(valid & (1 << bit)) ? '未知' : (state & (1 << bit)) ? on : off;
const gears = ['', 'M1', 'M2', 'M3', 'M4', 'M5', 'M6', 'M7', 'M8', 'M9', '', 'P', 'R', 'N', 'D', 'S'];
function inputText(name, values) {
  if (!values) return name + ' —';
  return `${name}　${Math.round(values.speed)} km/h · ${Math.round(values.rpm)} rpm · ${values.oil} °C · ${values.fuel}% · ${gears[values.gear] || '—'} · ${driveModeNames[values.driveMode] || '—'}`;
}
function diagnostics(s, bytes, ms) {
  const fuel = s.fuelOutput || {};
  const canError = s.busOff || s.tec || s.rec || s.canTxResult > 0;
  const tx = s.canTxResult === 0 ? '成功' : s.canTxResult > 0 ? `失败 ${s.canTxResult}` : '未发送';
  el('can').textContent = s.busOff ? 'CAN BUS_OFF' : canError ? `CAN 异常 · ${s.tec}/${s.rec}` :
    fuel.rxAge >= 0 && fuel.rxAge < 2000 ? '收到 0x330' : '实体回传未确认';
  el('can').dataset.state = canError ? 'error' : fuel.rxAge >= 0 && fuel.rxAge < 2000 ? 'on' : 'off';
  el('can-detail').textContent = `CAN 错误计数　TEC ${s.tec} · REC ${s.rec} · EFLG ${hex(s.flags)}`;
  el('communication').textContent = [
    `最近发送 ${tx} (${ageText(s.canTxAge)}) · 0x330 回传 ${ageText(fuel.rxAge)}　${(fuel.rx || []).map(hex).join(' ')}`,
    `油表发送原值　左 ${fuel.raw ?? '—'} · 右 ${fuel.rightRaw ?? '—'}　回传字节不代表针位`,
    `固件 ELF ${s.appSha || '—'} · OTA ${s.appSlot || '—'}`,
    `完整状态 ${bytes} B · 请求耗时 ${ms} ms · 设备空闲堆 ${s.heap ?? '—'} B`,
  ].join('\n');
  el('sources').textContent = [
    `OutGauge ${ageText(s.age)} · ${s.extraKind || 'CCE'} ${ageText(s.extraAge)} · 序号 ${s.extraSeq ?? '—'} · 有效位 ${hex(s.extraValid)}`,
    inputText('游戏',s.gameValues), inputText('手动',s.manualValues), inputText('目标',s),
    'CC 请求 ' + (s.requestedWarnings || '—') + ' · 待发 ' + (s.pendingWarnings || '—') + ' · 已发 ' + (s.sentWarnings || '—')
  ].join('\n');
  const valid = s.extraOnline ? s.extraValid : 0;
  const flag = (i,on,off) => readSignal(valid & 1 ? s.flagsKnown : 0, s.extraFlags, i, on, off);
  const fault = i => readSignal(s.extraOnline ? s.faultsKnown : 0,s.faults,i,'故障','正常');
  const cce4 = s.extraOnline && s.extraKind === 'CCE4';
  el('fault-feed').textContent = (cce4
    ? 'CCE4 已连接 · ' + faults.map((name,i) => name + ' ' + fault(i)).join(' · ')
    : (s.extraOnline ? '当前 ' + s.extraKind : '未收到扩展数据') + '，七项故障联动需启用 CCE4 模组。')
    + ' 未知表示车辆未提供故障信号。勾选蓄电池后，燃油车接通点火未启动也显示充电提示。';
  const disable = readSignal(s.extraOnline ? s.stabilityKnown : 0,s.stability,0,'已关闭','启用');
  el('stability').textContent = 'DSC ' + (fault(6) === '故障' ? '故障' :
    flag(8,'介入') === '介入' ? '介入' : disable);
  const openings = [...positions,'引擎盖','后备箱'].map((name,i) =>
    name + ' ' + readSignal(s.extraOnline ? s.openingsKnown : 0,s.openings,i,'开','关'));
  const tyres = positions.map((name,i) =>
    name + ' ' + readSignal(s.extraOnline ? s.tyresKnown : 0,s.tyres,i,'爆胎','正常'));
  el('signals').textContent = [
    `配置 ${s.profile || '—'} · 会话 ${s.session || '—'} · ${['动力未知','汽油','柴油','纯电','混动'][s.powertrain] || '动力未知'} · ${['变速箱未知','自动','手动'][s.transmission] || '变速箱未知'} · 红线 ${s.redline || '—'} · 换挡阈值 ${s.shiftTarget || '关闭'}`,
    `点火等级 ${valid & 16 && s.ignitionLevel <= 3 ? s.ignitionLevel : '未知'} · 发动机 ${valid & 32 ? ['停转','运行'][s.engineRunning] || '未知' : '未知'} · 巡航 ${flag(7,'开启','关闭')} · 目标 ${valid & 8 ? s.cruiseKmh + ' km/h' : '未知'}`,
    `DSC ${disable} · DSC 介入 ${flag(8)} · ABS 介入 ${flag(12)} · TCS 介入 ${flag(9)}`,
    '开口　' + openings.join(' · '), '轮胎　' + tyres.join(' · '),
    '故障　' + faults.map((name,i) => name + ' ' + fault(i)).join(' · ')
  ].join('\n');
  el('extra-state').textContent = (s.extraOnline ? `扩展模组 ${s.extraKind} 已连接` : (s.extraAge >= 0 && s.extraAge < 1000 ? '扩展已接收，等待基础流' : '扩展模组未连接')) +
    ` · 自动警告 ${s.gameWarningNames.join('、') || '无'}`;
  el('ed-state').textContent = 'ED 目标 ' + (s.edActive ? '开启' : '关闭');
}
const dirty = new Set();
for (const form of document.forms) form.addEventListener('input', () => dirty.add(form.id));
let initialized = false;
function syncForms(s, reload, revision) {
  for (const [id, values] of [['settings',s.settings],['manual',s.manualValues],['fuel-curve',s.fuelCalibration],
                              ['options',s.options],['language',{language:s.language}]]) {
    if (id==='manual' || !values || dirty.has(id) || (initialized && reload !== id)) continue;
    for (const [name,value] of Object.entries(values)) {
      const field = el(id).elements.namedItem(name);
      if (!field) continue;
      if (field.type === 'checkbox') field.checked = Boolean(value);
      else field.value = value;
    }
    if (id === 'settings') syncKeepAlive(values.keepAlive);
    if (id === 'options') {
      el(id).hidden = false;
      faultBoxes.forEach((b,i) => b.checked = !!(values.faultMask & (1 << i)));
    }
  }
  for (const [field,key] of [['speed','speedMax'],['rpm','rpmMax'],['oil','oilMax']])
    manualForm.elements.namedItem(field).max = s.settings[key];
  syncMix(s,s.age>=0 && s.age<2000,revision);
  for (const slider of gaugeSliders) {
    const number = manualForm.elements.namedItem(slider.dataset.gauge);
    if (!initialized && !dirty.has('manual'))
      number.value = Math.min(Number(number.max),Math.max(Number(number.min),Number(number.value)));
    slider.min = number.min;
    slider.max = number.max;
    slider.value = number.value;
    paintSlider(slider);
  }
  initialized = true;
}
function paintReadings(data, revision) {
    const s = {...data};
    // Preserve local edits until the write and older GETs settle.
    if (manualPending || manualInFlight || revision !== mixRevision) {
      const mask = fullControl ? 63 : selectedMask;
      const cfg = s.settings;
      const value = key => Number(manualForm.elements.namedItem(key).value);
      if (mask & 1) s.speed = Math.min(cfg.speedMax,Math.trunc(value('speed')*(cfg.speedGain ?? 100)/100));
      if (mask & 2) s.rpm = Math.min(cfg.rpmMax,Math.trunc(value('rpm')*(cfg.rpmGain ?? 100)/100));
      if (mask & 4) s.oil = Math.max(-40,Math.min(cfg.oilMax,value('oil')+(cfg.oilOffset ?? 0)));
      if (mask & 8) {
        const empty = cfg.fuelEmpty ?? 0;
        s.fuel = empty + Math.trunc(value('fuel')*((cfg.fuelFull ?? 100)-empty)/100);
      }
      if (mask & 16) {
        s.gear = value('gear');
        s.displayGearNumber = value('gearNumber');
      }
    }
    el('speed-value').textContent = Math.round(s.speed);
    el('rpm-value').textContent = Math.round(s.rpm);
    el('oil').textContent = `${s.oil} °C`;
    el('fuel').textContent = `${s.fuel}%`;
    const gear = gears[s.gear];
    el('gear').textContent = gear ? gear + ('DS'.includes(gear) && s.displayGearNumber ? s.displayGearNumber : '') : '—';
    root.style.setProperty('--moving',s.speed>0?'running':'paused');
    const road = document.querySelector('.dash').getAnimations()[0];
    if(road && s.speed>0) road.updatePlaybackRate(Math.max(.33,Math.min(2.4,s.speed/90)));
    dial('speed-dial',s.speed,s.settings.speedMax);
    dial('rpm-dial',s.rpm,s.settings.rpmMax);
}

let statusSerial = 0;
async function status(reload) {
  const id = ++statusSerial, revision = mixRevision;
  try {
    const start = performance.now();
    const response = await fetch('/api/bench/status', {cache:'no-store', signal:AbortSignal.timeout(4600)});
    if (!response.ok) throw Error();
    const data = await response.arrayBuffer();
    const s = JSON.parse(new TextDecoder().decode(data));
    if (id !== statusSerial) return;
    const live = s.age >= 0 && s.age < 2000;
    el('instrument-ip').textContent = s.ip || '—';
    el('telemetry').textContent = live ? 'ESP32 在线 · BeamNG 已连接' : 'ESP32 在线 · 等待 BeamNG';
    el('telemetry').dataset.state = 'on';
    diagnostics(s, data.byteLength, Math.round(performance.now() - start));
    paintReadings(s, revision);
    el('brightness').textContent = s.brightness == null ? '—' : s.brightness + '%';
    el('drive-mode').textContent = driveModeNames[s.driveMode] || '隐藏';
    el('source').textContent = sources[s.driveModeSource] || (s.driveModeManual ? '手动' : s.driveModeGame ? '游戏' : '—');
    el('ignition').textContent = ignitions[s.ignitionState] || '—';
    theme(s.driveMode);
    const owner = ownerNames[s.owner] || (s.mode !== 'idle' ? modeNames[s.mode] : s.manual ? '手动控制' : live ? '游戏联动' : '待机');
    el('mode').textContent = (s.appliedMix ? '混合联动' : owner) + (s.manualLocked ? ' · 已锁定' : '') +
      (s.lamps.some(l => l.override) ? ' · 灯光覆盖' : '');
    el('mode').dataset.lock = String(!!s.manualLocked);
    const turnName = ['关闭', '← 左转', '右转 →', '← 双闪 →'];
    el('turn-quiet-state').textContent = s.turnTrial ? `正在试发左转 ${s.turnTrial === 1 ? 'A' : 'B'}`
      : `${s.quietTurn ? '实体转向已静音' : '实体转向正常'} · 转向请求 ${turnName[s.turnRequest]} · 输出目标 ${turnName[s.turnOutput]}`;
    el('peaks').textContent = `单趟峰值　${s.peakSpeed} km/h · ${s.peakRpm} rpm · ${s.peakOil} °C`;
    el('units').textContent = s.metric === 'pending' ? '单位设置尚未获 CAN 确认' : '单位报文已获 CAN 确认';
    el('shift').hidden = !s.shiftCue;
    el('cruise').hidden = !s.cruiseCue;
    lampDeviceStatus = s;
    loadLampCases(s.lamps || [], s.startStopLampId);
    showLamps(s.lamps || []);
    loadLampConfig(s);
    updateLampTest();
    syncForms(s, reload, revision);
    if (live && playback) stopMusic('游戏已恢复，演出结束');
    document.body.dataset.stale = 'false';
    return true;
  } catch (error) {
    if (id !== statusSerial) return;
    document.body.dataset.stale = 'true';
    el('instrument-ip').textContent = '—';
    el('mode').textContent = '读数已过期';
    el('telemetry').textContent = 'ESP32 无响应 · 读数已过期';
    el('telemetry').dataset.state = 'error';
    el('can').textContent = 'CAN 状态未知';
    el('can').dataset.state = 'off';
  }
}
