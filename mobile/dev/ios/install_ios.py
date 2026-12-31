"""Puts the app as it was last built on the iPhone or iPad on the cable. What is in the app there stays.

usage: python3 dev/ios/install_ios.py <the device's number>     (Xcode shows it: Window, Devices and Simulators, Identifier)
Made first: scripts/ios/xcode_project.py, with a team chosen in it, and ios_device.c.
"""
import pathlib
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
PROJECT = PORT / 'build_ios/xcode'
APP = PROJECT / 'dd/Build/Products/Debug-iphoneos/TransformedMobile.app'


def run(*command, **options):
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, errors='replace', **options)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    packed = run(sys.executable, '-B', PORT / 'scripts/ios/build_app_ios.py')
    if packed.returncode:
        sys.exit(packed.stderr)
    signed = run('xcodebuild', '-project', 'TransformedMobile.xcodeproj', '-scheme', 'TransformedMobile', '-derivedDataPath', 'dd',
                 '-destination', f'id={sys.argv[1]}', '-destination-timeout', '40', '-allowProvisioningUpdates', 'build', cwd=PROJECT)
    if signed.returncode:
        sys.exit('\n'.join(line for line in signed.stdout.splitlines() if 'error' in line) or signed.stderr[-2000:])
    result = run(PORT / 'build_ios/ios_device', 'install', APP)
    print((result.stderr or result.stdout.splitlines()[-1]).strip())
    sys.exit(result.returncode)


if __name__ == '__main__':
    main()
