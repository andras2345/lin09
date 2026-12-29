#!/usr/bin/python3
"""Print the packages of the given comps groups or environments (used to plan the image)."""
import sys, xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
G = {g.findtext('id'): g for g in root.iter('group')}
E = {e.findtext('id'): e for e in root.iter('environment')}
def show(gid):
    g = G[gid]; by = {}
    for p in g.iter('packagereq'):
        by.setdefault(p.get('type'), []).append(p.text + (f"[if {p.get('requires')}]" if p.get('requires') else ''))
    print(f"## {gid}")
    for t in ('mandatory', 'default', 'conditional', 'optional'):
        if t in by and (t != 'optional' or '-o' in sys.argv): print(f"  {t}: {' '.join(sorted(by[t]))}")
for a in sys.argv[2:]:
    if a.startswith('-'): continue
    if a in E:
        e = E[a]
        print(f"# environment {a}")
        for g in e.find('grouplist'): show(g.text)
        print('  optional groups:', ' '.join(g.text for g in e.find('optionlist')) if e.find('optionlist') is not None else '')
    else: show(a)
