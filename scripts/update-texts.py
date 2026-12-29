#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Say what each update of Lin09's own packages changes, in the form that Lin09 Update and dnf read.

Usage: update-texts.py FOLDER > updateinfo.xml      (FOLDER has the packages of the update site)

The text of an update is the newest entry of its package's changelog, so write that for people who only use Lin09. An
entry with a line that begins with "Security:" makes it a security update. Add the file to the site before repomd.xml is
signed: modifyrepo_c --mdtype=updateinfo updateinfo.xml FOLDER/repodata
"""
import pathlib
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

REBUILT = 'Made again for new versions of the parts of the system that it uses. Nothing else has changed.'
FIELDS = ('name', 'epoch', 'version', 'release', 'arch', 'src', 'built', 'changes')
TAGS = '\x1f'.join(('%{name}', '%{epochnum}', '%{version}', '%{release}', '%{arch}', '%{sourcerpm}', '%{buildtime}',
                    '[%{changelogtext}\x1d]')) + '\x1e'


def packages(folder):
    """The packages in the folder, by the source that they were built from."""
    files = sorted(pathlib.Path(folder).glob('*.rpm'))
    if not files:
        sys.exit(f'{folder}: no packages')
    out = subprocess.run(['rpm', '-qp', '--nosignature', '--qf', TAGS, *files], check=True, stdout=subprocess.PIPE, text=True).stdout
    sources = {}
    for file, line in zip(files, out.split('\x1e'), strict=False):
        package = dict(zip(FIELDS, line.split('\x1f'), strict=True), filename=file.name)
        sources.setdefault(package['src'], []).append(package)
    return sources


def text_of(package):
    # a rebuild without changes has a second number: Release 5.12
    if re.match(r'\d+\.\d+(\.|$)', package['release']):
        return REBUILT
    return re.sub(r'\n\s+', ' ', package['changes'].split('\x1d')[0].strip())


root = ET.Element('updates')
for source, members in sorted(packages(sys.argv[1]).items()):
    text = text_of(members[0])
    name = source.removesuffix('.src.rpm')
    secure = re.search(r'^- Security:', text, re.M)
    update = ET.SubElement(root, 'update', {'from': 'lin09', 'status': 'stable', 'type': 'security' if secure else 'bugfix', 'version': '1'})
    ET.SubElement(update, 'id').text = 'LIN09-' + name.removeprefix('lin09-')
    ET.SubElement(update, 'title').text = name
    ET.SubElement(update, 'issued', date=time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime(int(members[0]['built']))))
    ET.SubElement(update, 'severity').text = 'Important' if secure else 'None'
    ET.SubElement(update, 'description').text = text
    ET.SubElement(update, 'references')
    collection = ET.SubElement(ET.SubElement(update, 'pkglist'), 'collection', short='lin09')
    ET.SubElement(collection, 'name').text = 'Lin09'
    for p in members:
        entry = ET.SubElement(collection, 'package', {k: p[k] for k in ('name', 'version', 'release', 'epoch', 'arch', 'src')})
        ET.SubElement(entry, 'filename').text = p['filename']
ET.indent(root)
print('<?xml version="1.0" encoding="UTF-8"?>')
print(ET.tostring(root, encoding='unicode'))
