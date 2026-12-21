#!/usr/bin/env python3
# Genera generated/allgames.h: la lista de TODOS los juegos de todas las familias,
# para que cualquier ELF pueda mostrar la lista completa y saber que ELF carga cada juego.
# Uso: mkallgames.py salida.h blacklist.txt fam1:dir1,dir2 fam2:dir ...
import sys, os, re, glob

out, blfile = sys.argv[1], sys.argv[2]
fams = []
for a in sys.argv[3:]:
    f, d = a.split(':', 1)
    fams.append((f, d.split(',')))
black = set(open(blfile).read().split())

def strip_comments(t):
    t = re.sub(r'/\*.*?\*/', '', t, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    return t

tok = re.compile(r'\s*(L?"(?:[^"\\]|\\.)*"|[^,]*?)\s*(?:,|$)', re.S)

def fields(body):
    # separa por comas respetando cadenas
    res, i = [], 0
    while i < len(body):
        m = tok.match(body, i)
        if not m or m.end() == i:
            break
        res.append(m.group(1).strip())
        i = m.end()
    return res

def cstr(v):
    v = v.strip()
    if v.startswith('L'):
        v = v[1:]
    if v.startswith('"'):
        s = v[1:-1]
        s = s.split('\\0')[0]
        return s
    return None

games = {}
for fi, (fam, dirs) in enumerate(fams):
    files = []
    for d in dirs:
        files += sorted(glob.glob(os.path.join(d, 'd_*.cpp')))
    files = [f for f in files if f not in black]
    todo = list(files)
    seen = set()
    while todo:
        fn = todo.pop(0)
        if fn in seen or not os.path.exists(fn):
            continue
        seen.add(fn)
        txt = strip_comments(open(fn, encoding='latin-1').read())
        for inc in re.findall(r'#include\s+"(d_\w*\.h)"', txt):
            todo.append(os.path.join(os.path.dirname(fn), inc))
        for m in re.finditer(r'struct\s+BurnDriver([DX]?)\s+(\w+)\s*=\s*\{(.*?)\};', txt, re.S):
            if m.group(1):
                continue
            f = fields(m.group(3))
            if len(f) < 14:
                continue
            name = cstr(f[0])
            if not name:
                continue
            flags = f[13]
            hw = f[15] if len(f) > 15 else ''
            if 'BDF_BOARDROM' in flags:
                continue
            g = dict(name=name, parent=cstr(f[1]) or '', board=cstr(f[2]) or '',
                     year=cstr(f[4]) or '', full=cstr(f[5]) or name,
                     manu=cstr(f[7]) or '', sys=cstr(f[8]) or '',
                     working=('BDF_GAME_WORKING' in flags or flags.strip() == '1'),
                     fam=fi)
            games.setdefault(name, g)

lst = sorted(games.values(), key=lambda g: g['full'].lower())
with open(out, 'w') as o:
    o.write('/* generado por ps2/mkallgames.py: no editar */\n')
    o.write('static const char *const all_fam_names[] = {%s};\n' % ', '.join('"%s"' % f for f, _ in fams))
    o.write('#define ALL_FAM_COUNT %d\n' % len(fams))
    o.write('#define ALL_GAME_COUNT %d\n' % len(lst))
    o.write('static const AllGame all_games[ALL_GAME_COUNT] = {\n')
    for g in lst:
        o.write('{"%s","%s","%s","%s","%s","%s","%s",%d,%d},\n' % (
            g['name'], g['parent'], g['board'], g['full'], g['year'], g['manu'], g['sys'],
            g['fam'], 1 if g['working'] else 0))
    o.write('};\n')
print('%d juegos' % len(lst), file=sys.stderr)
