# SPDX-License-Identifier: GPL-2.0-or-later
"""Looks at all drives: their partitions, the free places and the systems on them. Changes nothing."""

import contextlib
import json
import os
import re

from systems import recognize
from table import BASIC, BIOS_BOOT, EFI, Table
from tools import CommandFailed, GiB, MiB, log, mounted, read, run

STICK = "/run/initramfs/live"

# Partitions that belong to Windows or to the maker of the computer.
RESERVED = {
    "E3C9E316-0B5C-4DB8-817D-F92DF00215AE": "MSR (Reserved)",
    "DE94BBA4-06D1-4D40-A16A-BFD50179D6AC": "Recovery",
    BIOS_BOOT: "System",
    EFI: "System",
}
OLD_RESERVED = {"27": "Recovery", "ef": "System", "12": "OEM (Reserved)"}

READABLE = ("btrfs", "ext2", "ext3", "ext4", "xfs", "f2fs", "ntfs", "vfat", "exfat", "hfsplus")


def firmware():
    return "uefi" if os.path.isdir("/sys/firmware/efi") else "bios"


def drives_below(device):
    """The drives that a device is made of, also through mapped devices and image files."""
    name = os.path.basename(os.path.realpath(device))
    folder = f"/sys/class/block/{name}"
    if not os.path.exists(folder):
        return set()
    if os.path.exists(f"{folder}/partition"):
        return drives_below(os.path.basename(os.path.dirname(os.path.realpath(folder))))
    below = os.listdir(f"{folder}/slaves") if os.path.isdir(f"{folder}/slaves") else []
    if below:
        return set().union(*(drives_below(lower) for lower in below))
    image = read(f"{folder}/loop/backing_file")
    if image:
        with contextlib.suppress(CommandFailed):
            source = run("findmnt", "--noheadings", "--output", "SOURCE", "--target", image).strip()
            if source.startswith("/dev/"):
                return drives_below(source) | {f"/dev/{name}"}
    return {f"/dev/{name}"}


def mounts():
    """All mounted devices with their folders."""
    found = []
    for line in read("/proc/self/mountinfo").splitlines():
        before, _, after = line.partition(" - ")
        folder = re.sub(r"\\(\d{3})", lambda code: chr(int(code.group(1), 8)), before.split()[4])
        source = after.split()[1]
        if source.startswith("/dev/"):
            found.append((source, folder))
    return found


def may_be_unmounted(folder):
    return folder.startswith(("/run/media/", "/media/", "/mnt/", "/run/lin09-setup/"))


def drives_in_use():
    """Drives that the running system needs, above all the stick with Lin09."""
    used = set()
    for source, folder in mounts():
        if not may_be_unmounted(folder):
            used |= drives_below(source)
    return used


def content(path):
    """What blkid finds at the beginning of a partition or a drive."""
    try:
        text = run("blkid", "--probe", "--output", "export", path, ok=(0, 2, 8), seconds=30)
    except CommandFailed:
        return {}
    pairs = (line.split("=", 1) for line in text.splitlines() if "=" in line)
    return {key: value.replace("\\", "") for key, value in pairs}


def purpose(part, table):
    """The word in the column Type."""
    if part.extended:
        return "Extended"
    kind = (RESERVED if table.kind == "gpt" else OLD_RESERVED).get(part.type)
    return kind or ("Logical" if table.is_logical(part) else "Primary")


def look(path, size):
    """Everything about the content of one partition."""
    found = content(path)
    kind = found.get("TYPE", "")
    result = {"fs": kind, "label": found.get("LABEL", ""), "uuid": found.get("UUID", ""), "free": None,
              "system": None, "empty": not found.get("USAGE") and not kind}
    if kind not in READABLE:
        return result
    try:
        with mounted(path, kind) as folder:
            space = os.statvfs(folder)
            result["free"] = min(space.f_bavail * space.f_frsize, size)
            result["system"] = recognize(folder, kind)
            if kind == "vfat" and os.path.isdir(f"{folder}/EFI"):
                result["loaders"] = sorted(entry.lower() for entry in os.listdir(f"{folder}/EFI"))
    except (CommandFailed, OSError) as failure:
        log.info("%s can't be read: %s", path, failure)
        result["unreadable"] = True
    return result


def scan_drive(device):
    path, size = device["path"], device["size"]
    table = Table(path, size)
    model = " ".join(filter(None, ((device.get("vendor") or "").strip(), (device.get("model") or "").strip())))
    drive = {"path": path, "model": model, "size": size, "table": table.kind, "external": device["external"],
             "partitions": []}
    if table.kind in ("none", "unreadable", "other"):
        found = look(path, size)
        drive["whole"] = found if found["fs"] else None
        if table.kind == "none" and not found["fs"]:
            drive["partitions"].append({"gap": True, "start": MiB, "size": size - 2 * MiB})
        return drive
    for part in table.partitions:
        entry = {"path": part.path, "number": part.number, "start": part.start, "size": part.size,
                 "name": part.name, "type": purpose(part, table), "logical": table.is_logical(part)}
        if part.extended:
            entry["extended"] = True
        else:
            entry |= look(part.path, part.size)
            entry["efi"] = part.type in (EFI, "ef")
            entry["biosboot"] = part.type == BIOS_BOOT
            entry["data"] = part.type in (BASIC, "7")
        drive["partitions"].append(entry)
    drive["partitions"] += [{"gap": True, "start": gap.start, "size": gap.size, "logical": gap.logical}
                            for gap in table.gaps()]
    drive["partitions"].sort(key=lambda entry: (entry["start"], entry.get("number", 0)))
    return drive


def scan(only=()):
    """All drives where Lin09 can be installed. `only` names devices for tests with image files."""
    text = run("lsblk", "--json", "--bytes", "--nodeps", "--output",
               "PATH,TYPE,SIZE,RO,RM,HOTPLUG,TRAN,MODEL,VENDOR", *only, seconds=60)
    used = set() if only else drives_in_use()
    found = []
    for device in json.loads(text)["blockdevices"]:
        name = os.path.basename(device["path"])
        if not only and (device["type"] != "disk" or device["ro"] or device["path"] in used
                         or device["size"] < 1 * GiB or re.match(r"zram|ram|fd|nbd|mmcblk\d+(boot|rpmb)", name)):
            continue
        device["external"] = bool(device["rm"] or device["hotplug"] or device["tran"] == "usb")
        found.append(scan_drive(device))
    log.info("Found drives: %s", json.dumps(found, indent=1))
    return {"firmware": firmware(), "drives": found}
