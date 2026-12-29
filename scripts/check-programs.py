#!/usr/bin/python3
"""Finds programs that Lin09 starts but that an installed system does not have.

  check-programs.py ROOT PACKAGES

ROOT is the finished tree of the live system, PACKAGES the folder with the sources. The setup removes the installer from
an installed system, and with it every package that only the installer needed. So a program from one of those is missing
there, although the live system has it. Our packages have to require it.
"""

import os
import re
import subprocess
import sys

FOLDERS = ("/usr/bin", "/usr/sbin", "/usr/libexec")
REMOVAL = "/usr/share/anaconda/post-scripts/90-lin09-remove-installer.ks"
OPTIONAL = {"wine", "wineserver"}  # the feature "Programs for Windows" installs them
SHELL = set("""alias bg break case cd command continue declare do done echo elif else esac eval exit export false fi for function getopts
               hash history if in jobs kill let local mapfile popd printf pushd pwd read readonly return select set shift shopt
               source test then trap true type ulimit umask unset until wait while""".split())
CALLS = re.compile(r'(?:\b(?:run|output|findProgram|command|startDetached|setProgram)|(?:->|\.)start)\(\s*"([a-z][a-z0-9_.+-]*|/usr/[a-z]+/[a-z][A-Za-z0-9_.+-]*)"'
                   r'|\brunLater\([^,"]+,\s*"([^"]+)"')


def started_by_shell(text):
    """The first words of all commands of a shell script, without its own functions."""
    own = set(re.findall(r"^\s*([\w-]+)\s*\(\)", text, re.M))
    text = re.sub(r"<<-?\s*'?\"?(\w+).*?^\s*\1$", "", text, flags=re.M | re.S)
    for line in text.split("\n"):
        line = re.sub(r"(?:^|\s)#.*", "", line)
        line = re.sub(r"'[^']*'", "''", line)
        line = re.sub(r"\(\(.*?\)\)", "", line)  # numbers
        line = re.sub(r"\b(?:exec|if|then|do|else|elif|while|until|time|nohup|setsid)\s+|(?:^|\s)!\s", " ; ", line)
        for part in re.split(r"[;|&(]+|\$\(", line):
            part = re.sub(r"^\s*(?:[A-Za-z_]\w*=\S*\s+)+", "", part).strip()
            if found := re.match(r"(/usr/[a-z]+/)?([a-z][a-z0-9_.+-]+)(?:\s|$)(?!=)", part):
                if found[2] not in own and found[2] not in SHELL:
                    yield (found[1] or "") + found[2]


def started(root, packages):
    """All programs that our programs and scripts start, with the files where that happens."""
    for folder, _, files in os.walk(packages):
        if os.path.basename(folder) == "setup":  # it is not on an installed system
            continue
        for name in files:
            if name.endswith((".cpp", ".h")):
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8") as file:
                    for found in CALLS.finditer(file.read()):
                        yield found[1] or found[2], os.path.relpath(path, packages)
    for folder in FOLDERS:
        for name in os.listdir(root + folder):
            path = f"{folder}/{name}"
            if not name.startswith("lin09-") or os.path.islink(root + path) or "setup" in name or "live" in name:
                continue
            with open(root + path, "rb") as file:
                data = file.read()
            if data.startswith(b"#!"):
                text = data.decode()
                programs = started_by_shell(text) if "sh" in text.split("\n", 1)[0] else re.findall(r'\b(?:run|call|Popen|check_output)\(\s*\[?\s*"([a-z][\w.+-]*)"', text)
                for program in programs:
                    yield program, path


def removed(root):
    """The packages that are gone after the installation. Only asks for the list; its log goes to a folder in memory."""
    with open(root + REMOVAL, encoding="utf-8") as file:
        command = next(line.strip() for line in file if line.startswith("dnf "))
    command = command.replace("--assumeyes", "--assumeno --setopt=logdir=/tmp")
    text = subprocess.run(["unshare", "--mount", "sh", "-c", 'mount -t tmpfs tmpfs "$0/tmp" && exec chroot "$0" sh -c "$1"', root, command], capture_output=True,
                          encoding="utf-8", env={"LC_ALL": "C.UTF-8", "PATH": "/usr/sbin:/usr/bin"}, check=False).stdout
    return set(re.findall(r"^ (\S+)\s+(?:x86_64|noarch|i686)\s", text, re.M))


def main():
    root, packages = os.path.realpath(sys.argv[1]), sys.argv[2]
    where = {}
    for program, file in started(root, packages):
        where.setdefault(program, set()).add(file)
    gone, bad = removed(root), 0
    if not gone:
        sys.exit("The list of packages that the setup removes is empty. Did the removal change?")
    for program in sorted(where):
        files = ", ".join(sorted(where[program]))
        path = next((p for p in ([program] if program.startswith("/") else [f"{f}/{program}" for f in FOLDERS]) if os.path.lexists(root + p)), None)
        if not path:
            if program not in OPTIONAL:
                bad += 1
                print(f"{program}: is not in the system ({files})")
            continue
        owner = subprocess.run(["chroot", root, "rpm", "-qf", "--qf", "%{NAME}", path], capture_output=True, encoding="utf-8", check=False).stdout
        if owner in gone:
            bad += 1
            print(f"{program}: goes away with the installer, because none of our packages requires {owner} ({files})")
    print(f"Programs that Lin09 starts: {len(where)}, " + (f"{bad} of them are missing on an installed system" if bad else "all of them are on an installed system"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
