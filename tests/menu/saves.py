#!/usr/bin/env python3
"""Saves of older versions on this one: python3 -I tests/menu/saves.py <new, empty folder> <version>... (git names, as v1.4.3)
Each older version writes outfits, characters and bodies of Lucia, Jason and a ped of your own through its own menu; that version and this
one then load every one of them. The two must end up in the same clothes, down to the last piece, and leave the files alone."""
import collections, os, subprocess, sys, threading
ROOT = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
work = os.path.abspath(sys.argv[1])
os.makedirs(work)  # a new one each time: nothing is ever removed


def build(source, name):  # with saves_tests.inc in it
    d = source + '/tests/menu'
    before = os.path.exists(source + '/menu/engine/src/obm_engine.h')  # from before the mod's new name (2.0.0 beta 36)
    words = (lambda t: t.replace('SolaceVI', 'OutfitBodyManager').replace('SVI_', 'OBM_')) if before else (lambda t: t)
    if source != ROOT:
        open(d + '/saves_tests.inc', 'w').write(words(open(ROOT + '/tests/menu/saves_tests.inc').read()))
    m = open(d + '/menu_test.cpp').read()
    if 'saves_tests.inc' not in m:
        at = '#include "realped_tests.inc"\n'
        if at not in m:
            at = '    for (const std::string& f : made) remove(f.c_str());\n    for (const char* f : {"ld-anna.json"'
        assert m.count(at) == 1
        m = m.replace(at, '#include "saves_tests.inc"\n' + at)
        if '#include <filesystem>' not in m:
            m = '#include <filesystem>\n' + m
        open(d + '/menu_test.cpp', 'w').write(m)
    r = d + '/realped_tests.inc'
    if os.path.exists(r) and 'saves_tests.inc' not in open(r).read():
        t = open(r).read()
        at = '        *faces::realOn() = false;\n        weatherfix::simMission = -1;\n'
        assert t.count(at) == 1
        open(r, 'w').write(t.replace(at, words('#define SVI_SAVES_OWN\n#include "saves_tests.inc"\n#undef SVI_SAVES_OWN\n') + at))
    with open(f'{work}/{name}.log', 'w') as log:
        subprocess.run(['sh', d + '/run.sh', f'{work}/{name}'], stdout=log, stderr=log)
    assert os.path.exists(f'{work}/{name}/menu_test'), open(f'{work}/{name}.log').read()[-2000:]


def go(name, what, saves):
    run = f'{saves}/{what}-{name}'
    os.makedirs(run + '/root/mods'), os.makedirs(run + '/frames')
    env = dict(os.environ, SVI_SAVES=what, SVI_SAVES_BY=name, SVI_SAVES_DIR=saves, SVI_TEST_FRAMES=run + '/frames', SVI_TEST_ROOT=run + '/root/')
    env.update({k.replace('SVI_', 'OBM_'): v for k, v in env.items() if k.startswith('SVI_')})  # as versions before the new name ask for them
    with open(run + '.log', 'w') as log:
        subprocess.run([f'{work}/{name}/menu_test'], stdout=log, stderr=log, env=env)


def rows(path):
    return [line.rstrip('\n').split('\t') for line in open(path)]


build(ROOT, 'now')
bad = False
for v in sys.argv[2:]:
    source, saves = f'{work}/source-{v}', f'{work}/saves-{v}'
    os.makedirs(source), os.makedirs(saves)
    tar = subprocess.run(['git', '-C', ROOT, 'archive', v], stdout=subprocess.PIPE, check=True).stdout
    subprocess.run(['tar', 'x', '-C', source], input=tar, check=True)
    build(source, v)
    go(v, 'write', saves)
    both = [threading.Thread(target=go, args=(n, 'read', saves)) for n in (v, 'now')]
    [t.start() for t in both], [t.join() for t in both]
    was = {r[0]: r for r in rows(saves + '/written.txt')}
    old, new = ({(r[0], r[1]): r for r in rows(f'{saves}/read-by-{n}.txt')} for n in (v, 'now'))
    # (an outfit of Lucia's on a ped of your own: a version before them can't say how that was)
    alone = [k for k in new if k[1] == 'theirs' and not any(o[1] == 'theirs' for o in old)]
    differ = [k for k in sorted(set(old) | set(new)) if k not in alone and (k not in old or k not in new or old[k][2:] != new[k][2:])]
    for k in differ:
        print('  differs:', k, '\n    then', old.get(k, [])[2:], '\n    now ', new.get(k, [])[2:])
    touched = [k for k in new if new[k][4] != 'file same']
    kinds = collections.Counter(f'{r[1]} {r[2]}' for r in was.values())
    whole = [r[2] == was[k[0]][4] for k, r in new.items() if was[k[0]][2] == 'both']
    print(f"{v}: {len(was)} saves ({', '.join(f'{n} {k}' for k, n in sorted(kinds.items()))}), loaded {len(new)} times: {len(differ)} differ from {v} itself, "
          f"{len(touched)} files changed; characters with exactly what was on when they were saved: {sum(whole)} of {len(whole)}", flush=True)
    for k, r in new.items():
        if was[k[0]][2] == 'both' and r[2] != was[k[0]][4]:
            a, b = set(was[k[0]][4].split()), set(r[2].split())
            print('  not all of it:', *k, '- missing', *sorted(a - b), '- more', *sorted(b - a))
    bad = bad or bool(differ or touched or not new)
sys.exit(bad)
