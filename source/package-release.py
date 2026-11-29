from pathlib import Path
import ctypes
import re
from tempfile import TemporaryDirectory
import zipfile

MEMBERS = (
    'ScreenInterlude.exe', 'README.txt', 'source/CMakeLists.txt', 'source/app.manifest',
    'source/app.rc', 'source/build-gcc.ps1', 'source/diagnostics.inc', 'source/eye.ico',
    'source/eye-paused.ico', 'source/localization.h', 'source/main.cpp', 'source/package-release.py',
    'source/strings.en.inc', 'source/strings.zh-CN.inc', 'source/update-check.h',
    'source/update-install.h',
)


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def version_strings(exe, language):
    api = ctypes.windll.version
    size = api.GetFileVersionInfoSizeW(str(exe), None)
    require(size > 0, 'The executable has no Windows version resource.')
    data = ctypes.create_string_buffer(size)
    require(api.GetFileVersionInfoW(str(exe), 0, size, data), 'Cannot read the executable version resource.')
    values = {}
    for key in ('FileVersion', 'ProductVersion', 'ProductName'):
        address, count = ctypes.c_void_p(), ctypes.c_uint()
        query = f'\\StringFileInfo\\{language}\\{key}'
        require(api.VerQueryValueW(data, query, ctypes.byref(address), ctypes.byref(count)),
                f'Missing {key} for resource language {language}.')
        values[key] = ctypes.wstring_at(address.value)
    return values


def read_strings(path):
    text = path.read_text(encoding='utf-8-sig')
    entries = re.findall(r'^STR\((\w+), L"((?:[^"\\]|\\.)*)"\)$', text, re.MULTILINE)
    keys = dict(entries)
    require(len(entries) == len(text.splitlines()) == len(keys) and all(keys.values()),
            f'Invalid, empty or duplicate translation in {path.name}.')
    return keys


def package(root):
    source = root / 'source'
    cmake = (source / 'CMakeLists.txt').read_text(encoding='utf-8-sig')
    match = re.search(r'project\(ScreenInterlude VERSION (\d+\.\d+\.\d+)\b', cmake)
    require(match, 'Cannot find the version in CMakeLists.txt.')
    version = match.group(1)
    require(root.name == f'ScreenInterlude-{version}', f'Release folder must be ScreenInterlude-{version}.')
    manifest = (source / 'app.manifest').read_text(encoding='utf-8-sig')
    require(f'<assemblyIdentity version="{version}.0"' in manifest, 'Manifest version does not match.')
    rc = (source / 'app.rc').read_text(encoding='utf-8-sig')
    resource_version = version.replace('.', ',') + ',0'
    for field in ('FILEVERSION', 'PRODUCTVERSION'):
        require(re.search(rf'^\s*{field}\s+{resource_version}\s*$', rc, re.MULTILINE),
                f'{field} in app.rc does not match.')

    english = read_strings(source / 'strings.en.inc')
    chinese = read_strings(source / 'strings.zh-CN.inc')
    require(english.keys() == chinese.keys(), 'English and Simplified Chinese have different translation IDs.')
    require('AppName' in english and 'Language' in english, 'Missing required interface translations.')
    exe = root / 'ScreenInterlude.exe'
    binary = exe.read_bytes()
    pe_offset = int.from_bytes(binary[0x3c:0x40], 'little')
    require(binary.startswith(b'MZ') and binary[pe_offset:pe_offset + 6] == b'PE\0\0d\x86',
            'The executable is not a Windows x64 PE file.')
    for language, catalog in [('040904B0', english), ('080404B0', chinese)]:
        names = version_strings(exe, language)
        require(names['FileVersion'] == names['ProductVersion'] == version, f'Executable version mismatch in {language}.')
        require(names['ProductName'] == catalog['AppName'] and
                catalog['Language'].encode('utf-16-le') in binary, f'Missing embedded language {language}.')

    build_object = source / '.build' / 'app.o'
    if build_object.is_file():
        require(build_object.resolve().is_relative_to(root), 'Unexpected build-object location.')
        build_object.unlink()
    if build_object.parent.is_dir() and not any(build_object.parent.iterdir()):
        build_object.parent.rmdir()
    actual = {p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file()}
    require(actual == set(MEMBERS),
            f'Release files differ. Extra: {sorted(actual - set(MEMBERS))}; missing: {sorted(set(MEMBERS) - actual)}.')

    archive = root.with_name(root.name + '-Windows-x64.zip')
    assets = root.with_name(root.name + '-release-assets')
    assets.mkdir(exist_ok=True)
    update = assets / 'ScreenInterlude-Windows-x64.exe'
    require(all(path == update for path in assets.iterdir()), 'Unexpected release asset.')
    with TemporaryDirectory(prefix='screen-interlude-package-', dir=root.parent) as temp:
        candidate = Path(temp) / archive.name
        with zipfile.ZipFile(candidate, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as zipped:
            for name in MEMBERS:
                zipped.write(root / name, f'{root.name}/{name}')
        with zipfile.ZipFile(candidate) as zipped:
            require(zipped.testzip() is None and set(zipped.namelist()) == {f'{root.name}/{n}' for n in MEMBERS},
                    'Invalid ZIP contents.')
            require(zipped.read(f'{root.name}/ScreenInterlude.exe') == binary, 'The packaged executable differs.')
        update_candidate = Path(temp) / update.name
        update_candidate.write_bytes(binary)
        candidate.replace(archive)
        update_candidate.replace(update)
    print(archive)
    print(update)


if __name__ == '__main__':
    package(Path(__file__).resolve().parent.parent)
