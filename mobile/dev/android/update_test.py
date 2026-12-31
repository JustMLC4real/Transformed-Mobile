"""Plays GitHub's page of releases on this computer, to try the app's updating in the emulator, which sees this computer as
10.0.2.2. Nobody else can reach it.

Before it, with SASRT_UPDATES=http://10.0.2.2:8123/latest in the environment, and to try the known problems also
SASRT_KNOWN=http://10.0.2.2:8123/known:
    python scripts/android/build_apk.py install                        the version that is there
    SASRT_VERSION=1.1 python scripts/android/build_apk.py              the new one; copy build/apk/sasrt.apk to build/update/

usage: python dev/android/update_test.py <version> [bad]     (bad: the page tells a wrong checksum)
"""
import hashlib
import http.server
import json
import pathlib
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
APK = PORT / 'build/update/sasrt.apk'
PORT_NUMBER = 8123
FROM_THE_EMULATOR = f'http://10.0.2.2:{PORT_NUMBER}'
NEWS = '''**Unofficial Android version.** You need your own copy of the game.

## What is new
The DLC that comes with the PC version now works:

- Outrun Bay, under Bonus Tracks in Single Race
- Metal Sonic
- Ryo Hazuki

And one enhancement that the PC version does not have: five sailing boats on Outrun Bay no longer jump into sight.

Install it over the version you have: your game files, settings and saves stay.
'''


def release_page(version, checksum, size):
    return {
        'tag_name': f'v{version}',
        'body': NEWS.replace('\n', '\r\n'),  # as GitHub gives it
        'assets': [
            {'name': 'source.zip', 'size': 3, 'browser_download_url': f'{FROM_THE_EMULATOR}/none'},
            {'name': 'sasrt.apk', 'size': size, 'digest': f'sha256:{checksum}',
             'browser_download_url': f'{FROM_THE_EMULATOR}/sasrt.apk'},
        ],
    }


def main():
    version, *options = sys.argv[1:] or sys.exit(__doc__)
    apk = APK.read_bytes()
    checksum = '0' * 64 if 'bad' in options else hashlib.sha256(apk).hexdigest()
    pages = {'/latest': json.dumps(release_page(version, checksum, len(apk))).encode(), '/sasrt.apk': apk,
             '/known': (PORT / 'known_problems.json').read_bytes()}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            answer = pages.get(self.path)
            self.send_response(404 if answer is None else 200)
            self.send_header('Content-Length', str(len(answer or b'')))
            self.end_headers()
            self.wfile.write(answer or b'')

    http.server.ThreadingHTTPServer(('127.0.0.1', PORT_NUMBER), Handler).serve_forever()


if __name__ == '__main__':
    main()
