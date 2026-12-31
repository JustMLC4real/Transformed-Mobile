"""driver_states.py for all drivers that this computer has, in the manner of both of our renderers and in every manner that
Vulkan allows. Only what goes wrong in ours counts for the game.

usage: python dev/android/all_drivers.py <mali|adreno|xclipse> [--seeds <count>] [--as justvk|dxvk] [chips]
The three can run at the same time: each has a folder of its own on the device. The drivers are their makers', so they aren't
in the repository but in testen/drivers, next to the versions of the port; NOTES.md tells where each comes from.
"""
import argparse
import collections
import os
import pathlib
import sys

DRIVERS = next((folder / 'testen/drivers' for folder in pathlib.Path(__file__).resolve().parents if (folder / 'testen/drivers').is_dir()), None)
MAKERS = {
    'mali': [('old_drivers/motorola_exynos9610-common', 'G72'), ('old_drivers/samsung_exynos9810-common', 'G72'),
             ('old_drivers/xiaomi_mt6768-common', 'G52'), ('old_drivers/xiaomi_gale', 'G52'),
             ('old_drivers/samsung_exynos9820-common', 'G76'), ('old_drivers/xelex_mt6789-common', 'G57'),
             ('old_drivers/samsung_universal9830-common', 'G77'), ('old_drivers/samsung_s5e8825-common', 'G68-Exynos'),
             ('google/pixel6', 'G78'), ('google/pixel6', 'G68'), ('old_drivers/xiaomi_mt6895-common', 'G710-Dimensity'),
             ('google/pixel7', 'G710'), ('google/pixel7', 'G610')],
    'adreno': [('old_drivers/q505', '505'), ('old_drivers/q506', '506'), ('old_drivers/q512', '512'), ('old_drivers/q530x', '530'),
               ('old_drivers/q540', '540'), ('google/pixel5', '620'), ('google/pixel4', '640'), ('qualcomm/fp4', '619'),
               ('old_drivers/q530', '660'), ('old_drivers/q530', '642L'), ('qualcomm/615', '650'), ('qualcomm/667', '660'),
               ('qualcomm/690', '610'), ('qualcomm/676.12', '740'), ('qualcomm/676.53', '740'), ('qualcomm/744.19', '750'),
               ('qualcomm/819.2', '750'), ('old_drivers/q8750', '830'), ('old_drivers/q8850', '840')],
    'xclipse': [('samsung/s22', '920'), ('samsung/a55', '530'), ('samsung/a56', '550'), ('samsung/s24', '940'), ('samsung/s26', '960')],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('maker', choices=MAKERS)
    parser.add_argument('--seeds', type=int, default=2)
    parser.add_argument('--as', dest='manners', action='append', choices=['justvk', 'dxvk'])
    parser.add_argument('chips', nargs='*')
    arguments = parser.parse_intermixed_args()
    os.environ.setdefault('SASRT_FOLDER', f'/data/local/tmp/states_{arguments.maker}')
    if not DRIVERS:
        sys.exit('no folder testen/drivers')
    import driver_states  # (after the folder is chosen)
    draws = 250
    for driver, chip in MAKERS[arguments.maker]:
        if arguments.chips and chip not in arguments.chips:
            continue
        if not (DRIVERS / driver).is_dir():
            print(f'{chip:15} {driver}: not here', flush=True)
            continue
        before = driver_states.prepare(DRIVERS / driver, chip)
        results, version = [], ''
        for manner in arguments.manners or ('justvk', 'dxvk', None):
            count, wrong, kinds = 0, 0, collections.Counter()
            for seed in range(1, arguments.seeds + 1):
                log = driver_states.ask(chip, before, seed, draws, manner)
                found, faults = driver_states.judge(log, draws)
                count, wrong = count + found, wrong + len(faults)
                kinds.update(name for _, names, _, _ in faults for name in names)
                version = next((line.split('driver ')[1] for line in log.splitlines() if line.startswith('CHIP ')), version)
            lacking = '' if count == draws * arguments.seeds else f' (of only {count} draws)'
            results.append(f'{manner or "any manner"} {wrong}{lacking}' + (f' {dict(kinds)}' if wrong else ''))
        print(f'{chip:15} {version:12} wrong of {draws * arguments.seeds}: ' + '; '.join(results), flush=True)
    driver_states.bare_game.tidy()


if __name__ == '__main__':
    main()
