#!/usr/bin/env python3
"""Round-trip test for bwd2wld.

    roundtrip.py <wasm> <bwd2wld> <dir with MW2.PRJ> [file.bwd | file.mwm ...]
                 [-o workdir] [--skip name,name,...]

Every BWD in MW2.PRJ (and every BWD given on the command line or inside a
given .MWM) is decompiled with bwd2wld, reassembled with wasm and compared
byte for byte with the original.  A summary is printed; details for every
file that does not come back identical are written to <workdir>/report.txt.
"""
import os, sys, struct, subprocess, tarfile, shutil, collections
from concurrent.futures import ThreadPoolExecutor

def prj_bwds(path):
    d = open(path, 'rb').read()
    dl = struct.unpack_from('<I', d, 0x10)[0] + 8
    dr = d[0xc:0xc + dl]
    types = {}
    for i in range(struct.unpack_from('<H', dr, 0xc)[0]):
        e = 0xe + i * 0x18
        types[dr[e:e + 4].rstrip(b'\0').decode('latin1')] = struct.unpack_from('<IIH', dr, e + 4)[:2] + (struct.unpack_from('<H', dr, e + 0x14)[0],)
    def get(t, i):
        off, sz, h = types[t]
        o, z = struct.unpack_from('<II', d, off + 0x16 + i * 8)
        return d[o + h:o + z] if z > h else None
    tab = get('TABL', 1)
    names = {}
    for i in range(struct.unpack_from('<h', tab, 8)[0]):
        e = tab[12 + i * 12:24 + i * 12]
        nm = bytes((-x) & 255 for x in e[:10]).split(b'\0')[0].decode('latin1')
        names[struct.unpack_from('<h', e, 10)[0]] = nm
    for i, nm in sorted(names.items(), key=lambda x: x[1].lower()):
        b = get('BWD', i)
        if b and b[:4] == b'BWD\0':
            yield nm.upper(), b

def needed_on_disk(b):
    """names WASM must find on disk to reproduce id -2 references"""
    out = []
    p = 12
    while p + 8 <= len(b):
        t = b[p:p + 4]; z = struct.unpack_from('<I', b, p + 4)[0]
        if z < 8: break
        if t == b'INCL' and struct.unpack_from('<h', b, p + 8)[0] == -2:
            out.append(b[p + 10:p + z].split(b'\0')[0].decode('latin1') + '.BWD')
        if t == b'GPS\0':
            if struct.unpack_from('<h', b, p + 10)[0] == -2:
                out.append(b[p + 0x24:p + 0x2d].split(b'\0')[0].decode('latin1') + '.BWD')
            if struct.unpack_from('<h', b, p + 8)[0] == -2:
                out.append(b[p + 0x2d:p + 0x36].split(b'\0')[0].decode('latin1') + '.MEK')
        p += z
    return out

def first_diff(a, b):
    """chunk tag and offset of the first difference"""
    n = min(len(a), len(b))
    i = next((k for k in range(n) if a[k] != b[k]), n)
    p = 12; tag = 'header'
    while p + 8 <= len(a):
        z = struct.unpack_from('<I', a, p + 4)[0]
        if z < 8 or p + z > i: 
            if p <= i: tag = a[p:p + 4].rstrip(b'\0').decode('latin1') + '+0x%x' % (i - p)
            break
        p += z
    return i, tag

def main():
    args = sys.argv[1:]
    work = 'rt_work'
    skip = set()
    if '--skip' in args:
        k = args.index('--skip'); skip = set(x.upper() for x in args[k + 1].split(',')); del args[k:k + 2]
    if '-o' in args:
        k = args.index('-o'); work = args[k + 1]; del args[k:k + 2]
    wasm, b2w, prjdir = [os.path.abspath(a) for a in args[:3]]
    extra = args[3:]
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    items = list(prj_bwds(os.path.join(prjdir, 'MW2.PRJ')))
    for f in extra:
        if f.lower().endswith('.mwm'):
            with tarfile.open(f) as t:
                for m in t.getmembers():
                    if m.name.lower().endswith('.bwd'):
                        items.append((os.path.basename(f).upper() + ':' + m.name.upper()[:-4], t.extractfile(m).read()))
        else:
            items.append((os.path.basename(f).upper()[:-4], open(f, 'rb').read()))
    items = [it for it in items if it[0] not in skip]

    def one(item):
        name, data = item
        safe = name.replace(':', '_')
        d = os.path.join(work, safe)
        os.makedirs(d)
        open(os.path.join(d, 'ORIG.BWD'), 'wb').write(data)
        for n in needed_on_disk(data):
            open(os.path.join(d, n), 'wb').write(b'')
        r1 = subprocess.run([b2w, '/p=' + prjdir, 'ORIG.BWD', 'X.WLD'], cwd=d, capture_output=True, text=True, errors='replace')
        r2 = subprocess.run([wasm, '/p=' + prjdir, 'X.WLD', 'NEW.BWD'], cwd=d, capture_output=True, text=True, errors='replace')
        try:
            new = open(os.path.join(d, 'NEW.BWD'), 'rb').read()
        except OSError:
            new = None
        if new == data:
            shutil.rmtree(d)
            return name, 'same', r1.returncode, ''
        if new is not None and len(new) == len(data):
            # resources added to MW2.PRJ after the BWD was built resolve to a
            # number now; allow exactly those 2-byte id fields to differ
            import re
            names = re.findall(r'"([^"]+)" was not in the project when this BWD was built', r1.stderr)
            names += re.findall(r'(?:chassis|mech) "([^"]+)" was not in the project', r1.stderr)
            names += re.findall(r'"([^"]+)" is (?:resource )?-?\d+ in the BWD', r1.stderr)
            allowed = set()
            for nm in names:
                key = nm.encode('latin1')
                for m in re.finditer(re.escape(key) + b'\0', data):
                    allowed.update((m.start() - 2, m.start() - 1))
                    # gp_spec keeps its ids away from the names
                    for off, idoff in ((0x24, 10), (0x2d, 8)):
                        c = m.start() - off
                        if c >= 0 and data[c:c + 4] == b'GPS\0':
                            allowed.update((c + idoff, c + idoff + 1))
            diffs = [k for k in range(len(data)) if data[k] != new[k]]
            if names and all(k in allowed for k in diffs):
                shutil.rmtree(d)
                return name, 'same-ids', r1.returncode, ''
        if new is None:
            return name, 'no output', r1.returncode, r1.stderr + r2.stdout
        i, tag = first_diff(data, new)
        return name, 'differs at %d (%s)' % (i, tag), r1.returncode, r1.stderr

    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = list(ex.map(one, items))
    ids = sum(1 for r in res if r[1] == 'same-ids')
    same = sum(1 for r in res if r[1] in ('same', 'same-ids'))
    with open(os.path.join(work, 'report.txt'), 'w') as f:
        for name, st, rc, msg in res:
            if st not in ('same', 'same-ids'):
                f.write('%s: %s (bwd2wld exit %d)\n%s\n' % (name, st, rc, msg.strip()))
    flagged = sum(1 for r in res if r[1] not in ('same', 'same-ids') and r[2] == 1)
    print('%d files: %d identical (%d only differ in ids of resources added to MW2.PRJ later), %d different (%d of them flagged by bwd2wld)'
          % (len(res), same, ids, len(res) - same, flagged))
    c = collections.Counter(r[1].split('(')[-1].split('+')[0] for r in res if r[1] not in ('same', 'same-ids'))
    if c:
        print('first difference by chunk:', dict(c.most_common()))
    return 0 if same == len(res) else 1

if __name__ == '__main__':
    sys.exit(main())
