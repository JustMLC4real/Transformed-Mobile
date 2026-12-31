"""Checks the sound (host/sound) without anything being heard, on the emulator:

  - decoder_test.cpp decodes every sound of each package, and jumps into the middle of it;
  - engine_test.cpp runs the engine by lists of orders, as the game would give them, and writes what it plays;
  - the same with the address sanitizer on, while every event is stopped before it could be heard.

What comes out is held against sound_sums.txt. The sums are the emulator's (x86_64): a phone's processor rounds only
once when it adds a product to something, which gives slightly other samples. The game's files must be on the emulator
already, where dev/android/run_game.py has them.

usage: python test/sound_test.py
       python test/sound_test.py new             the same; what comes out is as it should be: writes sound_sums.txt
       python test/sound_test.py <orders...>     plays these (see engine_test.cpp) into build/sound_test/out.wav
       python test/sound_test.py <file.pck> <id> decodes this sound into build/sound_test/out.wav
"""
import concurrent.futures
import hashlib
import pathlib
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
from common import ADB, BUILD, CLANGXX, TOOLCHAIN, WORKERS, run  # noqa: E402  (it tells where the rest is)
from device import GAME_FOLDER, SERIAL, adb, shell  # noqa: E402
from paths import PC_PROGRAM, pc  # noqa: E402

SOURCES = PORT / 'host/sound'
WITH_THE_GAME = {'game_calls.cpp', 'menu_sound.cpp', 'menu_sound_android.cpp', 'movie_calls.cpp', 'output.cpp',
                 'speaker_android.cpp', 'speaker_ios.cpp'}  # they need the rest of host/
WORK = BUILD / 'sound_test'
SUMS = PORT / 'test/sound_sums.txt'
ON_DEVICE = '/data/local/tmp/sound_test'
PROGRAM = f'{GAME_FOLDER}/{PC_PROGRAM}'  # has the code books of Vorbis
FOLDER = f'{GAME_FOLDER}/Data/sound'
SPANISH = f'{ON_DEVICE}/spanish'  # the same, with the commentator in Spanish
PACKAGES = ('SoundBanks.pck', 'StreamsEng.pck', 'StreamsMulti.pck')

FLAGS = ['--target=x86_64-linux-android30', '-std=c++17', '-g1', '-Wall', '-fno-strict-aliasing']
FAST = [*FLAGS, '-O2', '-static-libstdc++']
CHECKED = [*FLAGS, '-O1', '-fno-omit-frame-pointer', '-fsanitize=address', '-shared-libasan', '-static-libstdc++']
SANITIZER = 'libclang_rt.asan-x86_64-android.so'

SLIDERS = 'rtpc Slider_Music 75 rtpc Slider_SFX 75'
ENGINE_RUNS = {
    'menu': f'load all {SLIDERS} state MixStates Frontend state FE_Music MainMenu post Play_00_FE wait 5000 '
            'state FE_Music Options wait 4000 post Play_FE_Navigate wait 300 post Play_FE_Select wait 700 '
            'state FE_Music Loading wait 6000 seek Play_00_FE 20000 wait 3000 post Stop_00_FE wait 2500',
    'loading': f'load all {SLIDERS} post Play_Loading wait 16000 post Stop_Loading wait 1000 '
               'post Play_HUD_Fruitmachine_Spin wait 2500 post Play_HUD_Fruitmachine_stop01 wait 500 '
               'post Play_HUD_Fruitmachine_Win post Stop_HUD_Fruitmachine_Spin wait 3000',
    'effects': 'load all post Play_GenericExplode at 10 2 5 wait 400 post Play_wRocket_Active wait 400 at -30 0 40 '
               'wait 500 object 2 at 60 0 -9 post Play_TankEngine wait 1000 post Play_Tank_Hit_Damage wait 600 '
               'post Play_WaterSurfaces wait 700 stop wait 800 object 1 post Play_AS_Reload wait 1000',
    # the countdown: the engine's layers can't be heard, and must leave room for the revs
    'start': f'load all {SLIDERS} post Play_Viper wait 500 state MixStates PreRace_Intro wait 500 post Play_StartlineBlips '
             'wait 1000 post Play_StartlineBlips wait 1000 state MixStates Normal_DEFAULT wait 1000',
    # a weapon goes on when engines start: it isn't one of the fifteen sounds that they may have together
    'weapon': f'load all {SLIDERS} post \\#3502982708 wait 300 '
              + ''.join(f'object {number} post Play_Viper ' for number in range(2, 8)) + 'wait 900',
    # "get ready" in Spanish: two of the three recordings that the game picks from are missing
    'spanish': 'load all say AN_FE_Main Lets_Race 30',
    'every': 'load all every',
    'shake': 'load all shaker post Play_Rumble_Level_2 wait 600 post Play_Rumble_Level_3_FallOff wait 1000 '
             'post Stop_Rumble_Level_3_FallOff wait 300 post Play_Pulse_Heavy_Loop wait 1500 '
             'post Stop_Pulse_Heavy_Loop wait 300 post Play_Short_Lrg wait 700',
}

# What these runs are held against; of the others it is the sound.
SAID = {'spanish': 'said', 'every': 'every event', 'shake': 'shaking'}


def must(result):
    if result.returncode:
        sys.exit(result.stdout + result.stderr)
    if result.stderr:
        print(result.stderr)


def build(name, test, flags):
    """A test program out of its own source and the engine's."""
    folder = WORK / name
    folder.mkdir(parents=True, exist_ok=True)
    sources = [source for source in SOURCES.glob('*.cpp') if source.name not in WITH_THE_GAME] + [PORT / 'test' / test]
    objects = [folder / f'{source.stem}.o' for source in sources]
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        results = pool.map(lambda source, target: run(CLANGXX, *flags, '-c', source, '-o', target), sources, objects)
        for result in results:
            must(result)
    must(run(CLANGXX, *flags, *objects, '-o', WORK / f'{name}_test'))
    adb('push', WORK / f'{name}_test', f'{ON_DEVICE}/')
    shell(f'chmod 755 {ON_DEVICE}/{name}_test')


def start(command):
    """Runs a test program on the emulator; gives whether it went well, and what it said."""
    result = subprocess.run([str(ADB), '-s', SERIAL, 'shell', f'cd {ON_DEVICE} && {command} 2>&1'], capture_output=True,
                            text=True, errors='replace', stdin=subprocess.DEVNULL)
    ended = f'\nended with {result.returncode} {result.stderr}' if result.returncode else ''
    return result.returncode == 0, result.stdout + ended


def told(text, what):
    """What a line of the output says after these words and a colon."""
    return next((line.split(': ', 1)[1] for line in text.splitlines() if line.startswith(what + ': ')), 'did not end')


def decode(package):
    is_right, said = start(f'./decoder_test {PROGRAM} {FOLDER}/{package}')
    return is_right, said, told(said, 'sum of all samples')


def play(name):
    language, folder = ('SPOKEN=Spa', SPANISH) if name == 'spanish' else ('', FOLDER)
    is_right, said = start(f'{language} ./engine_test {PROGRAM} {folder} {name}.wav {ENGINE_RUNS[name]}')
    if name in SAID or not is_right:
        return is_right, said, told(said, SAID.get(name, 'every event'))
    adb('pull', f'{ON_DEVICE}/{name}.wav', WORK)
    return True, said, hashlib.sha256((WORK / f'{name}.wav').read_bytes()).hexdigest()


def cut(_):
    is_right, said = start('LD_LIBRARY_PATH=. ASAN_OPTIONS=detect_leaks=0 '
                           f'./checked_test {PROGRAM} {FOLDER} cut.wav load all cut')
    return is_right, said, told(said, 'cut')


def compare(values, write_new):
    if write_new:
        SUMS.write_text(''.join(f'{name}: {value}\n' for name, value in values.items()), encoding='utf-8', newline='\n')
    wanted = dict(line.split(': ', 1) for line in SUMS.read_text(encoding='utf-8').splitlines())
    different = [name for name in sorted({*values, *wanted}) if values.get(name) != wanted.get(name)]
    print(f'DIFFERENT: {different}' if different else f'{len(values)} results, all as they should be')
    return not different


def test_everything(write_new):
    build('decoder', 'decoder_test.cpp', FAST)
    build('engine', 'engine_test.cpp', FAST)
    build('checked', 'engine_test.cpp', CHECKED)
    adb('push', next(TOOLCHAIN.glob(f'lib/clang/*/lib/linux/{SANITIZER}')), f'{ON_DEVICE}/')
    shell(f'mkdir -p {SPANISH}; ln -sf {FOLDER}/*.pck {SPANISH}/')
    adb('push', pc() / 'sound/StreamsSpa.pck', f'{SPANISH}/')
    runs = {**dict.fromkeys(PACKAGES, decode), **dict.fromkeys(ENGINE_RUNS, play), 'cut': cut}
    values, all_right = {}, True
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        results = [(name, pool.submit(function, name)) for name, function in runs.items()]
        for name, result in results:
            is_right, said, values[name] = result.result()
            print(f'---- {name}{"" if is_right else ": WRONG"}\n{said}')
            all_right = all_right and is_right
    return compare(values, write_new) and all_right


def write_wave(command):
    is_right, said = start(command)
    print(said)
    if is_right:
        adb('pull', f'{ON_DEVICE}/out.wav', WORK)
    return is_right


def main():
    arguments = sys.argv[1:]
    shell(f'mkdir -p {ON_DEVICE}')
    if arguments in ([], ['new']):
        is_right = test_everything(arguments == ['new'])
    elif arguments[0].endswith('.pck'):
        build('decoder', 'decoder_test.cpp', FAST)
        is_right = write_wave(f'./decoder_test {PROGRAM} {FOLDER}/{" ".join(arguments)}')
    else:
        build('engine', 'engine_test.cpp', FAST)
        is_right = write_wave(f'./engine_test {PROGRAM} {FOLDER} out.wav {" ".join(arguments)}')
    print('all right' if is_right else 'WRONG')
    sys.exit(0 if is_right else 1)


if __name__ == '__main__':
    main()
