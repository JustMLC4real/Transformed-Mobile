"""Writes build/gen/d3d9_thunks.inl: one host function for each method of Direct3D 9, which calls the same one of DXVK's
object, with DXVK's objects in the place of the game's (host/d3d9/objects.h).
Also build/gen/d3d9_kinds.inl: the interfaces, numbered.

usage: python scripts/gen_d3d9.py
"""
import re
import typing

from common import BUILD, PORT

HEADER = PORT / 'third_party/dxvk/include/native/directx/d3d9.h'
OUT = BUILD / 'gen'

# Written by hand in host/d3d9/, because they do more than pass the call on.
CUSTOM = {
    'QueryInterface', 'AddRef', 'Release', 'Lock', 'Unlock', 'LockRect', 'UnlockRect', 'LockBox', 'UnlockBox', 'CreateDevice',
    'Reset', 'CreateAdditionalSwapChain', 'GetPresentParameters', 'GetCreationParameters', 'Present', 'CheckDeviceFormat',
    'CreateTexture', 'CreateCubeTexture', 'CreateVolumeTexture', 'GetLevelDesc', 'GetSurfaceLevel', 'GetCubeMapSurface',
    'GetVolumeLevel', 'Surface9.GetDesc', 'Volume9.GetDesc',
}
CUSTOM_FOR_EVERY_INTERFACE = {'QueryInterface', 'AddRef', 'Release'}
# Not used by the game: reported when called after all.
NOT_USED = {'GetDC', 'ReleaseDC', 'GetContainer', 'RegisterSoftwareDevice', 'GetAdapterMonitor'}


class Method(typing.NamedTuple):
    returns: str
    name: str
    parameters: list


class Interface(typing.NamedTuple):
    name: str
    short: str
    methods: list


def parameter_types(text):
    types = []
    for parameter in re.sub(r'\bTHIS_?\b', '', text).replace('\n', ' ').split(','):
        parameter = re.sub(r'\s+', ' ', parameter).strip().replace('struct ', '')
        if parameter:
            without_name = re.sub(r'(?<=[\s*])\w+$', '', parameter).strip()
            types.append((without_name or parameter).replace(' *', '*').replace('* ', '*'))
    return types


def read_interfaces():
    header = HEADER.read_text(encoding='utf-8', errors='replace')
    interfaces = []
    for name, _, body in re.findall(r'DECLARE_INTERFACE_\((\w+),\s*(\w+)\)\s*\{(.*?)\n\};', header, re.S):
        if name.endswith('Ex'):
            continue
        short = 'Interface9' if name == 'IDirect3D9' else name.removeprefix('IDirect3D')
        declared = re.findall(r'STDMETHOD(?:_\(([^,]+),\s*(\w+)\)|\((\w+)\))\s*\((.*?)\)\s*PURE', body, re.S)
        methods = [Method((returns or 'HRESULT').strip(), typed or plain, parameter_types(parameters))
                   for returns, typed, plain, parameters in declared]
        interfaces.append(Interface(name, short, methods))
    return interfaces


def thunk(interface, method):
    """The host function for a method that only has to be passed on."""
    declared, passed, before, after = ['Object* self'], [], '', ''
    for index, kind in enumerate(method.parameters):
        value = f'a{index}'
        if kind == 'HANDLE*':
            declared.append(f'{kind} {value}')
            passed.append('nullptr')
        elif kind == 'HWND':
            declared.append(f'Handle {value}')
            passed.append(f'Window({value})')
        elif re.fullmatch(r'IDirect3D\w+\*\*', kind):  # gives an object back
            is_new = ', true' if method.name.startswith('Create') else ''
            declared.append(f'Object** {value}')
            before += f' {kind[:-1]} r{index} = nullptr;'
            passed.append(f'{value} ? &r{index} : nullptr')
            after += f' if ({value}) *{value} = Wrap(r{index}{is_new});'
        elif re.fullmatch(r'IDirect3D\w+\*', kind):
            declared.append(f'Object* {value}')
            passed.append(f'Host<{kind[:-1]}>({value})')
        else:
            declared.append(f'{kind} {value}')
            passed.append(value)

    call = f'Host<{interface.name}>(self)->{method.name}({", ".join(passed)})'
    head = f'{method.returns} {interface.short}_{method.name}({", ".join(declared)})'
    timing = f'static Stat stat("{interface.short}.{method.name}"); Timer timer(stat);'
    if method.returns == 'void':
        return f'{head} {{ {timing}{before} {call};{after} }}'
    return f'{head} {{ {timing}{before} const auto result = {call};{after} return result; }}'


def interface_code(number, interface):
    """An interface's functions, and the table of them the game calls through."""
    lines, table = [], []
    for method in interface.methods:
        own_name = f'{interface.short}_{method.name}'
        if method.name in CUSTOM_FOR_EVERY_INTERFACE:
            table.append(f'(void*)&Custom_{method.name}<{interface.name}>')
        elif method.name in CUSTOM or f'{interface.short}.{method.name}' in CUSTOM:
            table.append(f'(void*)&{own_name}')
        elif method.name in NOT_USED or method.returns == 'HMONITOR':
            table.append(f'(void*)&NotUsed<{number * 1000 + len(table)}>')
        else:
            lines.append(thunk(interface, method))
            table.append(f'(void*)&{own_name}')
    return lines, f'void* const {interface.short}_table[] = {{ {", ".join(table)} }};'


def main():
    interfaces = read_interfaces()
    OUT.mkdir(parents=True, exist_ok=True)

    kinds = ', '.join('k' + interface.short for interface in interfaces)
    kind_of = '\n'.join(f'template <> struct KindOf<{interface.name}> {{ enum {{ value = k{interface.short} }}; }};'
                        for interface in interfaces)
    (OUT / 'd3d9_kinds.inl').write_text(f'enum InterfaceKind {{ {kinds}, kKinds }};\n{kind_of}\n')

    code, generated = [], 0
    for number, interface in enumerate(interfaces, 1):
        lines, table = interface_code(number, interface)
        code += [*lines, table]
        generated += len(lines)
    tables = ', '.join(f'{interface.short}_table' for interface in interfaces)
    code.append(f'#define D3D9_TABLES {tables}')
    (OUT / 'd3d9_thunks.inl').write_text('\n'.join(code) + '\n')
    print(len(interfaces), 'interfaces,', generated, 'methods generated')


if __name__ == '__main__':
    main()
