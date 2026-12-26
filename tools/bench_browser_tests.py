"""Exercise the self-contained desktop console in headless Chromium using isolated mock routes."""

import argparse
import io
import math
import struct
import wave
import json
import sys
from pathlib import Path
from urllib.parse import parse_qsl, urlsplit

from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "firmware-extension"))
from prepare import render_bench_page  # noqa: E402


def fixture():
    values = dict(speed=124, rpm=4160, oil=94, fuel=62, gear=14, gearNumber=4, driveMode=2)
    return dict(**values, displayGearNumber=4, manualValues=values.copy(), gameValues=values.copy(),
                settings=dict(speedMax=260, rpmMax=8000, oilMax=170, speedGain=100, rpmGain=100,
                              oilOffset=0, fuelEmpty=0, fuelFull=100, shift=0, day=90, night=50, metric=0,
                              bootSequence=1, dup2c4=0, btnPulse=80, gaugePeriod=40, rpmEncoding=0,
                              edMode=0, openingsGame=0, tyreGlobal=0, autoHoldMode=0, startupQuiet=0,
                              keepAlive=0, speedSmoothing=0, rpmSmoothing=0, tyreIndividual=0),
                options=dict(ignitionLink=0, followLights=0, autoShift=0, cruiseLink=0, legacyWarnings=0, faultMask=0),
                fuelCalibration=dict(empty=9500, half=4500, full=1024, rightEmpty=9500,
                                     rightHalf=4500, rightFull=1024, format=1),
                ip='192.0.2.10', age=45, owner='game', driveModeSource='game', manualLocked=False,
                tec=0, rec=0, flags=0, canTxResult=0, canTxAge=2, fuelOutput=dict(rxAge=135, rx=[]),
                mode='idle', metric='sent', gameWarningNames=[], language=2, extraKind='CCE4',
                ignitionState='running', brightness=78, peakSpeed=167, peakRpm=5260, peakOil=101,
                extraOnline=True, extraAge=22, extraValid=127, extraSeq=22, extraFlags=1, flagsKnown=1,
                openingsKnown=3, openings=1, tyresKnown=1, tyres=0, engineRunning=1, ignitionLevel=2,
                stabilityKnown=1, stability=0, faultsKnown=5, faults=0, quietTurn=True, turnOutput=0,
                turnRequest=2, lampTest=-1, startStopLampId=48, thresholds=[],
                lamps=[dict(id=0, name='小灯', observed='独立指示灯亮'),dict(id=1, name='远光')],
                lampSources=[dict(name='信号 ' + str(i), target=-1) for i in range(17)])


def local_track():
    output = io.BytesIO()
    with wave.open(output, 'wb') as sound:
        sound.setparams((1, 2, 8000, 0, 'NONE', ''))
        data = [round(8192 * math.sin(2 * math.pi * 100 * n / 8000)) for n in range(16000)]
        sound.writeframes(struct.pack('<16000h', *data))
    return {'name':'mono.wav', 'mimeType':'audio/wav', 'buffer':output.getvalue()}


def exercise(browser, size, screenshots, full_song):
    width, height = size
    page = browser.new_page(viewport=dict(width=width, height=height), service_workers="block")
    page.set_default_timeout(6000)
    errors = []
    page.on('pageerror', lambda error: errors.append(str(error)))
    page_src = render_bench_page(ROOT / 'firmware-extension/web')
    posts = []
    state = fixture()
    session = 0
    offline = False

    def mock(route):
        nonlocal session
        req = route.request
        url = urlsplit(req.url)
        assert url.hostname == 'bench.invalid', req.url
        if url.path == '/bench':
            return route.fulfill(content_type='text/html; charset=utf-8', body=page_src)
        if url.path == '/favicon.ico':
            return route.fulfill(status=204)
        if url.path == '/api/bench/gauges':
            return route.fulfill(status=503) if offline else route.fulfill(json=[state.get(k,0) for k in ('speed','rpm','oil','fuel','gear','displayGearNumber')])
        if url.path == '/api/bench/status':
            return route.fulfill(status=503) if offline else route.fulfill(json=state)
        assert req.method == 'POST' and req.headers['x-carcluster-bench'] == '1'
        cmd = url.path.split('/')[-1]
        body = json.loads(req.post_data) if cmd == 'lamp-config' else dict(parse_qsl(req.post_data))
        posts.append((cmd, body))
        if cmd == 'manual':
            state.update(owner='manual', manualLocked=True, driveMode=int(body['driveMode']),mixMask=0,appliedMix=0)
        if cmd == 'mix':
            mask=int(body['mask'])
            state.update(owner='game',manualLocked=False,mixMask=mask,appliedMix=mask,
                         manualValues={k:int(v) for k,v in body.items() if k!='mask'},
                         driveMode=int(body['driveMode']) if mask & 32 else state['gameValues']['driveMode'])
        if cmd == 'action' and body.get('action') == 'live':
            state.update(owner='game', manualLocked=False, driveMode=4,mixMask=0,appliedMix=0)
        if cmd == 'show' and body['action'] == 'start':
            session += 1
            return route.fulfill(json={'session':session})
        if cmd in ('options','settings','fuel-calibration'):
            state['fuelCalibration' if cmd == 'fuel-calibration' else cmd].update({k:int(v) for k,v in body.items()})
        return route.fulfill(body='OK')

    page.route('**/*', mock)
    page.goto('https://bench.invalid/bench')
    page.wait_for_selector('body[data-stale=false]')
    assert page.locator('body').evaluate('(e) => e.scrollWidth <= innerWidth')
    assert page.locator('#demo > .buttons').evaluate('(e) => e.getBoundingClientRect().bottom <= innerHeight')
    assert page.locator('#signals').text_content().find('左后 未知') >= 0
    if screenshots:
        screenshots.mkdir(parents=True, exist_ok=True)
        page.screenshot(animations='disabled',path=screenshots / f'bench-{width}.png')
    page.wait_for_selector('html[data-theme=panorama] #rails .cursor')
    assert page.locator('#rails .cursor').count() == 2
    if screenshots:
        state.update(driveMode=5,speed=186,rpm=6850,peakSpeed=201,peakRpm=7120)
        page.wait_for_selector('html[data-drive="5"]')
        page.screenshot(animations='disabled',path=screenshots / f'sport-{width}.png')
        state.update(driveMode=2,speed=124,rpm=4160)
    assert page.locator('.dash').count() == 1 and page.get_attribute('.dash','d').count('M')==2
    assert page.locator('.sweep-line').evaluate_all('(els)=>els.every(e=>e.getAttribute("stroke")==="url(#beam)")')
    assert page.locator('.dash').evaluate('''async e=>{
      const offset=()=>getComputedStyle(e).strokeDashoffset;
      const a=offset();
      await new Promise(r=>setTimeout(r,150));
      return a!==offset();
    }''')
    page.uncheck('#motion')
    assert page.locator('.dash').evaluate('e=>e.getAnimations().length===0')
    page.check('#motion')
    assert page.locator('#theme').count() == 0
    for value in (2,4,5,7):
        state['driveMode'] = value
        page.wait_for_selector(f'html[data-theme=panorama][data-drive="{value}"]')
    page.uncheck('#motion')
    page.reload()
    page.wait_for_selector('html[data-theme=panorama][data-motion=off] body[data-stale=false]')
    assert not posts
    page.select_option('#manual [name=driveMode]','7')
    page.wait_for_selector('#mode:text("混合联动")')
    assert posts[-1][0]=='mix' and posts[-1][1]['mask']=='32'
    state['speed']=81
    page.wait_for_selector('#speed-value:text("81")')
    assert page.input_value('#manual [name=driveMode]')=='7'
    page.click('[data-pin="fuel"]')
    page.wait_for_timeout(400)
    assert posts[-1][1]['mask']=='40'
    page.click('[data-preset="auto"]')
    page.wait_for_timeout(400)
    assert posts[-1][1]['mask']=='8'
    page.click('[data-preset="7"]')
    page.wait_for_timeout(400)
    assert posts[-1][1]['mask']=='40'
    page.reload()
    page.wait_for_selector('[data-pin="driveMode"][aria-pressed="true"]')
    assert page.get_attribute('[data-pin="fuel"]','aria-pressed')=='true'
    page.click('#manual button[type=submit]')
    page.wait_for_selector('#mode[data-lock=true]')
    assert posts[-1][0] == 'manual' and posts[-1][1]['driveMode'] == '7'
    page.click('[data-action=live]')
    page.wait_for_selector('#mode[data-lock=false]')
    page.click('[href="#settings-panel"]')
    page.fill('[name=day]','83')
    assert not page.is_checked('[name=legacyWarnings]')
    assert '远光 · 实验' in page.locator('#lamps-base').text_content()
    page.check('[name=followLights]')
    page.click('#options summary')
    page.check('#fault-bits input >> nth=1')
    page.click('#options [type=submit]')
    page.wait_for_timeout(950)
    assert posts[-1][0] == 'options' and posts[-1][1]['faultMask'] == '2' and posts[-1][1]['legacyWarnings'] == '0'
    assert page.input_value('[name=day]') == '83'
    page.click('#settings [type=submit]')
    page.wait_for_timeout(150)
    assert state['settings']['day'] == 83
    page.click('#fuel-panel summary')
    page.fill('[name=half]','100')
    page.click('#fuel-curve [type=submit]')
    assert posts[-1][0] == 'settings'
    page.fill('[name=half]','4550')
    page.click('#fuel-curve [type=submit]')
    page.wait_for_timeout(150)
    assert state['fuelCalibration']['half'] == 4550
    page.click('[href="#mapping"]')
    page.click('#add-threshold')
    page.click('#save-lamp-config')
    page.wait_for_selector('#lamp-config-result:text("已保存")')
    assert len(posts[-1][1]['targets']) == 17 and len(posts[-1][1]['rules']) == 1
    page.click('[href="#diagnostics"]')
    page.click('#lamp-test summary')
    page.set_input_files('#lamp-import', ROOT / 'logs/BMW-9291408-01-lamp-tests.json')
    page.wait_for_selector('#lamp-saved:text("已导入")')
    with page.expect_download() as download:
        page.click('#lamp-export')
    assert json.loads(download.value.path().read_text(encoding='utf-8'))['tests'][0]['result'] == '独立指示灯亮'
    offline = True
    page.wait_for_selector('body[data-stale=true]')
    assert '已过期' in page.locator('#mode').text_content()
    state.update(age=3000,extraOnline=False,owner='timeout',tec=2)
    offline = False
    page.wait_for_selector('body[data-stale=false] #can[data-state=error]')
    page.click('[href="#demo"]')
    page.click('#sweep summary')
    page.select_option('#curve','2')
    page.click('#sweep [data-action=sweep]')
    page.wait_for_timeout(150)
    assert posts[-1][1]['curve'] == '2'
    page.click('#reset-sweep')
    assert page.input_value('#curve') == '0'
    page.click('[href="#music"]')
    page.select_option('#music-mode','score')
    for i in range(1,6):
        page.click('#music-play')
        page.wait_for_selector('#music-state:text("往返")')
        page.wait_for_timeout(230)
        if i == 2:
            page.locator('#timeline').press('ArrowRight')
        elif i == 3:
            state.update(age=0)
            page.wait_for_selector('#music-state:text("游戏已恢复")')
            state.update(age=3000)
        else:
            page.click('#music-stop')
        page.wait_for_timeout(180)
        frames = [b for cmd,b in posts if cmd == 'show' and b.get('session') == str(i)]
        assert frames[-1]['action'] == 'stop' and len(frames) >= 2, frames
        assert [int(b['seq']) for b in frames[:-1]] == list(range(1,len(frames)))
    if full_song and width == 1366:
        page.reload()
        page.wait_for_selector('body[data-stale=false]')
        page.select_option('#music-mode','score')
        page.click('#music-play')
        page.wait_for_selector('#music-state:text("曲终")', timeout=48000)
        page.wait_for_timeout(200)
        frames = [b for cmd,b in posts if cmd == 'show' and b.get('session') == str(session)]
        assert frames[-1]['action'] == 'stop'
        times = [int(b['ms']) for b in frames[:-1]]
        assert 35500 < times[-1] <= 36000 and times == sorted(times)
        print(f'PASS full K1, {len(times)} frames through {times[-1]} ms')
    page.select_option('#music-mode','stereo')
    page.set_input_files('#music-file',local_track())
    for mode in ('stereo','mirror','show'):
        page.select_option('#music-mode',mode)
        start = len(posts)
        page.click('#music-play')
        page.wait_for_selector('#music-state:text("往返")')
        page.wait_for_timeout(480)
        page.click('#music-stop')
        page.wait_for_timeout(200)
        assert posts[-1][1]['action'] == 'stop'
        if mode == 'show':
            assert any(int(b.get('speed',0)) > 0 for cmd,b in posts[start:] if cmd == 'show')
        else:
            assert any(int(b['left']) > 0 and b['left'] == b['right'] for cmd,b in posts[start:] if cmd == 'music')
    assert not errors, errors
    page.close()
    print(f'PASS {width}x{height}, {len(posts)} mocked POSTs, {session} sessions')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--screenshots', type=Path)
    parser.add_argument('--full-song',action='store_true')
    args = parser.parse_args()
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        try:
            for resolution in ((1366,768),(1920,1080)):
                exercise(browser,resolution,args.screenshots,args.full_song)
        finally:
            browser.close()

