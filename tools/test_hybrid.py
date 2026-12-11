#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Host checks of the actual firmware recorder and composite USB descriptors.
No hardware, microphone, MIDI port or updater is opened by this script.
Run tools/build_browser.py first; pass --native to check the compiled package too.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--native', type=Path)
    args = parser.parse_args()
    os.chdir(ROOT)
    os.environ['PYTHONUTF8'] = '1'
    node = shutil.which('node')
    if not node: raise SystemExit('Node.js required')
    for script in ('emu_test.mjs', 'sampler_test.mjs', 'record_test.mjs'):
        subprocess.run([node, str(ROOT / 'web/emu' / script)], check=True)
    local = ROOT / '.tools/emsdk/upstream/emscripten/emcc.py'
    cc = [sys.executable, str(local)] if local.exists() else [shutil.which('emcc') or 'emcc']
    out = ROOT / 'build/qa'
    out.mkdir(parents=True, exist_ok=True)
    for console in (0, 1):
        target = out / f'usb_sample_{console}.mjs'
        subprocess.run([*cc, '-O2', '-DHALF_FRAMES=128', f'-DT_CDC={console}',
            '-sENVIRONMENT=node', '-sWASM_ASYNC_COMPILATION=0', '-sFILESYSTEM=0',
            'tests/usb_sample_test.c', '-o', str(target)], check=True)
        subprocess.run([node, '--input-type=module', '-e',
            f'const {{default:run}}=await import({target.as_uri()!r}); await run();'], check=True)
    if args.native:
        sys.path.insert(0, str(ROOT / 'tools'))
        import fm1_install
        package = args.native / 'felucca.fwsc'
        product, image = fm1_install.load_package(str(package), False)
        assert product == 'FM-1_700'
        assert fm1_install.PORT_RE.search('FM-1 Hybrid')
        assert fm1_install.LOADER_MARK in image
        subprocess.run([sys.executable, 'tests/target_budget.py', str(args.native / 'felucca.dis')], check=True)
        print(f'native package: {product}, {len(image)} logical bytes, SHA256 {hashlib.sha256(package.read_bytes()).hexdigest()}')
    print('Hybrid host checks passed. Physical USB enumeration and sampling still require an FM-1.')


if __name__ == '__main__':
    main()
