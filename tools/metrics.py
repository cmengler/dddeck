#!/usr/bin/env python3
"""Code metrics for Deckbuddy, to compare before and after the refactor.
Usage: metrics.py <repo> [out.json]        needs: pip install lizard==1.26.2
       metrics.py --compare before.json after.json"""
import collections, json, os, re, sys

def compare(a, b):
    a, b = (json.load(open(p)) for p in (a, b))
    for k in a:
        x, y = a[k], b.get(k)
        d = f"{y - x:+g}" if isinstance(x, (int, float)) and isinstance(y, (int, float)) else ""
        print(f"{k:44} {x!s:>12} {y!s:>12} {d:>9}")

if sys.argv[1] == "--compare":
    compare(*sys.argv[2:4]); sys.exit()
import lizard
from lizard_ext.lizardduplicate import LizardExtension as Duplicates

R = os.path.abspath(sys.argv[1])
def walk(top):
    return sorted(os.path.relpath(os.path.join(d, f), R) for d, _, fs in os.walk(os.path.join(R, top))
                  for f in fs if f.endswith((".c", ".cpp", ".h")))
read = lambda f: open(os.path.join(R, f), encoding="utf-8", errors="replace").read()
def strip(s):  # code without comments; strings are kept
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'|//[^\n]*|/\*.*?\*/',
                  lambda m: m[0] if m[0][0] in "\"'" else "\n" * m[0].count("\n") or " ", s, flags=re.S)
generated = lambda f: bool(re.search(r"/fonts/|/icons\.c$", f))
src = walk("src")
gen = [f for f in src if generated(f)]
sim = [f for f in src if f.startswith("src/sim/") and f not in gen]
fw = [f for f in src if f not in gen and f not in sim]
ui = [f for f in fw if f.startswith(("src/ui", "src/features", "src/app"))]
test = walk("test")
lines = lambda fs: sum(read(f).count("\n") for f in fs)
code = lambda fs: sum(1 for f in fs for l in strip(read(f)).split("\n") if l.strip())
m = collections.OrderedDict()
for name, fs in (("firmware", fw), ("  of which UI", ui), ("simulator", sim), ("tests", test), ("generated fonts and icons", gen)):
    m[f"{name}: files"], m[f"{name}: lines"], m[f"{name}: code lines"] = len(fs), lines(fs), code(fs)
own = fw + sim
sizes = sorted(((read(f).count("\n"), f) for f in own + test), reverse=True)
m["largest file"] = f"{sizes[0][1]} ({sizes[0][0]})"
m["largest firmware file, lines"] = max(read(f).count("\n") for f in fw)
m["firmware files over 500 lines"] = sum(read(f).count("\n") > 500 for f in fw)

def functions(fs):
    paths = [os.path.join(R, f) for f in fs]
    return [x for r in map(lizard.analyze_file, paths) for x in r.function_list]
fns = functions(fw)
m["firmware functions"] = len(fns)
m["longest firmware function, lines"] = max(x.length for x in fns)
m["firmware functions over 60 lines"] = sum(x.length > 60 for x in fns)
m["firmware functions, complexity over 15"] = sum(x.cyclomatic_complexity > 15 for x in fns)
m["average complexity"] = round(sum(x.cyclomatic_complexity for x in fns) / len(fns), 2)
dup = Duplicates()
list(lizard.analyze_files([os.path.join(R, f) for f in fw + sim], exts=lizard.get_extensions([]) + [dup]))
blocks = list(dup.get_duplicates())
m["duplicated blocks, firmware and simulator"] = len(blocks)
m["duplicate rate, percent"] = round(100 * dup.duplicate_rate(), 2)

have = set(src)
inc = collections.defaultdict(set)
for f in src:
    for i in re.findall(r'^\s*#\s*include\s+["<]([^">]+)[">]', read(f), re.M):
        for c in (os.path.normpath(os.path.join(os.path.dirname(f), i)), "src/" + i):
            if c in have:
                inc[f].add(c); break
unit = lambda f: re.sub(r"\.(h|cpp|c)$", "", f)
graph = collections.defaultdict(set)
for f in src:
    for t in inc[f]:
        if unit(t) != unit(f): graph[unit(f)].add(unit(t))
def reach(a):
    seen, todo = set(), [a]
    while todo:
        for y in graph.get(todo.pop(), ()):
            if y not in seen: seen.add(y); todo.append(y)
    return seen
r = {u: reach(u) for u in list(graph)}
loops = {frozenset(v for v in r if v in r[u] and u in r[v]) for u in r if u in r[u]}
m["module cycles"] = len(loops)
m["modules inside a cycle"] = sum(map(len, loops))
screens = [f for f in ui if not re.search(r"(^|/)theme\.h$|/components/", f)]
body = "\n".join(strip(read(f)) for f in screens)
m["colour codes typed outside the theme"] = len(re.findall(r"\b0x[0-9A-Fa-f]{6}\b", body))
m["direct font choices outside the theme"] = len(re.findall(r"\bsora_font\(|\blv_font_montserrat_\d+|\b(?:words|text)\([^;\n]*?\b(?:400|600|700), \d", body))
m["LVGL style calls outside components"] = len(re.findall(r"\blv_obj_set_style_\w+\(", body))
m["test cases"] = sum(len(re.findall(r"\bRUN_TEST\(", strip(read(f)))) for f in test)
for k, v in m.items(): print(f"{k:44} {v!s:>12}")
if len(sys.argv) > 2: json.dump(m, open(sys.argv[2], "w"), indent=2)
