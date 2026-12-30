#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Say what each update of Lin09's own packages changes, in the form that Lin09 Update and dnf read.

Usage: update-texts.py FOLDER > updateinfo.xml      (FOLDER has the packages of the update site)

The text of an update is the newest entry of its package's changelog, so write that for people who only use Lin09. An
entry with a line that begins with "Security:" makes it a security update.

The line "- Part of KB1001001" in the entry says to which update of Lin09 the package belongs. It is not shown; Lin09 Update
gets the address of the article docs/updates/KB1001001.md instead ("More information"). The number is the version (10), the
build (01) and the update for this build (001).

The programs that can be turned off are packages of their own ("Provides: lin09-program"). They have a notice without a text,
because Lin09 Update would repeat the text of lin09-apps for each of them that is new on a computer.

Add the file to the site before repomd.xml is signed:
modifyrepo_c --mdtype=updateinfo updateinfo.xml FOLDER/repodata
"""
import pathlib
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

ARTICLES = 'https://github.com/andras2345/lin09/blob/main/docs/updates/'
PART_OF = re.compile(r'^- Part of (KB\d{7})\n?', re.M)
REBUILT = 'Made again for new versions of the parts of the system that it uses. Nothing else has changed.'
FIELDS = ('name', 'epoch', 'version', 'release', 'arch', 'src', 'built', 'provides', 'changes')
TAGS = '\x1f'.join(('%{name}', '%{epochnum}', '%{version}', '%{release}', '%{arch}', '%{sourcerpm}', '%{buildtime}',
                    '[%{providename}\x1d]', '[%{changelogtext}\x1d]')) + '\x1e'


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
    """What is new, and the number of the update that it belongs to."""
    # a rebuild without changes has a second number: Release 5.12
    if re.match(r'\d+\.\d+(\.|$)', package['release']):
        return REBUILT, None
    text = re.sub(r'\n\s+', ' ', package['changes'].split('\x1d')[0].strip())
    number = PART_OF.search(text)
    if not number:
        return text, None
    if not (pathlib.Path(__file__).parent.parent / 'docs/updates' / f'{number[1]}.md').exists():
        sys.exit(f"{package['src']}: docs/updates/{number[1]}.md is missing")
    return PART_OF.sub('', text).strip(), number[1]


def add_notice(root, name, text, number, secure, members):
    """One update with its packages."""
    update = ET.SubElement(root, 'update', {'from': 'lin09', 'status': 'stable', 'type': 'security' if secure else 'bugfix', 'version': '1'})
    ET.SubElement(update, 'id').text = 'LIN09-' + name.removeprefix('lin09-')
    ET.SubElement(update, 'title').text = name
    ET.SubElement(update, 'issued', date=time.strftime('%Y-%m-%d %H:%M:%S', time.gmtime(int(members[0]['built']))))
    ET.SubElement(update, 'severity').text = 'Important' if secure else 'None'
    ET.SubElement(update, 'description').text = text
    references = ET.SubElement(update, 'references')
    if number:
        ET.SubElement(references, 'reference', href=f'{ARTICLES}{number}.md', id=number, type='vendor', title=f'Update for Lin09 ({number})')
    collection = ET.SubElement(ET.SubElement(update, 'pkglist'), 'collection', short='lin09')
    ET.SubElement(collection, 'name').text = 'Lin09'
    for p in members:
        entry = ET.SubElement(collection, 'package', {k: p[k] for k in ('name', 'version', 'release', 'epoch', 'arch', 'src')})
        ET.SubElement(entry, 'filename').text = p['filename']


root = ET.Element('updates')
for source, members in sorted(packages(sys.argv[1]).items()):
    text, number = text_of(members[0])
    name = source.removesuffix('.src.rpm')
    secure = re.search(r'^- Security:', text, re.M)
    programs = [p for p in members if 'lin09-program' in p['provides'].split('\x1d')]
    add_notice(root, name, text, number, secure, [p for p in members if p not in programs])
    if programs:
        add_notice(root, name + '-programs', '', number, secure, programs)
ET.indent(root)
print('<?xml version="1.0" encoding="UTF-8"?>')
print(ET.tostring(root, encoding='unicode'))
