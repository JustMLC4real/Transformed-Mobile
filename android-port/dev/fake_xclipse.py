"""Starts the game on RADV Xclipse, the driver that players can choose on a Samsung phone, on a device without such a chip: the
kernel's side of it is imitated (dev/fake_xclipse.cpp). Nothing is drawn, so the picture tells nothing. It shows that the
driver starts, has what the game needs, and takes its programs.

usage: python dev/fake_xclipse.py <folder> [--race <seconds>] [--with NAME=value ...] [chips, such as 920 540]
  <folder>  an unpacked release of github.com/JimVulkan/radv-xclipse
ANDROID_SERIAL names the device; the emulator will do. build/mesa_amd has what the chip says of itself, out of the same
project: src/amd/common/amdgpu_devices.[ch] in it, amd_family.h in common, and include/drm-uapi/{amdgpu_drm,drm,drm_mode}.h
in drm-uapi. Its util/macros.h only has to say what ARRAY_SIZE is.
"""
import argparse

import bare_game
import makers_driver
from device import BUILD, adb, shell
from fake_adreno import RACE, judge
from common import ANDROID_TARGET, CLANGXX, PORT, run  # (fake_adreno made its folder known)

FOLDER = bare_game.FOLDER
LIBRARY = BUILD / 'libfake_xclipse.so'
MESA = BUILD / 'mesa_amd'
# chip_rev, of which the driver's ac_gpu_info.c tells the phones; 0: as in Mesa's list
CHIPS = {'920': 0, '530': 0x01300100, '940': 0x02600100, '540': 0x02300100, '550': 0x03300100, '950': 0x03600100,
         '960': 0x04600200}
FILES = f'{FOLDER}/kernel'


def build():
    of_mesa = BUILD / 'amdgpu_devices.o'
    for command in ([str(CLANGXX).replace('clang++', 'clang'), '-c', MESA / 'amdgpu_devices.c', '-o', of_mesa],
                    [CLANGXX, '-std=c++20', '-shared', '-Wl,-z,global', '-static-libstdc++', PORT / 'dev/fake_xclipse.cpp',
                     of_mesa, '-o', LIBRARY]):
        built = run(command[0], ANDROID_TARGET, '-O2', '-fPIC', f'-I{MESA}', *command[1:])
        if built.returncode:
            raise SystemExit(built.stderr)


def prepare(package):
    build()
    driver, others = makers_driver.make_ready(package)
    bare_game.prepare(LIBRARY, *others)
    adb('push', driver, f'{FOLDER}/driver.so')
    device = f'{FILES}/sys/bus/platform/drivers/sgpu/22200000.sgpu'
    numbers = f'{FILES}/sys/dev/char/226:'
    shell(f'mkdir -p {FILES}/dev/dri {device}/drm/renderD128 {device}/drm/card0 {numbers}128 {numbers}0 {FILES}/sys/class && '
          f': > {FILES}/dev/dri/renderD128 && : > {FILES}/dev/dri/card0 && ln -sfn {device} {numbers}0/device && '
          f'ln -sfn {device} {numbers}128/device && ln -sfn {device}/drm {FILES}/sys/class/drm && '
          f'ln -sfn /sys/bus/platform {device}/subsystem && '
          f'printf "DRIVER=sgpu\\nOF_NAME=sgpu\\nOF_FULLNAME=/sgpu@22200000\\nOF_COMPATIBLE_0=samsung-sgpu,samsung-sgpu\\n'
          f'OF_COMPATIBLE_N=1\\nMODALIAS=of:Nsgpu\\n" > {device}/uevent')
    return ':'.join(f'{FOLDER}/{path.name}' for path in [LIBRARY, *others])


def environment(chip, before):
    revision = f'FAKE_CHIP={CHIPS[chip]:#x}' if CHIPS[chip] else ''
    return f'SASRT_CHIP={before} FAKE_FILES={FILES} {revision}'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('driver')
    parser.add_argument('--race', type=int, default=0)
    parser.add_argument('--with', dest='more', action='append', default=[])
    parser.add_argument('chips', nargs='*')
    arguments = parser.parse_intermixed_args()
    before = prepare(arguments.driver)
    (BUILD / 'xclipse').mkdir(exist_ok=True)
    for chip in arguments.chips or CHIPS:
        print(f'Xclipse {chip}', flush=True)
        log = bare_game.start(f'{environment(chip, before)} {" ".join(arguments.more)} '
                              f'SASRT_VULKAN={FOLDER}/driver.so SASRT_OWNWINDOW=1 {RACE if arguments.race else ""}', arguments.race)
        (BUILD / f'xclipse/{chip}.log').write_text(log, encoding='utf-8')
        judge(log, arguments.race)
    bare_game.tidy()


if __name__ == '__main__':
    main()
