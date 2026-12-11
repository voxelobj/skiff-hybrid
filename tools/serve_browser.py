#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Serve only the compiled browser build on loopback; never exposes source or tools."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import webbrowser

ROOT = Path(__file__).resolve().parents[1]


class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Permissions-Policy', 'midi=(), usb=(), serial=()')
        super().end_headers()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--port', type=int, default=8790)
    parser.add_argument('--no-open', action='store_true')
    args = parser.parse_args()
    if not (ROOT / 'build/emu/felucca.wasm').is_file():
        raise SystemExit('Build first: python tools/build_browser.py (see BROWSER.md)')
    handler = partial(Handler, directory=str(ROOT / 'build'))
    server = ThreadingHTTPServer(('127.0.0.1', args.port), handler)
    url = f'http://127.0.0.1:{server.server_port}/emu/'
    print(f'FM1 Hybrid Lab: {url}\nCtrl+C to stop.', flush=True)
    if not args.no_open:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == '__main__':
    main()
