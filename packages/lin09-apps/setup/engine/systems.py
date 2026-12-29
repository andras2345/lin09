# SPDX-License-Identifier: GPL-2.0-or-later
"""Recognizes the systems that are installed on a drive."""

import glob
import os
import shlex
import struct

from tools import log, read


def inside(folder, *names):
    """Finds a file in a file system of Windows, where big and small letters are the same."""
    for name in names:
        try:
            entries = os.listdir(folder)
        except OSError:
            return None
        found = next((entry for entry in entries if entry.lower() == name.lower()), None)
        if found is None:
            return None
        folder = os.path.join(folder, found)
    return folder


def file_version(path):
    """The version number in a program of Windows, as (major, minor, build)."""
    signature = struct.pack("<I", 0xFEEF04BD)
    try:
        with open(path, "rb") as file:
            content = file.read(64 * 1024 * 1024)
    except OSError as problem:
        log.info("%s can't be read: %s", path, problem)
        return None
    position = content.rfind(signature)
    if position < 0 or position + 24 > len(content):
        return None
    _, _, upper, lower = struct.unpack_from("<IIII", content, position)
    return upper >> 16, upper & 0xFFFF, lower >> 16


def windows_name(version):
    if version is None:
        return "Windows"
    major, minor, build = version
    if major == 10:
        return "Windows 11" if build >= 22000 else "Windows 10"
    return {(6, 3): "Windows 8.1", (6, 2): "Windows 8", (6, 1): "Windows 7", (6, 0): "Windows Vista",
            (5, 2): "Windows XP", (5, 1): "Windows XP", (5, 0): "Windows 2000"}.get((major, minor), "Windows")


def windows(folder):
    kernel = inside(folder, "Windows", "System32", "ntoskrnl.exe")
    if not kernel:
        return None
    return {"kind": "windows", "name": windows_name(file_version(kernel)), "asleep": windows_sleeps(folder)}


def windows_sleeps(folder):
    """True if Windows keeps its state in a file, because of hibernation or its fast start."""
    saved = inside(folder, "hiberfil.sys")
    if not saved:
        return False
    try:
        with open(saved, "rb") as file:
            return file.read(4).lower() in (b"hibr", b"rstr")
    except OSError:
        return False


# Where the root folder of a Linux system can be, seen from the top of its file system.
ROOTS = ("", "root", "@", "@rootfs", "@/.snapshots/*/snapshot", "ostree/deploy/*/deploy/*.?")


def linux(folder):
    for pattern in ROOTS:
        for root in sorted(glob.glob(os.path.join(glob.escape(folder), pattern)), reverse=True):
            release = read(os.path.join(root, "usr/lib/os-release"))
            if not release and not os.path.islink(os.path.join(root, "etc/os-release")):
                release = read(os.path.join(root, "etc/os-release"))
            if release:
                values = os_release(release)
                return {"kind": "linux", "id": values.get("ID", "linux"), "name": values.get("NAME", "Linux"),
                        "full": values.get("PRETTY_NAME", ""), "root": os.path.relpath(root, folder)}
    return None


def os_release(text):
    values = {}
    for line in text.splitlines():
        key, equals, value = line.partition("=")
        if equals and not key.startswith("#"):
            try:
                values[key.strip()] = "".join(shlex.split(value))
            except ValueError:
                values[key.strip()] = value
    return values


def recognize(folder, file_system):
    """The system in a mounted file system, or None."""
    if file_system == "ntfs":
        return windows(folder)
    if file_system == "hfsplus":
        return {"kind": "mac", "name": "macOS"} if os.path.isdir(os.path.join(folder, "System/Library")) else None
    if file_system in ("vfat", "exfat"):
        return None
    return linux(folder)
