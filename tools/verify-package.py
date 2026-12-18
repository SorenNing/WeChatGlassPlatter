#!/usr/bin/env python3
"""Read back the final .deb; reject wrong layouts, architectures and signatures."""
import argparse
import gzip
import hashlib
import io
import json
from pathlib import Path
import plistlib
import struct
import subprocess
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RH = '@loader_path/.jbroot/usr/lib/libroothide.dylib'


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def members(raw):
    ar = io.BytesIO(raw)
    require(ar.read(8) == b'!<arch>\n', 'Bad ar magic')
    result = []
    for name in (b'debian-binary', b'control.tar.gz', b'data.tar.gz'):
        header = ar.read(60)
        require(header[:16].strip().rstrip(b'/') == name and header[58:] == b'`\n', 'Unexpected ar member')
        size = int(header[48:58])
        data = ar.read(size)
        require(len(data) == size and (not size % 2 or ar.read(1) == b'\n'), 'Bad ar size/padding')
        result.append(data)
    require(result[0] == b'2.0\n' and not ar.read(), 'Invalid Debian 2.0 envelope')
    return result[1:]


def unpack(blob, expected):
    files, dirs = {}, set()
    with tarfile.open(fileobj=io.BytesIO(gzip.decompress(blob)), mode='r:') as archive:
        for entry in archive:
            name = entry.name[2:] if entry.name.startswith('./') else entry.name
            require(entry.uid == entry.gid == 0, 'Expected root ownership')
            if entry.isdir():
                require(name not in dirs and entry.mode == 0o755, 'Invalid directory')
                dirs.add(name)
            else:
                require(entry.isfile() and name in expected and name not in files, 'Invalid member: ' + name)
                require(entry.mode == (0o755 if name.endswith('.dylib') else 0o644), 'Bad mode: ' + name)
                files[name] = archive.extractfile(entry).read()
    require(dirs == {str(p) for name in expected for p in Path(name).parents if p != Path('.')}, 'Wrong directories')
    require(set(files) == expected and all(files.values()), 'Missing or empty payload')
    return files


def macho(data, rh):
    magic, cpu, sub, kind, count, size = struct.unpack_from('<6I', data)
    require((magic, cpu, kind) == (0xfeedfacf, 0x100000c, 6), 'Not a thin ARM64 MH_DYLIB')
    require(sub == (0x80000002 if rh else 0), 'Unexpected CPU subtype: ' + hex(sub))
    pos, end = 32, 32 + size
    require(end <= len(data), 'Truncated load commands')
    deps, ids, builds, sigs = [], [], [], []
    for _ in range(count):
        cmd, length = struct.unpack_from('<II', data, pos)
        require(length >= 8 and pos + length <= end, 'Malformed load command')
        if cmd in (0xc, 0xd, 0x80000018, 0x8000001f, 0x80000023):
            offset, = struct.unpack_from('<I', data, pos + 8)
            require(24 <= offset < length, 'Bad dylib name offset')
            name = data[pos + offset:pos + length].split(b'\0')[0].decode()
            if cmd == 0xd:
                ids.append(name)
            else:
                if 'libroothide' in name:
                    require(name == RH and cmd == 0xc, 'Wrong or weak RootHide dependency')
                deps.append(name)
        elif cmd == 0x32:
            builds.append(struct.unpack_from('<II', data, pos + 8))
        elif cmd == 0x1d:
            off, n = struct.unpack_from('<II', data, pos + 8)
            require(n >= 12 and end <= off and off + n <= len(data), 'Bad signature region')
            sigs.append(data[off:off + 4])
        pos += length
    require(pos == end and sigs == [b'\xfa\xde\x0c\xc0'], 'Missing embedded signature')
    require(builds == [(2, 16 << 16)], 'Expected iPhoneOS deployment target 16.0')
    require(ids == ['@rpath/WeChatGlassPlatter.dylib'], 'Unexpected install name')
    require(deps.count(RH) == int(rh), 'RootHide dependency isolation failed')
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp) / 'WeChatGlassPlatter.dylib'
        target.write_bytes(data)
        target.chmod(0o755)
        subprocess.run(['codesign', '--verify', '--strict', target], check=True)
        detail = subprocess.run(['codesign', '-dvvv', target], capture_output=True, check=True, text=True)
        require('Signature=adhoc' in detail.stderr and 'Hash type=sha256' in detail.stderr, 'Expected ad-hoc SHA256')
    return {'cpuSubtype': hex(sub), 'deployment': '16.0', 'dependencies': deps, 'codesign': 'strict/adhoc/sha256'}


def verify(deb, scheme):
    rh = scheme == 'roothide'
    prefix = '' if rh else 'var/jb/'
    base = prefix + 'Library/MobileSubstrate/DynamicLibraries/WeChatGlassPlatter'
    docs = prefix + 'usr/share/doc/com.ning.wechatglassplatter/'
    raw = deb.read_bytes()
    meta, body = members(raw)
    controls = unpack(meta, {'control', 'md5sums'})
    files = unpack(body, {base + '.dylib', base + '.plist', docs + 'LICENSE', docs + 'NOTICE'})
    for name in ('LICENSE', 'NOTICE'):
        require(files[docs + name] == (ROOT / name).read_bytes(), 'Changed ' + name)
    plist = files[base + '.plist']
    require(plist == (ROOT / 'WeChatGlassPlatter.plist').read_bytes(), 'Changed filter')
    require(plistlib.loads(plist) == {'Filter': {'Bundles': ['com.tencent.xin']}}, 'Wrong bundle scope')
    sums = ''.join(f'{hashlib.md5(v).hexdigest()}  {k}\n' for k, v in sorted(files.items()))
    require(controls['md5sums'] == sums.encode(), 'Payload MD5 mismatch')
    fields = dict(line.split(': ', 1) for line in (ROOT / 'control').read_text().splitlines() if line)
    require(fields['Package'] == 'com.ning.wechatglassplatter' and fields['Version'] == '0.1.20', 'Wrong identity')
    fields['Architecture'] = 'iphoneos-arm64e' if rh else 'iphoneos-arm64'
    substrate = fields['Depends'].split(',')[0].strip()
    require(substrate in ('mobilesubstrate (>= 0.9.5000)', 'mobilesubstrate'), 'Wrong injection dependency')
    fields['Depends'] = substrate + ', firmware (>= 16.0)' + (', roothide (>= 0.0.1)' if rh else '')
    fields['Installed-Size'] = str((sum(map(len, files.values())) + 1023) // 1024)
    expected = ''.join(f'{k}: {v}\n' for k, v in fields.items()).encode()
    require(controls['control'] == expected, 'Wrong control fields, dependencies or size')
    require(deb.name == '{Package}_{Version}_{Architecture}.deb'.format(**fields), 'Wrong package name')
    binary = macho(files[base + '.dylib'], rh)
    report = {'passed': True, 'scheme': scheme, 'deb': deb.name, 'bytes': len(raw),
              'sha256': hashlib.sha256(raw).hexdigest(), 'control': fields, 'binary': binary,
              'files': {k: hashlib.sha256(v).hexdigest() for k, v in files.items()}}
    text = json.dumps(report, ensure_ascii=False, indent=2)
    deb.with_name(deb.stem + '-verification.json').write_text(text + '\n')
    print(text)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scheme', required=True, choices=['rootless', 'roothide'])
    parser.add_argument('--deb', required=True, type=Path)
    args = parser.parse_args()
    verify(args.deb, args.scheme)
