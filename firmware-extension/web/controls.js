const el = id => document.getElementById(id);
const manualForm = el('manual');
let manualPending;
let manualInFlight;
let manualTimer;
let lastManualSend = 0;

const mixBits={speed:1,rpm:2,oil:4,fuel:8,gear:16,gearNumber:16,driveMode:32};
let selectedMask=0, fullControl=false, mixRevision=0;
function queueManual(all=false) {
  if (!manualForm.reportValidity()) return;
  fullControl = all;
  const params = new URLSearchParams(new FormData(manualForm));
  if (!all) params.set('mask',selectedMask);
  ++mixRevision;
  manualPending = {url:all?'/api/bench/manual':'/api/bench/mix', body:params.toString()};
  showPins();
  if (lampDeviceStatus) paintReadings(lampDeviceStatus, mixRevision);
  scheduleManual();
}
function scheduleManual() {
  if (!manualPending || manualInFlight || manualTimer) return;
  const delay = Math.max(0, 85 - (performance.now() - lastManualSend));
  manualTimer = setTimeout(() => {
    manualTimer = undefined;
    const {url,body} = manualPending;
    manualPending = undefined;
    lastManualSend = performance.now();
    manualInFlight = fetch(url, {method:'POST',
      headers:{'X-CarCluster-Bench':'1','Content-Type':'application/x-www-form-urlencoded'}, body,
      signal:AbortSignal.timeout(4000)
    }).then(async response => {
      if (!response.ok) throw Error(await response.text());
      ++mixRevision;
      dirty.delete('manual');
    }).catch(error => {
      ++mixRevision;
      dirty.delete('manual');
      el('result').textContent = `手动控制失败：${error.message}`;
    })
      .finally(() => { manualInFlight = undefined; scheduleManual(); });
  }, delay);
}
const gaugeSliders = [...manualForm.querySelectorAll('input[data-gauge]')];
const pins=[...manualForm.querySelectorAll('.pin')];
const presets=[...document.querySelectorAll('[data-preset]')];
const modeSelect=manualForm.elements.driveMode;
modeSelect.id='manual-driveMode';
el('mode-label').htmlFor=modeSelect.id;
function showPins(){
  const mask=fullControl?63:selectedMask;
  for(const b of pins){
    const pinned=!!(mask & mixBits[b.dataset.pin]);
    b.setAttribute('aria-pressed',String(pinned));
    b.textContent=pinned?'手动':'游戏';
    b.title=pinned?'恢复此项游戏联动':'固定这一项，其他读数继续联动';
  }
  for(const b of presets){
    b.setAttribute('aria-pressed',String(b.dataset.preset===((mask & 32)?modeSelect.value:'auto')));
  }
}
function syncMix(s,live,revision){
  const busy=manualPending || manualInFlight || manualTimer || revision!==mixRevision;
  if(!busy){
    selectedMask=s.mixMask || 0;
    fullControl=!!s.manualLocked;
    for(const [key,bit] of Object.entries(mixBits)){
      const input=manualForm.elements.namedItem(key);
      if(input===document.activeElement && input.type==='number') continue;
      const value=fullControl || (selectedMask & bit) || !live ? s.manualValues[key] :
        key==='gearNumber'?s.displayGearNumber:
        bit<16 && s.owner==='game' ? (s.gameValues?.[key] ?? s[key]) : s[key];
      if(value==null) continue;
      const n=Math.round(Number(value));
      if(input.type==='number'){
        input.value=String(Math.max(Number(input.min),Math.min(Number(input.max),n)));
      } else if([...input.options].some(o=>Number(o.value)===n)) input.value=String(n);
    }
    showPins();
  }
  const count=pins.filter(b=>b.getAttribute('aria-pressed')==='true').length;
  el('mix-summary').textContent=fullControl?'全手动':count?'手动 '+count+' / 6':'全游戏联动';
  el('input-state').textContent=fullControl?'点击手动标签，单项恢复游戏':
    count && !s.appliedMix && !busy?'等待游戏或点火恢复':count?'点击手动标签，单项恢复游戏':'修改读数，只接管这一项';
}
function adjust(key){
  if(!fullControl) selectedMask |= mixBits[key];
  queueManual(fullControl);
}
for (const b of pins) b.addEventListener('click',()=>{
  selectedMask=(fullControl?63:selectedMask)^mixBits[b.dataset.pin];
  queueManual();
});
for(const b of presets) b.addEventListener('click',()=>{
  if(b.dataset.preset==='auto'){
    selectedMask=(fullControl?63:selectedMask)&~32;
    queueManual();
  } else {
    modeSelect.value=b.dataset.preset;
    adjust('driveMode');
  }
});
for (const key of ['gear','gearNumber','driveMode'])
  manualForm.elements[key].addEventListener('change',()=>adjust(key));
for (const slider of gaugeSliders) {
  const key=slider.dataset.gauge, number=manualForm.elements.namedItem(key);
  slider.addEventListener('input',()=>{number.value=slider.value;adjust(key)});
  number.addEventListener('input',()=>{if(number.value!=='')slider.value=number.value});
  number.addEventListener('change',()=>adjust(key));
}
const modeNames = { idle:'实时显示', sweep:'扫表', tree:'灯光秀', calibrate:'三点校表', replay:'回放', drive:'模拟驾驶', music:'音乐跳针', selftest:'点火自检' };
const driveModeNames = { 1:'Traction', 2:'Comfort', 4:'Sport', 5:'Sport+', 6:'DSC off', 7:'Eco Pro' };

// Each mode has its own contour drawing in the same perspective.
const contours=[
  'M65 94 Q110 46 117 50T235 4',
  'M45 96 Q77 19 125 51T235 6',
  'M60 105 L133 55 178 52 239 -8',
  'M82 112 L165 32 185 31 229 -12',
  'M76 95 C90 8 166 89 233 -14'
];
presets.forEach((button,i)=>{
  const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
  svg.setAttribute('viewBox','0 0 220 95');
  svg.setAttribute('preserveAspectRatio','none');
  svg.setAttribute('aria-hidden','true');
  for(let j=-12;j<22;j++){
    const path=document.createElementNS(svg.namespaceURI,'path');
    path.setAttribute('d',contours[i]);
    path.setAttribute('fill','none');
    path.setAttribute('stroke','currentColor');
    path.setAttribute('stroke-width',j===0?2:.85);
    path.setAttribute('opacity',Math.max(.04,.92/(1+Math.abs(j)*.36)));
    path.setAttribute('transform','translate('+(j*1.4)+' '+(j*2.6)+') rotate('+(j*1.4)+' 160 46)');
    svg.append(path);
  }
  button.append(svg);
});
function highlightPanel(){
  const links=[...document.querySelectorAll('nav a')];
  const selected=links.find(a=>a.hash===location.hash)||links[0];
  for(const a of links) a.classList.toggle('selected',a===selected);
}
addEventListener('hashchange',highlightPanel);
highlightPanel();
manualForm.addEventListener('keydown',event=>{
  if(event.key==='Enter' && event.target.type==='number'){
    event.preventDefault();
    event.target.blur();
  }
});
