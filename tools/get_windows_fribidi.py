#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fetch MSYS2's FriBiDi for Pillow's Windows text layout (project-local)."""
import hashlib
import io
from pathlib import Path
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
URL = 'https://repo.msys2.org/mingw/mingw64/mingw-w64-x86_64-fribidi-1.0.16-1-any.pkg.tar.zst'
out = ROOT / '.tools/raqm'
out.mkdir(parents=True, exist_ok=True)
data = urllib.request.urlopen(URL).read()
digest = hashlib.sha256(data).hexdigest()
if digest != '82d4f9e431082d2ac2fa7b9eddd73aa0c073bf8ae66b7d137195797ec543dffa':
    raise SystemExit('Unexpected FriBiDi package SHA256: ' + digest)
with tarfile.open(fileobj=io.BytesIO(data), mode='r:zst') as archive:
    for member in archive.getmembers():
        if member.isfile() and (member.name.endswith('libfribidi-0.dll') or '/licenses/' in member.name):
            (out / Path(member.name).name).write_bytes(archive.extractfile(member).read())
print('FriBiDi ready:', out)
