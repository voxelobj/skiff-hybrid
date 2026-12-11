#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the real SKIFF emulator without the JieLi SDK or a hardware build."""
import os
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys

import build

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--assets-only', action='store_true', help='Refresh the browser UI without rebuilding unchanged C code')
    args = parser.parse_args()
    os.chdir(ROOT)
    os.environ['PYTHONUTF8'] = '1'
    if os.name == 'nt':
        os.environ['PATH'] = str(ROOT / '.tools/raqm') + os.pathsep + os.environ['PATH']
    if args.assets_only and not (ROOT / 'build/emu/felucca.wasm').is_file():
        raise SystemExit('No compiled emulator; run without --assets-only first.')
    if not args.assets_only: build.generate(compact_loops=True)
    local = ROOT / '.tools/emsdk/upstream/emscripten/emcc.py'
    if local.exists():
        cc = [sys.executable, str(local)]
    elif args.assets_only:
        cc = []
    elif shutil.which('emcc'):
        cc = [shutil.which('emcc')]
    else:
        raise SystemExit('Emscripten not found. See BROWSER.md.')
    out = ROOT / 'build/emu'
    (out / 'fonts').mkdir(parents=True, exist_ok=True)
    version = re.search(r'^#define FELUCCA_VERSION "([^"]+)"',
                        (ROOT / 'firmware/src/felucca.c').read_text(encoding='utf-8'), re.M)[1]
    if not args.assets_only: subprocess.run([*cc, '-O2', '-ffp-contract=off', '-std=gnu99', '-w',
                    f'-DFELUCCA_VERSION="{version}"', '-Ibuild/gen', '-Ifirmware/src',
                    '--no-entry', '-sSTANDALONE_WASM', '-sSTACK_SIZE=1048576',
                    '-sINITIAL_MEMORY=33554432', '-sFILESYSTEM=0',
                    '-o', str(out / 'felucca.wasm'), 'web/emu/felucca_web.c'], check=True)
    page = (ROOT / 'web/emu/index.html').read_text(encoding='utf-8')
    (out / 'index.html').write_text(page.replace('@VERSION@', version).replace('@PREVIEW@', ' · Hybrid Lab'), encoding='utf-8')
    for name in ('worklet.js', 'sampler.js', 'sampler-ui.js', 'demo.js', 'locale.js'):
        shutil.copy2(ROOT / 'web/emu' / name, out / name)
    shutil.copy2(ROOT / 'web/panel.js', ROOT / 'build/panel.js')
    for name in ('DotGothic16-subset.woff', 'OFL.txt'):
        shutil.copy2(ROOT / 'web/emu/fonts' / name, out / 'fonts' / name)
    print(f'Browser build ready: {out} ({(out / "felucca.wasm").stat().st_size:,} bytes)')


if __name__ == '__main__':
    main()
