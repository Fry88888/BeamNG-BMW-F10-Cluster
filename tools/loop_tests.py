"""Compile the Daily loop, JSON status and generated BMW driver on a fake bench."""
from pathlib import Path
import os
import io
import threading
import time
import urllib.error
import datetime
import json
from copy import deepcopy
from unittest.mock import patch

import bench_profile as profile
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'firmware-extension'))
import prepare


def check_profiles(status):
    stored = deepcopy(status)
    def transport(address, endpoint, data=None, as_json=False):
        if endpoint == 'status':
            return json.dumps(stored)
        assert endpoint in ('options', 'settings') and not as_json
        stored[endpoint] = data

    with patch.object(profile, 'request', transport):
        new = profile.read_profile(None)
        assert len(new['lampConfig']['targets']) == 17
        assert new['options']['autoShift'] == 1
        assert profile.normalize(json.loads(json.dumps(new))) == new
        old = deepcopy(new)
        del old['options']
        old['settings']['day'] = 73
        profile.apply_profile(None, old)
        assert profile.read_profile(None)['options'] == new['options']
        new['options']['followLights'] = 0
        profile.apply_profile(None, new)
        assert profile.read_profile(None) == new
        del stored['options']
        profile.apply_profile(None, new)
        assert 'options' not in stored
        for section, name, value in [('options', 'faultMask', 128), ('options', 'legacyWarnings', -1),
                                     ('fuelCalibration', 'rightHalf', 10000), ('settings', 'gaugePeriod', 19)]:
            bad = deepcopy(new)
            bad[section][name] = value
            try:
                profile.normalize(bad)
            except ValueError:
                continue
            raise AssertionError(f'invalid profile accepted: {name}')
    print('PASS: portable v1 profiles, options, downgrade and negative cases')


def gauges(path):
    rows = []
    log = ROOT / 'logs/beamng-outgauge-drive.jsonl'
    for line in log.read_text(encoding='utf-8-sig').splitlines():
        data = json.loads(line)
        when = datetime.datetime.fromisoformat(data['time'])
        if not rows:
            first = when
        t = round((when-first).total_seconds()*1000)
        gear = str(data['gear'])
        number = int(gear)+1 if gear.isdigit() else {'R': 0, 'N': 1}.get(gear, 11)
        rows.append((t, data['speed'], data['rpm'], number))
    print(f'Replaying {len(rows)} recorded points and synthetic boundaries')
    tail = rows[-1][0]+500
    # Supplement sparse observations with acceleration, shifts, blip, cut, coast and reverse.
    for i, (speed, rpm, gear) in enumerate([(0, 800, 2), (6, 1100, 2), (12, 1450, 2),
            (45, 6300, 2), (46, 3800, 3), (43, 5600, 2), (60, 8100, 2),
            (59, 0, 2), (15, 0, 1), (0, 780, 1), (5, 1120, 0), (8, 1300, 0)]):
        rows.append((tail+i*100, speed, rpm, gear))
    path.write_text(''.join('%d %f %f %d\n' % point for point in rows))


def run_smoke(exe):
    import smoke_test
    with subprocess.Popen([str(exe), '--smoke'], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding='utf8') as process:
        start = time.monotonic()
        mutex = threading.Lock()

        def ask(path, data):
            with mutex:
                ms = 100 + int(1000 * (time.monotonic()-start))
                print(ms, path, data, file=process.stdin, flush=True)
                reply = process.stdout.readline().strip()
            if reply == 'INVALID':
                raise urllib.error.HTTPError(path, 400, 'invalid', {}, None)
            assert reply, path
            return reply.encode('utf8')

        class Transport:
            def __enter__(self):
                return self

            def __exit__(self, *exc):
                pass

            def sendto(self, data, destination):
                assert destination == ('fake', 1102)
                ask('udp', data.hex())

            def open(self, request, timeout):
                path = request.selector
                if path == '/bench':
                    payload = prepare.render_bench_page(ROOT/'firmware-extension/web').encode()
                elif path == '/':
                    payload = '<a href="/bench">扩展控制台</a>'.encode()
                else:
                    data = (request.data or b'-').decode().replace(' ', '')
                    payload = ask(path.split('/')[-1], data)
                response = io.BytesIO(payload)
                response.headers = {}
                return response

        try:
            with patch.object(smoke_test.urllib.request, 'build_opener', return_value=Transport()), \
                 patch.object(smoke_test.socket, 'socket', return_value=Transport()):
                smoke_test.test('fake', True)
        finally:
            process.stdin.close()
    assert process.returncode == 0
    print('PASS: smoke_test.py --simulate through host command pipe, no device access')


def run():
    with tempfile.TemporaryDirectory(prefix="daily-loop-") as directory:
        build = Path(directory)
        sketch = build / "CarCluster"
        shutil.copytree(ROOT / "CarCluster/CarCluster", sketch)
        prepare.prepare(sketch)
        src = sketch / "src"
        driver = src / "Clusters/BMW_F"
        (build / 'Arduino.h').write_text('#include <stdint.h>\n')
        (src / "Libs/MCP_CAN/mcp_can.h").write_text('// Fake selected by host test\n')
        source = (src / 'Other/BenchFeatures.cpp').read_text(encoding='utf8')
        # Exclude board/network setup and HTTP transport. Keep the actual command
        # handlers, NVS restore, UDP parser, status serializer and entire loop.
        def omit(start, end):
            nonlocal source
            i = source.index(start)
            source = source[:i] + source[source.index(end, i):]
        omit('#include "mongoose/', 'namespace {')
        omit('WiFiManager wifiManager;', 'bool validFuel(')
        omit('void route(', '}  // namespace')
        omit('void benchRegisterRoutes()', 'void benchManualOverride()')
        (src / 'Other/Loop.inc').write_text(source, encoding='utf8')
        exe = build / ('loop.exe' if os.name == 'nt' else 'loop')
        subprocess.run([sys.executable, '-m', 'ziglang', 'c++', '-std=c++17', '-Wall', '-Wno-c++11-narrowing',
                        '-Wno-unused-function', '-Wno-unused-variable', '-I', str(build), '-I', str(src),
                        str(ROOT/'tools/loop_tests.cpp'), str(driver/'CRC8.cpp'), '-o', str(exe)], check=True)
        status, recording = build/'status.json', build/'recording.txt'
        gauges(recording)
        trace = ROOT/'logs/ag-gauges.csv'
        subprocess.run([str(exe), str(status), str(recording), str(trace)], check=True)
        check_profiles(json.loads(status.read_text(encoding='utf8')))
        if '--smoke' in sys.argv:
            run_smoke(exe)


if __name__ == '__main__':
    run()
