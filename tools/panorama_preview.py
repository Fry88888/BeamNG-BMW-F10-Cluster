"""Build a standalone, offline preview with no connection to an ESP32."""
import json
from bench_browser_tests import ROOT, fixture, render_bench_page
from playwright.sync_api import sync_playwright

def build():
    page = render_bench_page(ROOT / 'firmware-extension/web')
    state = fixture()
    state.update(owner='game',driveModeSource='game',manualLocked=False,mixMask=0,appliedMix=0)
    script = """
const preview = STATE;
const startTime=performance.now();
function model(){
  const t=(performance.now()-startTime)/1000;
  const game=preview.gameValues;
  game.speed=Math.round(120+34*Math.sin(t*.36));
  game.rpm=Math.round(4100+1000*Math.sin(t*.36));
  const mask=preview.manualLocked?63:preview.mixMask;
  for(const [key,bit] of Object.entries(mixBits)){
    const value=(mask & bit)?preview.manualValues[key]:game[key];
    preview[key]=value;
  }
  preview.driveModeSource=(mask & 32)?'manual':'game';
  preview.displayGearNumber=[14,15].includes(preview.gear)?preview.gearNumber:0;
  preview.peakSpeed=Math.max(preview.speed,preview.peakSpeed);
  preview.peakRpm=Math.max(preview.rpm,preview.peakRpm);
}
const fetch = async (path,opts={}) => {
  if(path === '/api/bench/gauges'){model();return Response.json(['speed','rpm','oil','fuel','gear','displayGearNumber'].map(k=>preview[k]))}
  if(path === '/api/bench/status'){model();return Response.json(preview)}
  const params=new URLSearchParams(opts.body);
  if(path==='/api/bench/action' && params.get('action')==='live'){
    Object.assign(preview,{mixMask:0,appliedMix:0,manualLocked:false,owner:'game'});
    return new Response('OK');
  }
  if(!['/api/bench/manual','/api/bench/mix'].includes(path)) return new Response('',{status:403});
  const input = Object.fromEntries([...params].map(([k,v])=>[k,Number(v)]));
  const full=path.endsWith('/manual');
  const mask=full?0:input.mask;
  Object.assign(preview,{manualValues:input,mixMask:mask,appliedMix:mask,manualLocked:full,owner:full?'manual':'game'});
  return new Response('OK');
};
""".replace('STATE',json.dumps(state))
    page = page.replace("'use strict';","'use strict';"+script,1)
    page = page.replace('carcluster-theme-9291408-v1','panorama-offline-theme-v1')
    page = page.replace('ESP32 在线 · BeamNG 已连接','离线预览 · 模拟数据')
    page = page.replace('</head>',"""<style>
nav,.status>*:not(#telemetry),main>#modes~*,.cluster-footer button,button.stop {display:none!important}
main {grid-column:1/-1}
body {padding-top:1vh}
header {margin-bottom:1vh}
</style></head>""")
    page = page.replace('<head>',"""<head><meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; connect-src 'none'; form-action 'none'">""")
    path = ROOT / 'Panorama-preview.html'
    path.write_text(page, encoding='utf8')
    return path

if __name__ == '__main__':
    with sync_playwright() as pw:
        browser = pw.chromium.launch()
        page = browser.new_page(viewport={'width':1366,'height':768})
        page.set_default_timeout(6000)
        errors = []
        page.on('pageerror',lambda e:errors.append(str(e)))
        page.goto(build().as_uri())
        page.wait_for_selector('body[data-stale=false]')
        page.click('[data-preset="7"]')
        page.wait_for_selector('html[data-drive="7"]')
        page.wait_for_selector('#mode:text("混合联动")')
        first=page.inner_text('#speed-value')
        page.wait_for_timeout(1500)
        assert page.inner_text('#speed-value') != first
        assert page.inner_text('#drive-mode').lower()=='eco pro'
        page.screenshot(path=ROOT/'logs/mix/eco-preview.png')
        page.select_option('#manual [name=driveMode]','5')
        page.wait_for_selector('html[data-drive="5"]')
        page.fill('#manual [name=speed]','87')
        page.locator('#manual [name=speed]').blur()
        page.locator('#speed-value',has_text='87').wait_for()
        page.click('[data-preset="auto"]')
        page.wait_for_selector('html[data-drive="2"]')
        assert page.inner_text('#speed-value')=='87'
        page.click('[data-action="live"]')
        page.wait_for_selector('#mix-summary:text("全游戏联动")')
        assert page.inner_text('#speed-value')!='87'
        assert not errors, errors
        browser.close()
        print('PASS: offline manual speed and Sport+')
