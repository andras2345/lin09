#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Work out which packages the image gets, without building it.

Usage: list-packages.py DESCRIPTION/lin09.kiwi   (made by "build-iso.sh OUTDIR check")
"""
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

image = ET.parse(sys.argv[1]).getroot()
args = ['--releasever=45', '--setopt=install_weak_deps=True',
        '--setopt=group_package_types=default,mandatory,conditional']
for repo in image.iter('repository'):
    path = repo.find('source').get('path').replace('dir://', 'file://')
    args += [f"--repofrompath={repo.get('alias')},{path}", f"--repo={repo.get('alias')}"]
wanted = []
for section in image.iter('packages'):
    wanted += [p.get('name') for p in section.iter('package')]
    wanted += ['@' + p.get('name') for p in section.iter('namedCollection')]
    args += [f"--exclude={p.get('name')}" for p in section.iter('ignore')]
with tempfile.TemporaryDirectory() as root:
    run = subprocess.run(['dnf5', f'--installroot={root}', '--no-gpgchecks', '--assumeno',
                          'install', *args, *wanted], capture_output=True, text=True)
print(run.stdout)
print(run.stderr[-6000:], file=sys.stderr)
