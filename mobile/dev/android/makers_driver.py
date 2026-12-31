"""Makes the driver of a chip's maker, out of a phone's firmware, open on a device without such a chip (fake_adreno.py for
Qualcomm's, fake_xclipse.py for Samsung's).

Such a driver is some libraries that need each other, and parts of the phone that other devices lack: those that give it a
window. Nothing comes on a screen here, so empty ones do. The packages that libadrenotools takes have what is needed; the
drivers are their makers', so they stay on this computer.
"""
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import ANDROID_TARGET, BUILD, CLANGXX  # noqa: E402  (it tells where the rest is)
from device import ADB, SERIAL, run, shell  # noqa: E402

BIN = pathlib.Path(CLANGXX).parent
# The emulator makes its best code of what runs often, and stops on some of the newest drivers'. This gives simpler code.
SIMPLER = 'BERBERIS_MODE=lite-translate-or-interpret'
# What finds the phone's memory for pictures: a module that gives a device, of which each function does nothing. An older
# device gives its functions by their number.
MODULE = '''
struct Module { unsigned tag; unsigned short api, hal; const char *id, *name, *author; void** methods; void* others[90]; };
enum { kFirstFunction = 14, kByNumber = 16, kWords = 100 };
static long nothing(void) { return 0; }
static void* byNumber(void* device, int number) { return (void*)nothing; }
static void* s_device[kWords];
static int openDevice(const void* module, const char* id, void** out) { *out = s_device; return 0; }
static void* s_methods[] = {(void*)openDevice};
__attribute__((visibility("default"))) int hw_get_module(const char* id, const struct Module** out)
{
	static struct Module s_module = {0x48574d54, 3};
	s_module.id = s_module.name = s_module.author = id;
	s_module.methods = s_methods;
	for (int i = 0; i < 90; i++) { s_module.others[i] = (void*)nothing; }
	for (int i = kFirstFunction; i < kWords; i++) { s_device[i] = (void*)(i == kByNumber ? (void*)byNumber : (void*)nothing); }
	*out = &s_module;
	return 0;
}
'''


def tool(name, *arguments):
    return subprocess.run([str(next(BIN.glob(name + '*'))), *map(str, arguments)], capture_output=True, text=True).stdout


def symbols(which, library):
    lines = tool('llvm-nm', '-D', which, library).splitlines()
    return {line.split()[-1].split('@')[0] for line in lines if which == '--defined-only' or ' U ' in line}


def needs(library):
    return re.findall(r'NEEDED.*\[(.*)\]', tool('llvm-readelf', '-d', library))


def empty_function(number, name):
    if name == 'hw_get_module':
        return MODULE
    if name.endswith('10descriptorE'):  # (no function, but the name of a part of the phone)
        return f'__attribute__((visibility("default"))) const char* d{number} __asm__("{name}") = "none";'
    # Some C++ functions give back an object, of which the caller says the place in x8: nothing, and how that went
    words = ('stp xzr, xzr, [x8, #16]; stp xzr, xzr, [x8, #32]; stp xzr, xzr, [x8]' if 'castFrom' in name
             else 'str xzr, [x8]' if 'getService' in name else 'mov x0, xzr')
    return (f'__attribute__((naked, visibility("default"))) void f{number}(void) __asm__("{name}");\n'
            f'void f{number}(void) {{ __asm__("{words}; ret"); }}')


def without_checked_returns(code):
    """The emulator takes a return that first checks its address (retaa, retab) for one to nowhere; here they are plain ones."""
    plain = bytes.fromhex('c0035fd6')
    return code.replace(bytes.fromhex('ff0b5fd6'), plain).replace(bytes.fromhex('ff0f5fd6'), plain)


def make_ready(package):
    """The driver of the folder, and the libraries to open before it, in that order."""
    package = pathlib.Path(package)
    folder = BUILD / 'makers_driver' / package.name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    for path in package.rglob('*.so'):
        if 'shim' in path.name:
            continue  # (libadrenotools' own for the window)
        # The ones that were given another name still have the old one inside, which is as long
        old = b'\0lib' + path.name[3:].encode() + b'\0'
        code = without_checked_returns(path.read_bytes())
        (folder / path.name).write_bytes(code.replace(old, b'\0' + path.name.encode() + b'\0') if path.name.startswith('not') else code)

    driver = next(folder.glob('vulkan.*.so'))
    system = '/system/lib64/arm64' if shell('ls -d /system/lib64/arm64 2>/dev/null').strip() else '/system/lib64'
    own = BUILD / 'makers_driver' / ('system-' + SERIAL)
    own.mkdir(exist_ok=True)
    order, lacking, missing, seen = [], [], set(), {}

    def visit(library):
        """All functions that the library gives to one that needs it, with those of what it needs itself."""
        given = symbols('--defined-only', library)
        for name in needs(library):
            if (folder / name).exists():
                given |= seen[folder / name] if folder / name in seen else visit(folder / name)
                continue
            if not (own / name).exists():
                run(ADB, '-s', SERIAL, 'pull', f'{system}/{name}', own / name)
            if (own / name).exists():
                given |= symbols('--defined-only', own / name)
            elif name not in lacking:
                lacking.append(name)
        missing.update(symbols('--undefined-only', library) - given)
        order.append(library)
        seen[library] = given
        return given

    for library in sorted(folder.glob('*.so')):  # (the driver opens some by itself, while it runs)
        if library != driver and library not in order:
            visit(library)
    visit(driver)
    source = folder / 'empty.c'
    source.write_text('\n'.join(empty_function(i, name) for i, name in enumerate(sorted(missing))))
    clang = str(CLANGXX).replace('clang++', 'clang')
    for name in lacking:
        built = run(clang, ANDROID_TARGET, '-shared', '-fPIC', f'-Wl,-soname,{name}', source, '-o', folder / name)
        if built.returncode:
            sys.exit(built.stderr)
    return driver, [folder / name for name in lacking] + order[:-1]
