"""Verify the local release against the pinned project and pre-development backup."""
from pathlib import Path
import gzip
import hashlib
import subprocess
import sys
import tempfile
from zipfile import ZipFile

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
OLD = ROOT / "backup/2026-12-14-before-AG"
sys.path.insert(0, str(ROOT/"firmware-extension"))
import prepare


def verify_files():
    files = (OLD/"SHA256.local").read_text(encoding="utf8").splitlines()
    for row in files:
        expected, path = row.split("  ", 1)
        assert hashlib.sha256((OLD/path).read_bytes()).hexdigest() == expected, path
        if path.endswith("分享包.zip"):
            assert hashlib.sha256((ROOT/path).read_bytes()).hexdigest() == expected
    print("PASS: stable backup verified,", len(files), "files. Share unchanged.")
    for name in ["firmware", "firmware-diagnostic", "firmware-daily"]:
        folder = ROOT/name
        sums = (folder/"SHA256SUMS.txt").read_text().splitlines()
        assert len(sums) == 4
        for row in sums:
            expected, path = row.split("  ", 1)
            assert hashlib.sha256((folder/path).read_bytes()).hexdigest() == expected
        app = (folder/"CarCluster.ino.bin").read_bytes()
        assert len(app) < 1966080 * .8
        assert hashlib.sha256((folder/"CarCluster.ino.elf").read_bytes()).digest() == app[176:208]
        assert app == (folder/"CarCluster.ino.merged.bin").read_bytes()[65536:65536+len(app)]
        assert (OLD/"firmware-daily/CarCluster.ino.partitions.bin").read_bytes() == (folder/"CarCluster.ino.partitions.bin").read_bytes()
        print("PASS:", name, len(app), "bytes; ELF", app[176:208].hex(), "SHA256", hashlib.sha256(app).hexdigest())
    page = prepare.render_bench_page(ROOT/"firmware-extension/web").encode()
    compressed = gzip.compress(page, mtime=0)
    assert page in app and compressed in app
    print("PASS: Daily contains actual HTML and gzip,", len(page), len(compressed))
    for path in (ROOT/"firmware-extension").glob("Bench*"):
        if path.name != "BenchPage.h":
            assert path.read_bytes() == (ROOT/".toolchain/build-source-Daily/CarCluster/src/Other"/path.name).read_bytes()
    print("PASS: generated Daily source matches maintenance files")


def cross_pair(build):
    # New CCE3 ZIP against the exact old parser and old ZIP against the new parser.
    for sender, receiver in [(ROOT, OLD), (OLD, ROOT)]:
        lua = LuaRuntime(encoding=None)
        with ZipFile(sender/"beamng-mod/carcluster_9291408.zip") as archive:
            for name in archive.namelist():
                path = build/name
                path.parent.mkdir(exist_ok=True, parents=True)
                path.write_bytes(archive.read(name))
        lua.globals().package.path = (build/"lua/vehicle/?.lua").as_posix().encode() + b";" + lua.globals().package.path
        data = lua.execute(b"""
            function log() end
            electrics = {values={gear='D4', ignitionLevel=2, engineRunning=true, lowbeam=1}}
            local mod = require('protocols/carcluster_9291408')
            local ffi = require('ffi')
            ffi.cdef("typedef struct {" .. mod.getStructDefinition() .. "} Frame;")
            local data = ffi.new("Frame")
            mod.fillStruct(data)
            return ffi.string(data, ffi.sizeof(data))
        """)
        assert len(data) == 20
        test = build/"cross.cpp"
        test.write_text('#include "BenchProtocol.h"\nconstexpr uint8_t data[]={' + ','.join(map(str,data)) + '};\n'
                        'constexpr auto p=cce::parse(data,sizeof data);\n'
                        "static_assert(p.kind==cce::Kind::Cce3 && p.gear=='D' && p.gearNumber==4 && p.engineRunning==1);\n")
        subprocess.run([sys.executable, "-m", "ziglang", "c++", "-std=c++17", "-c", "-o", str(build/"cross.obj"),
                        "-I", str(receiver/"firmware-extension"), str(test)], check=True)
        print("PASS:", sender.name, "LuaJIT ZIP ->", receiver.name, "C++ parser")


if __name__ == "__main__":
    verify_files()
    with tempfile.TemporaryDirectory() as build:
        cross_pair(Path(build))
