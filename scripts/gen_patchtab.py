#!/usr/bin/env python3
"""gen_patchtab.py - build src/inc/patch_tab.inc from the patch files src/patch/*.inc.

The patch files stay the single source of truth for every patch-specific value.
This script turns them into the tables one d2pad DLL uses to support all of them:

  * a value that is the same in every patch file stays an assembly-time constant
    (structure offsets, table sizes ...): checked here, emitted once;
  * a value that differs becomes a *patch value* with an id. In the all-patches
    build (PATCH=all, the default) the symbol is a sentinel 4Dii8000h (ii = id);
    every source line that uses it is marked 'pv' (src/inc/patchval.inc), which
    records where the sentinel sits. patch_identify writes the running patch's
    value (+ the addend the line added) over each recorded sentinel once, before
    any other d2pad code touches the game. In a one-patch build (PATCH=113c ...)
    the symbols are that patch's plain values and nothing is rewritten;
  * text symbols ('...' strings: PATCH_NAME, TXT_*, MOD_*) become one-byte log
    escapes that logf expands to the running patch's text;
  * the identity (Game.exe FileVersion, the modules checked at start-up, the
    module model PATCH_ONE_EXE) becomes one row per patch.

Usage (from anywhere):
    python scripts/gen_patchtab.py           write src/inc/patch_tab.inc
    python scripts/gen_patchtab.py --check   exit 1 if the file is out of date
The output is committed, so a plain fasm build needs no Python; scripts/build.sh
compares the input hashes in its header with the patch files and refuses a stale
table.
"""
import hashlib, os, re, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
PATCH_DIR = os.path.join(ROOT, 'src', 'patch')
OUT = os.path.join(ROOT, 'src', 'inc', 'patch_tab.inc')

SENT_HI = 0x4D          # sentinel: 4Dh, id, 8000h + addend (src/inc/patchval.inc)
ESC_TEXT = 0x10         # text escapes 10h.. (logf); 1Fh = hex of a patch value
# identity / model symbols: row fields, not sentinels
ROW_SYMS = ('PATCH_NAME', 'PATCH_GAMEVER_MS', 'PATCH_GAMEVER_LS', 'PATCH_ONE_EXE')
SKIP_SYMS = ('PATCH_FILE_OK',)


def die(msg):
    sys.stderr.write('gen_patchtab: ERROR: %s\n' % msg)
    sys.exit(1)


def parse_num(tok, where):
    t = tok.strip()
    m = re.fullmatch(r'([0-9][0-9A-Fa-f]*)[hH]', t)
    if m:
        return int(m.group(1), 16)
    if re.fullmatch(r'[0-9]+', t):
        return int(t)
    die('%s: not a plain number: %r' % (where, tok))


def parse_patch(path):
    """-> (ordered list of (name, kind, value)), modules list"""
    syms, mods = [], []
    in_macro = False
    for n, raw in enumerate(open(path, encoding='utf-8'), 1):
        where = '%s:%d' % (os.path.basename(path), n)
        line = raw.split(';', 1)[0].rstrip()
        if re.match(r'^\s*macro\s+patch_early_modules\b', line):
            in_macro = True
            continue
        if in_macro:
            if line.strip() == '}':
                in_macro = False
                continue
            m = re.match(r"^\s*pmod\s+'([^']+)'\s*,\s*([^,]+),\s*([^,]+)$", line)
            if m:
                mods.append((m.group(1), parse_num(m.group(2), where), parse_num(m.group(3), where)))
            elif line.strip():
                die('%s: unexpected line in patch_early_modules: %r' % (where, line))
            continue
        m = re.match(r'^([A-Za-z_][A-Za-z0-9_]*)\s*(=|equ)\s*(.+)$', line)
        if not m:
            if re.match(r'^\S', line):
                die('%s: unexpected line: %r' % (where, line))
            continue
        name, op, val = m.group(1), m.group(2), m.group(3).strip()
        if name in SKIP_SYMS:
            continue
        if val.startswith("'"):
            if not re.fullmatch(r"'[^']*'", val):
                die('%s: bad string %r' % (where, val))
            syms.append((name, 'str', val[1:-1]))
        elif op == 'equ' and ',' in val:
            syms.append((name, 'list', tuple(parse_num(x, where) for x in val.split(','))))
        else:
            v = parse_num(val, where)
            if not 0 <= v <= 0xFFFFFFFF:
                die('%s: %s does not fit a dword' % (where, name))
            syms.append((name, 'num', v))
    if not mods:
        die('%s: no patch_early_modules' % path)
    return syms, mods


def asmhex(v, width=0):
    s = '%0*Xh' % (width, v)
    return '0' + s if s[0] in 'ABCDEF' else s


def asmstr(s):
    return "'" + s + "'"


def dec5(v):
    return '%05d' % v


def main():
    check = '--check' in sys.argv[1:]
    files = sorted(f for f in os.listdir(PATCH_DIR) if f.endswith('.inc'))
    if not files:
        die('no patch files in src/patch')
    patches = []        # (key, syms dict, order, mods, sha)
    order0 = None
    for f in files:
        path = os.path.join(PATCH_DIR, f)
        data = open(path, 'rb').read()
        syms, mods = parse_patch(path)
        order = [s[0] for s in syms]
        if order0 is None:
            order0 = order
        elif order != order0:
            a, b = set(order0), set(order)
            die('%s: symbols differ from %s (missing %s, extra %s, or a different order)'
                % (f, files[0], sorted(a - b), sorted(b - a)))
        d = {s[0]: (s[1], s[2]) for s in syms}
        if len(d) != len(syms):
            die('%s: a symbol is defined twice' % f)
        patches.append((f[:-4], d, mods, hashlib.sha256(data).hexdigest()))
    keys = [p[0] for p in patches]
    for k in keys:
        if not re.fullmatch(r'[0-9a-z]+', k):
            die('patch file name %r: use [0-9a-z] only' % k)
    for r in ROW_SYMS:
        if r not in order0:
            die('%s missing from the patch files' % r)

    # --- classify ---
    consts, pvals = [], []                   # pvals: (name, kind, [ids], [values per patch])
    texts = [('PATCH_NAME', [p[1]['PATCH_NAME'][1] for p in patches])]   # also a row field
    next_id = [0]

    def new_id():
        i = next_id[0]
        if i == SENT_HI:                     # never id 4Dh: see src/inc/patchval.inc
            i += 1
        next_id[0] = i + 1
        if i > 0xFF:
            die('more than 255 patch values')
        return i

    for name in order0:
        if name in ROW_SYMS:
            continue
        kinds = {p[1][name][0] for p in patches}
        if len(kinds) != 1:
            die('%s: a string in one patch file, a number in another' % name)
        kind = kinds.pop()
        vals = [p[1][name][1] for p in patches]
        if kind == 'str':
            texts.append((name, vals))
        elif kind == 'list':
            if len({len(v) for v in vals}) != 1:
                die('%s: lists of different length' % name)
            if all(v == vals[0] for v in vals):
                consts.append((name, 'list', vals[0]))
            else:
                ids = [new_id() for _ in vals[0]]
                pvals.append((name, 'list', ids, vals))
        else:
            if all(v == vals[0] for v in vals):
                consts.append((name, 'num', vals[0]))
            else:
                pvals.append((name, 'num', [new_id()], [[v] for v in vals]))
    nids = next_id[0]

    # derived text: the movie hook's function in log lines (gamecall.inc db_moviefn did this)
    def moviefn(p):
        one = p[1]['PATCH_ONE_EXE'][1]
        o = p[1]['ORD_GFX_PLAYMOVIE'][1]
        return ('Game.exe+%06X' % o) if one else ('D2gfx #' + dec5(o))
    texts.append(('TXT_MOVIEFN', [moviefn(p) for p in patches]))
    if len(texts) > 0x1F - ESC_TEXT:
        die('too many text symbols for the log escapes 10h..1Eh')
    for name, vals in texts:
        for v in vals:
            if '%' in v or any(ord(c) < 32 or ord(c) > 126 for c in v):
                die('%s: text %r must be plain ASCII without %%' % (name, v))

    # 1.13 module model: real DLL file names (MOD_*), equal in every one-DLL patch
    dll_names = []
    for name, vals in texts:
        if not name.startswith('MOD_'):
            continue
        multi = [v for p, v in zip(patches, vals) if p[1]['PATCH_ONE_EXE'][1] == 0]
        if multi and any(v != multi[0] for v in multi):
            die('%s: the one-DLL patches use different file names %r' % (name, multi))
        if multi:
            dll_names.append(('DLL_' + name[4:], multi[0]))

    # --- emit ---
    o = []
    w = o.append
    w('; patch_tab.inc - GENERATED by scripts/gen_patchtab.py from src/patch/*.inc. DO NOT EDIT:')
    w('; change the patch file, then run  python scripts/gen_patchtab.py  (scripts/build.sh refuses')
    w('; a table whose input hashes below do not match the patch files).')
    for k, p in zip(keys, patches):
        w('; input %s.inc sha256 %s' % (k, p[3]))
    w(';')
    w('; Build modes (fasm -d PATCH=...): all (default) = one DLL for every patch below; the')
    w('; patch values are sentinels, rewritten at start-up (src/inc/patchval.inc). <patch> =')
    w('; a DLL for that patch only, with plain values (developer tool / oracle).')
    w('')
    w('PT_NIDS = %d               ; patch value ids 0..PT_NIDS-1 (id %02Xh unused)' % (nids, SENT_HI))
    w('PT_NTEXT = %d              ; text escapes %02Xh..%02Xh' % (len(texts), ESC_TEXT, ESC_TEXT + len(texts) - 1))
    w('PT_NPATCH_ALL = %d' % len(keys))
    w('')
    w('; ---------------------------------------------------------------------------')
    w('; the same in every patch file (checked by the generator): plain constants')
    w('; ---------------------------------------------------------------------------')
    for name, kind, v in consts:
        if kind == 'list':
            w('%-24s equ %s' % (name, ', '.join(asmhex(x) for x in v)))
        else:
            w('%-24s = %s' % (name, asmhex(v)))
    w('')
    w('; file names of the game DLLs in the one-DLL patches (PATCH_ONE_EXE = 0); the')
    w('; one-exe patches never ask for them (gm_module returns the exe)')
    for name, v in dll_names:
        w('%-24s equ %s' % (name, asmstr(v)))
    w('')
    w('; ---------------------------------------------------------------------------')
    w('; patch text: one-byte escapes inside log formats, expanded by logf')
    w('; ---------------------------------------------------------------------------')
    for i, (name, vals) in enumerate(texts):
        w('%-24s equ %02Xh  ; %s' % (name, ESC_TEXT + i, ' / '.join('%s %r' % (k, v) for k, v in zip(keys, vals))))
    w('')
    w('; ---------------------------------------------------------------------------')
    w('; patch values: PVID_<name> = id (both modes)')
    w('; ---------------------------------------------------------------------------')
    for name, kind, ids, vals in pvals:
        if kind == 'list':
            for j, i in enumerate(ids):
                w('PVID_%s_%d = %d' % (name, j, i))
        else:
            w('%-28s = %3d  ; %s' % ('PVID_' + name, ids[0],
                                    ' '.join('%s %s' % (k, asmhex(v[0])) for k, v in zip(keys, vals))))
    w('')

    def sent(i):
        return (SENT_HI << 24) | (i << 16) | 0x8000

    w('match =all, PATCH {')
    w('PT_ONE_PATCH = 0')
    for k in keys:
        w('PT_ROW_%s = 1' % k)
    w("PT_SUPPORTED equ '%s'" % ', '.join(p[1]['PATCH_NAME'][1] for p in patches))
    for name, kind, ids, vals in pvals:
        if kind == 'list':
            w('%-24s equ %s' % (name, ', '.join(asmhex(sent(i)) for i in ids)))
        else:
            w('%-24s = %s' % (name, asmhex(sent(ids[0]))))
    w('}')
    for pi, k in enumerate(keys):
        w('match =%s, PATCH {' % k)
        w('PT_ONE_PATCH = 1')
        for k2 in keys:
            w('PT_ROW_%s = %d' % (k2, 1 if k2 == k else 0))
        w("PT_SUPPORTED equ '%s'" % patches[pi][1]['PATCH_NAME'][1])
        for name, kind, ids, vals in pvals:
            if kind == 'list':
                w('%-24s equ %s' % (name, ', '.join(asmhex(x) for x in vals[pi])))
            else:
                w('%-24s = %s' % (name, asmhex(vals[pi][0])))
        w('}')
    w('')
    w('; ---------------------------------------------------------------------------')
    w('; rows: one per patch this build supports (section .d2pt, patchval.inc pt_tables).')
    w('; Row layout: PTR_* in src/inc/patchval.inc.')
    w('; ---------------------------------------------------------------------------')
    w('macro pt_rows {')
    w('pt_rowlist:')
    for k in keys:
        w(' if PT_ROW_%s' % k)
        w('        dd pt_row_%s' % k)
        w(' end if')
    w('        dd 0')
    for pi, (k, p) in enumerate(zip(keys, patches)):
        d, mods = p[1], p[2]
        w(' if PT_ROW_%s' % k)
        w('pt_row_%s:' % k)
        w('        dd pt_s_%s_name, %s, %s ; name, Game.exe FileVersion MS / LS'
          % (k, asmhex(d['PATCH_GAMEVER_MS'][1], 8), asmhex(d['PATCH_GAMEVER_LS'][1], 8)))
        w('        dd %d, pt_m_%s, %d ; PATCH_ONE_EXE, start-up modules, count' % (d['PATCH_ONE_EXE'][1], k, len(mods)))
        w('        dd ' + ', '.join('pt_s_%s_%d' % (k, i) for i in range(len(texts))) + ' ; texts')
        vals = [0] * nids
        for name, kind, ids, pv in pvals:
            for i, v in zip(ids, pv[pi]):
                vals[i] = v
        for j in range(0, nids, 8):
            w('        dd ' + ', '.join(asmhex(v, 8) for v in vals[j:j + 8]))
        w('pt_m_%s:' % k)
        for mn, ts, img in mods:
            w('        pmod %s, %s, %s' % (asmstr(mn), asmhex(ts, 8), asmhex(img, 8)))
        w("pt_s_%s_name db %s, 0" % (k, asmstr(d['PATCH_NAME'][1])))
        for i, (name, vals_t) in enumerate(texts):
            w("pt_s_%s_%d db %s, 0" % (k, i, asmstr(vals_t[pi])))
        w(' end if')
    w('}')
    w('')
    w('; every Game.exe FileVersion of the patch files -> name (log only; all builds)')
    w('macro pt_known_list {')
    w('pt_known:')
    for k, p in zip(keys, patches):
        d = p[1]
        w('        dd %s, %s, pt_k_%s' % (asmhex(d['PATCH_GAMEVER_MS'][1], 8), asmhex(d['PATCH_GAMEVER_LS'][1], 8), k))
    w('        dd 0, 0, 0')
    for k, p in zip(keys, patches):
        w("pt_k_%s db %s, 0" % (k, asmstr(p[1]['PATCH_NAME'][1])))
    w('}')
    text = '\n'.join(o) + '\n'

    if check:
        cur = open(OUT, encoding='utf-8').read() if os.path.exists(OUT) else ''
        if cur != text:
            print('gen_patchtab: src/inc/patch_tab.inc is OUT OF DATE - run: python scripts/gen_patchtab.py')
            sys.exit(1)
        print('gen_patchtab: src/inc/patch_tab.inc is up to date')
        return
    with open(OUT, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(text)
    print('gen_patchtab: wrote src/inc/patch_tab.inc: %d patches (%s), %d constants, %d patch values '
          '(%d ids), %d texts' % (len(keys), ', '.join(keys), len(consts), len(pvals), nids, len(texts)))


if __name__ == '__main__':
    main()
