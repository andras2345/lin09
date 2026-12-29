# SPDX-License-Identifier: GPL-2.0-or-later
"""Small helpers that all parts of the engine use."""

import contextlib
import logging
import os
import shlex
import subprocess
import tempfile

MiB = 1024 ** 2
GiB = 1024 ** 3

FOLDER = "/run/lin09-setup"
LOG = f"{FOLDER}/setup.log"

log = logging.getLogger("lin09-setup")

# The output of the tools is read by this program, so it has to be in English.
ENVIRONMENT = {"PATH": "/usr/sbin:/usr/bin", "LC_ALL": "C.UTF-8", "HOME": "/root", "TERM": "dumb"}


class Problem(Exception):
    """Something can't be done. The text is meant for the person in front of the computer."""


class CommandFailed(Exception):
    """A tool ended with an error."""

    def __init__(self, command, code, output):
        super().__init__(f"{shlex.join(command)} ended with code {code}: {output.strip()[-2000:]}")
        self.code = code
        self.output = output


def start_log(folder=FOLDER):
    os.makedirs(folder, mode=0o755, exist_ok=True)
    logging.basicConfig(filename=f"{folder}/setup.log", level=logging.DEBUG,
                        format="%(asctime)s %(levelname)s %(message)s")


def run(*command, text=None, ok=(0,), seconds=None):
    """Runs a tool and returns everything that it printed."""
    log.debug("run %s", shlex.join(command))
    try:
        done = subprocess.run(command, input=text, stdin=subprocess.DEVNULL if text is None else None,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8",
                              errors="replace", env=ENVIRONMENT, timeout=seconds, check=False)
    except subprocess.TimeoutExpired as late:
        raise CommandFailed(command, "none (too slow)", late.stdout or "") from late
    except FileNotFoundError as missing:
        raise CommandFailed(command, "none", str(missing)) from missing
    if done.returncode not in ok:
        log.debug("code %s: %s", done.returncode, done.stdout.strip()[-2000:])
        raise CommandFailed(command, done.returncode, done.stdout)
    return done.stdout


def follow(command, line, text=None):
    """Runs a tool and calls line() for each line, or each part of a line, while it works."""
    log.debug("run %s", shlex.join(command))
    collected = ""
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          env=ENVIRONMENT) as process:
        if text is not None:
            with contextlib.suppress(BrokenPipeError):
                process.stdin.write(text.encode())
        with contextlib.suppress(BrokenPipeError):
            process.stdin.close()
        rest = b""
        while piece := os.read(process.stdout.fileno(), 4096):
            parts = (rest + piece).replace(b"\b", b"\r").replace(b"\n", b"\r").split(b"\r")
            rest = parts.pop()
            for part in filter(None, parts):
                printed = part.decode("utf-8", "replace")
                collected = (collected + printed + "\n")[-20000:]
                line(printed)
        collected += rest.decode("utf-8", "replace")
    if process.returncode != 0:
        log.debug("code %s: %s", process.returncode, collected.strip()[-2000:])
        raise CommandFailed(command, process.returncode, collected)
    return collected


def read(path, default=""):
    """The text of a small file, without the line break at its end."""
    try:
        with open(path, encoding="utf-8", errors="replace") as file:
            return file.read().strip()
    except OSError:
        return default


# How to look at a file system without changing anything on it, not even its journal.
QUIET = {
    "btrfs": "ro,rescue=nologreplay,subvolid=5",
    "ext2": "ro", "ext3": "ro,noload", "ext4": "ro,noload",
    "xfs": "ro,norecovery,nouuid",
    "f2fs": "ro,norecovery",
    "ntfs": "ro", "vfat": "ro", "exfat": "ro", "hfsplus": "ro",
}


@contextlib.contextmanager
def mounted(device, system, options=None):
    """Shows a file system in a temporary folder. Without options it can only be read."""
    options = options or QUIET.get(system)
    if not options:
        raise CommandFailed(["mount", device], "none", f"no safe way to look at {system}")
    os.makedirs(FOLDER, exist_ok=True)
    folder = tempfile.mkdtemp(prefix="look-", dir=FOLDER)
    kinds = ["ntfs3", "ntfs-3g"] if system == "ntfs" else [system]
    try:
        for index, kind in enumerate(kinds):
            try:
                run("mount", "-t", kind, "-o", f"{options},nosuid,nodev,noexec", device, folder, seconds=30)
                break
            except CommandFailed:
                if index == len(kinds) - 1:
                    raise
        try:
            yield folder
        finally:
            run("umount", folder, ok=(0, 32), seconds=30)
    finally:
        with contextlib.suppress(OSError):
            os.rmdir(folder)


def settle():
    """Waits until the system knows about changed drives."""
    with contextlib.suppress(CommandFailed):
        run("udevadm", "settle", "--timeout=20", seconds=30)
