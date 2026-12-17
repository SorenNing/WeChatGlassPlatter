#!/usr/bin/env python3
"""Manual Actions only: Xcode iPhoneOS build and deterministic Debian 2.0 envelope."""
import argparse
import gzip
import hashlib
import io
import os
from pathlib import Path
import platform
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NAME = 'WeChatGlassPlatter'
VARIANTS = {'rootless': ('arm64', 'var/jb/'), 'roothide': ('arm64e', '')}


def archive(files):
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode='w', format=tarfile.USTAR_FORMAT) as tar:
        dirs = {p for name in files for p in Path(name).parents if p != Path('.')}
        for directory in sorted(dirs):
            info = tarfile.TarInfo('./' + str(directory))
            info.type, info.mode = tarfile.DIRTYPE, 0o755
            tar.addfile(info)
        for path, data in sorted(files.items()):
            info = tarfile.TarInfo('./' + path)
            info.mode = 0o755 if path.endswith('.dylib') else 0o644
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
    return gzip.compress(stream.getvalue(), mtime=0)


def debian(control, files):
    sums = ''.join(f'{hashlib.md5(data).hexdigest()}  {path}\n' for path, data in sorted(files.items()))
    meta = {'control': control, 'md5sums': sums.encode()}
    result = b'!<arch>\n'
    for name, blob in [('debian-binary/', b'2.0\n'), ('control.tar.gz/', archive(meta)),
                       ('data.tar.gz/', archive(files))]:
        header = f'{name:<16}{0:<12}{0:<6}{0:<6}{"100644":<8}{len(blob):<10}`\n'
        result += header.encode('ascii') + blob + b'\n' * (len(blob) % 2)
    return result


def run(*args):
    subprocess.run(args, check=True, cwd=ROOT)


def build(scheme, tmp):
    arch, prefix = VARIANTS[scheme]
    target = arch + '-apple-ios16.0'
    xcrun = ['xcrun', '--sdk', 'iphoneos']
    sdk = subprocess.check_output(xcrun + ['--show-sdk-path'], text=True).strip()
    obj, dylib = tmp / (NAME + '.o'), tmp / (NAME + '.dylib')
    run(*xcrun, 'clang', '-target', target, '-isysroot', sdk, '-O2', '-fPIC', '-fblocks',
        '-fobjc-arc', '-x', 'objective-c', '-c', 'Sources/WeChatGlassPlatter.m', '-o', obj)
    link = []
    if scheme == 'roothide':
        # Link-only TBD from LiquidNotification27 0.1.11; runtime supplied by roothide.
        link = ['-Lpackaging/stubs', '-Xlinker', '-needed-lroothide']
    run(*xcrun, 'swiftc', '-target', target, '-sdk', sdk, '-swift-version', '5',
        '-O', '-whole-module-optimization', '-parse-as-library', '-emit-library',
        '-module-name', NAME, '-Xlinker', '-install_name', '-Xlinker', '@rpath/' + dylib.name,
        '-framework', 'UIKit', '-framework', 'QuartzCore', '-framework', 'Foundation',
        '-framework', 'CoreGraphics', '-framework', 'Accelerate', *link,
        'Sources/WGPGlass.swift', obj, '-o', dylib)
    run('codesign', '--force', '--sign', '-', '--timestamp=none', dylib)
    run('codesign', '--verify', '--strict', dylib)

    fields = dict(line.split(': ', 1) for line in (ROOT / 'control').read_text().splitlines() if line)
    fields['Architecture'] = 'iphoneos-' + arch
    deps = [d.strip() for d in fields['Depends'].split(',') if d.strip().split()[0] not in ('firmware', 'roothide')]
    deps.append('firmware (>= 16.0)')
    if scheme == 'roothide':
        deps.append('roothide (>= 0.0.1)')
    fields['Depends'] = ', '.join(deps)
    dest = prefix + 'Library/MobileSubstrate/DynamicLibraries/'
    docs = prefix + 'usr/share/doc/' + fields['Package'] + '/'
    plist = NAME + '.plist'
    files = {dest + dylib.name: dylib.read_bytes(), dest + plist: (ROOT / plist).read_bytes(),
             docs + 'LICENSE': (ROOT / 'LICENSE').read_bytes(), docs + 'NOTICE': (ROOT / 'NOTICE').read_bytes()}
    fields['Installed-Size'] = (sum(map(len, files.values())) + 1023) // 1024
    control = ''.join(f'{k}: {v}\n' for k, v in fields.items()).encode()
    deb = tmp / '{Package}_{Version}_{Architecture}.deb'.format(**fields)
    deb.write_bytes(debian(control, files))
    run(sys.executable, '-B', 'tools/verify-package.py', '--scheme', scheme, '--deb', deb)
    out = ROOT / 'packages' / scheme
    out.mkdir(parents=True, exist_ok=False)
    report = deb.with_name(deb.stem + '-verification.json')
    for path in (deb, report):
        path.replace(out / path.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scheme', choices=[*VARIANTS, 'both'], required=True)
    scheme = parser.parse_args().scheme
    if os.getenv('GITHUB_EVENT_NAME') != 'workflow_dispatch' or platform.system() != 'Darwin':
        raise SystemExit('Manual workflow_dispatch on macOS with Xcode required')
    for variant in (VARIANTS if scheme == 'both' else [scheme]):
        with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
            build(variant, Path(tmp))


if __name__ == '__main__':
    main()
