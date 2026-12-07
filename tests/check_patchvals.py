#!/usr/bin/env python3
"""check_patchvals.py - the all-patches d2pad DLL must equal each one-patch DLL.

    python tests/check_patchvals.py build/dev/ijl11.dll build/113c/dev/ijl11.dll [build/113d/dev/ijl11.dll ...]
    python tests/check_patchvals.py --dump text.bin build/113c/dev/ijl11.dll

For every one-patch DLL (scripts/build.sh --patch <p>): take the all-patches DLL,
select the row with the same patch name and rewrite every recorded patch-value site
exactly as pt_apply (src/inc/patch.inc) does at start-up, then compare it with the
one-patch DLL section by section. Everything except the patch table section .d2pt
(rows, site list, version string) must be byte-identical, and the base relocations
must be the same outside .d2pt. So the DLL that runs in game P is, instruction for
instruction, the DLL built for P alone with plain values (src/inc/patchval.inc).
Both DLLs must be built in the same mode (release / dev) and with the same BUILD_YMD.
--dump: text.bin is what the all-patches dev DLL itself wrote after its rewrite in a
running process (D2PAD_DUMP_TEXT, tests/stage.sh); it must equal the one-patch DLL's
.text. Standard library only. Exit 0 = all equal.
"""
import os, re, struct, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))


def tab_consts():
    t = open(os.path.join(ROOT, 'src', 'inc', 'patch_tab.inc'), encoding='utf-8').read()
    nids = int(re.search(r'^PT_NIDS = (\d+)', t, re.M).group(1))
    ntext = int(re.search(r'^PT_NTEXT = (\d+)', t, re.M).group(1))
    return nids, ntext


class PE:
    def __init__(self, path):
        self.path = path
        self.b = bytearray(open(path, 'rb').read())
        b = self.b
        pe = struct.unpack_from('<I', b, 0x3C)[0]
        assert b[pe:pe + 4] == b'PE\0\0', path
        nsec = struct.unpack_from('<H', b, pe + 6)[0]
        optsz = struct.unpack_from('<H', b, pe + 20)[0]
        opt = pe + 24
        self.base = struct.unpack_from('<I', b, opt + 28)[0]
        self.secs = {}
        for i in range(nsec):
            o = opt + optsz + 40 * i
            name = b[o:o + 8].rstrip(b'\0').decode()
            vsz, va, rsz, roff = struct.unpack_from('<IIII', b, o + 8)
            self.secs[name] = (va, vsz, roff, rsz)

    def off(self, rva):
        for va, vsz, roff, rsz in self.secs.values():
            if va <= rva < va + max(vsz, rsz):
                if rva - va >= rsz:
                    raise ValueError('rva %X is in uninitialised data' % rva)
                return roff + rva - va
        raise ValueError('rva %X outside the sections' % rva)

    def d(self, rva):
        return struct.unpack_from('<I', self.b, self.off(rva))[0]

    def va2rva(self, va):
        return va - self.base

    def cstr(self, va):
        o = self.off(self.va2rva(va))
        return self.b[o:self.b.index(0, o)].decode('latin-1')

    def sec_bytes(self, name):
        va, vsz, roff, rsz = self.secs[name]
        data = bytes(self.b[roff:roff + min(vsz, rsz)])
        return data + b'\0' * (vsz - len(data))

    def relocs(self):
        if '.reloc' not in self.secs:
            return set()
        va, vsz, roff, rsz = self.secs['.reloc']
        out, o, end = set(), roff, roff + vsz
        while o + 8 <= end:
            page, size = struct.unpack_from('<II', self.b, o)
            if size < 8:
                break
            for k in range(8, size, 2):
                e = struct.unpack_from('<H', self.b, o + k)[0]
                if e >> 12:
                    out.add((page + (e & 0xFFF), e >> 12))
            o += size
        return out

    def table(self, nids, ntext):
        va = self.secs['.d2pt'][0]
        rows_va, known_va, fix_va, nfix, ver_va, supp_va = [self.d(va + 4 * i) for i in range(6)]
        rows = {}
        r = self.va2rva(rows_va)
        while True:
            row_va = self.d(r)
            if not row_va:
                break
            rr = self.va2rva(row_va)
            name = self.cstr(self.d(rr))
            vals = [self.d(rr + 24 + 4 * ntext + 4 * i) for i in range(nids)]
            rows[name] = vals
            r += 4
        fix = [(self.d(self.va2rva(fix_va) + 8 * i), self.d(self.va2rva(fix_va) + 8 * i + 4)) for i in range(nfix)]
        return rows, fix, self.cstr(ver_va)


def check_dump(dump, path):
    d = open(dump, 'rb').read() if os.path.exists(dump) else b''
    one = PE(path)
    t = one.sec_bytes('.text')
    if len(d) < 8:
        print('FAIL %s: no dump written (d2pad did not select the patch?)' % dump)
        return 1
    # undo the loader's relocation: dword 0 is where d2pad was loaded
    delta = (struct.unpack_from('<I', d, 0)[0] - one.base) & 0xFFFFFFFF
    d = bytearray(d[4:])
    tva = one.secs['.text'][0]
    for rva, typ in one.relocs():
        o = rva - tva
        if typ == 3 and 0 <= o <= len(d) - 4:
            v = struct.unpack_from('<I', d, o)[0]
            struct.pack_into('<I', d, o, (v - delta) & 0xFFFFFFFF)
    if len(d) > len(t) or len(t) - len(d) > 16:
        print('FAIL %s: %d bytes, %s .text has %d' % (dump, len(d), path, len(t)))
        return 1
    n = sum(1 for a, b in zip(d, t) if a != b)
    if n:
        first = next(i for i, (a, b) in enumerate(zip(d, t)) if a != b)
        print('FAIL %s: %d bytes differ from %s .text (first at +%X)' % (dump, n, path, first))
        return 1
    print('OK   %s: the .text d2pad rewrote in memory equals %s .text (%d bytes)' % (dump, path, len(d)))
    return 0


def main():
    if len(sys.argv) == 4 and sys.argv[1] == '--dump':
        return check_dump(sys.argv[2], sys.argv[3])
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    nids, ntext = tab_consts()
    allp = PE(sys.argv[1])
    rows, fix, ver = allp.table(nids, ntext)
    print('all-patches DLL %s: %s; rows %s; %d patch-value sites'
          % (sys.argv[1], ver, ', '.join(rows), len(fix)))
    if not fix:
        print('ERROR: no patch-value sites: not an all-patches build?')
        return 1
    bad = 0
    for path in sys.argv[2:]:
        one = PE(path)
        orows, ofix, over = one.table(nids, ntext)
        if len(orows) != 1 or ofix:
            print('ERROR: %s is not a one-patch build (%d rows, %d sites)' % (path, len(orows), len(ofix)))
            bad += 1
            continue
        name = next(iter(orows))
        if name not in rows:
            print('ERROR: %s is for %s, the all-patches DLL has no such row' % (path, name))
            bad += 1
            continue
        if orows[name] != rows[name]:
            print('ERROR: %s: the %s row values differ from the all-patches row' % (path, name))
            bad += 1
        img = PE(sys.argv[1])               # fresh copy, rewritten for this patch
        vals = rows[name]
        for rva, sent in fix:
            o = img.off(rva)
            cur = struct.unpack_from('<I', img.b, o)[0]
            if cur != sent:
                print('ERROR: site %X holds %08X, recorded sentinel %08X' % (rva, cur, sent))
                bad += 1
                continue
            pid = (sent >> 16) & 0xFF
            add = (sent & 0xFFFF) - 0x8000
            struct.pack_into('<I', img.b, o, (vals[pid] + add) & 0xFFFFFFFF)
        diffs = []
        names = sorted(set(img.secs) | set(one.secs))
        for s in names:
            if s in ('.d2pt', '.reloc'):
                continue
            if s not in img.secs or s not in one.secs:
                diffs.append('section %s only in one of them' % s)
                continue
            if img.secs[s][0] != one.secs[s][0]:
                diffs.append('section %s at RVA %X vs %X' % (s, img.secs[s][0], one.secs[s][0]))
                continue
            a, b = img.sec_bytes(s), one.sec_bytes(s)
            if len(a) != len(b):
                diffs.append('section %s size %X vs %X' % (s, len(a), len(b)))
            n = 0
            for i in range(min(len(a), len(b))):
                if a[i] != b[i]:
                    if n < 8:
                        diffs.append('section %s RVA %X: %02X vs %02X' % (s, img.secs[s][0] + i, a[i], b[i]))
                    n += 1
            if n > 8:
                diffs.append('section %s: %d differing bytes in all' % (s, n))
        if '.d2pt' in img.secs and '.d2pt' in one.secs and img.secs['.d2pt'][0] != one.secs['.d2pt'][0]:
            diffs.append('.d2pt at RVA %X vs %X' % (img.secs['.d2pt'][0], one.secs['.d2pt'][0]))

        def outside(pe):
            va, vsz = pe.secs['.d2pt'][:2]
            return {r for r in pe.relocs() if not va <= r[0] < va + vsz}
        ra, rb = outside(img), outside(one)
        if ra != rb:
            diffs.append('base relocations differ outside .d2pt: %d only in all, %d only in one'
                         % (len(ra - rb), len(rb - ra)))
        if diffs:
            bad += 1
            print('FAIL %s (%s):' % (path, name))
            for x in diffs[:40]:
                print('   ', x)
        else:
            print('OK   %s (%s): identical to the all-patches DLL rewritten for %s (%d sites); '
                  'sections %s' % (path, name, name, len(fix),
                                   ', '.join(s for s in names if s not in ('.d2pt', '.reloc'))))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
