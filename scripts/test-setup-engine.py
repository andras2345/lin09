#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests the part of Lin09's setup that changes drives, with drives that are only image files.

Run it as root in a Lin09 or Fedora system (or in the test tree):
    scripts/test-setup-engine.py [NAME...]
Each test makes an image file, connects it as a loop device, lets the setup work on it and looks at the
result. No real drive is touched: the setup gets only the names of the loop devices.
"""

import contextlib
import json
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../packages/lin09-apps/setup/engine"))

import change                                                         # noqa: E402
import drives                                                         # noqa: E402
import nextto                                                         # noqa: E402
import tools                                                          # noqa: E402
from tools import GiB, MiB, run                                       # noqa: E402

EFI = "C12A7328-F81F-11D2-BA4B-00A0C93EC93B"
MSR = "E3C9E316-0B5C-4DB8-817D-F92DF00215AE"
BASIC = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"
RECOVERY = "DE94BBA4-06D1-4D40-A16A-BFD50179D6AC"
LINUX = "0FC63DAF-8483-4772-8E79-3D69D8477DE4"


@contextlib.contextmanager
def drive(size, table=""):
    """An image file as a drive, with a partition table for sfdisk."""
    with tempfile.NamedTemporaryFile(dir=os.environ.get("TMPDIR", "/var/tmp"), prefix="drive-") as image:
        os.truncate(image.name, size)
        device = run("losetup", "--show", "--find", "--partscan", image.name).strip()
        try:
            if table:
                run("sfdisk", device, text=table)
                run("partx", "--update", device, ok=(0, 1))
            yield device
        finally:
            run("losetup", "--detach", device)


def windows(partition, build, major=10, minor=0, asleep=False, fill=0):
    """A partition that looks like Windows of the given version."""
    run("mkntfs", "--quick", "--force", "--label", "Windows", partition)
    with writable(partition, "ntfs-3g") as folder:
        os.makedirs(f"{folder}/Windows/System32")
        version = struct.pack("<IIII", 0xFEEF04BD, 0x10000, major << 16 | minor, build << 16 | 1)
        with open(f"{folder}/Windows/System32/ntoskrnl.exe", "wb") as file:
            file.write(b"MZ" + bytes(100000) + version + bytes(1000))
        with open(f"{folder}/hiberfil.sys", "wb") as file:
            file.write(b"hibr" if asleep else bytes(4096))
        if fill:
            write_file(f"{folder}/data.bin", fill)
        with open(f"{folder}/letter.txt", "w", encoding="utf-8") as file:
            file.write("still here")


def linux(partition, name, kind="ext4", root="", fill=0):
    run(*{"ext4": ("mkfs.ext4", "-q", "-F"), "btrfs": ("mkfs.btrfs", "-q", "-f"), "xfs": ("mkfs.xfs", "-q", "-f")}[kind],
        partition)
    with writable(partition, kind) as folder:
        if root:
            run("btrfs", "subvolume", "create", f"{folder}/{root}")
        folder = os.path.join(folder, root)
        os.makedirs(f"{folder}/usr/lib")
        os.makedirs(f"{folder}/etc")
        with open(f"{folder}/usr/lib/os-release", "w", encoding="utf-8") as file:
            file.write(f'NAME="{name}"\nID={name.split()[0].lower()}\nPRETTY_NAME="{name} 1.0"\n')
        os.symlink("../usr/lib/os-release", f"{folder}/etc/os-release")
        with open(f"{folder}/letter.txt", "w", encoding="utf-8") as file:
            file.write("still here")
        if fill:
            write_file(f"{folder}/data.bin", fill)


def bitlocker(partition):
    """The marks by which a drive with BitLocker is recognized."""
    head = bytearray(512)
    head[0:11] = b"\xeb\x58\x90-FVE-FS-"
    struct.pack_into("<Q", head, 176, MiB)
    with open(partition, "r+b") as file:
        file.write(head)
        file.seek(MiB)
        file.write(b"-FVE-FS-" + struct.pack("<HH", 100, 2) + bytes(500))


def write_file(path, size):
    block = os.urandom(MiB)
    with open(path, "wb") as file:
        for _ in range(size // MiB):
            file.write(block)


def efi(partition, *loaders):
    run("mkfs.vfat", "-F", "32", partition)
    if "vfat" not in tools.read("/proc/filesystems"):
        return                                                        # the kernel of a build machine
    with writable(partition, "vfat") as folder:
        for loader in loaders:
            os.makedirs(f"{folder}/EFI/{loader}")


@contextlib.contextmanager
def writable(partition, kind):
    with tempfile.TemporaryDirectory(prefix="fill-") as folder:
        run("mount", "-t", kind, partition, folder)
        try:
            yield folder
        finally:
            run("umount", folder)


def letter(partition, kind, root=""):
    with tools.mounted(partition, kind) as folder:
        return tools.read(os.path.join(folder, root, "letter.txt"))


def part(device, number):
    return f"{device}p{number}"


def scan(device, firmware):
    """What the setup sees, on a computer that was started with the given firmware."""
    for module in (drives, change):
        module.firmware = lambda: firmware
    found = drives.scan([device])
    for item in found["drives"]:
        item["external"] = False
    return found, nextto.next_to(found)


def layout(device):
    text = subprocess.run(["sfdisk", "--json", device], stdout=subprocess.PIPE, check=True).stdout
    table = json.loads(text)["partitiontable"]
    return [(entry["node"].removeprefix(device), entry["start"] * table["sectorsize"] // MiB,
             entry["size"] * table["sectorsize"] // MiB) for entry in table.get("partitions", [])]


def expect(what, value, wanted):
    if value != wanted:
        raise AssertionError(f"{what} is {value!r}, not {wanted!r}")


WINDOWS_11 = f"""label: gpt
size=100MiB, type={EFI}, name="EFI system partition"
size=16MiB, type={MSR}, name="Microsoft reserved partition"
size=79GiB, type={BASIC}, name="Basic data partition"
size=700MiB, type={RECOVERY}
"""


def test_next_to_windows_11():
    """Windows 11 on the whole drive: its partition becomes smaller, its start partition is shared."""
    with drive(80 * GiB, WINDOWS_11) as device:
        efi(part(device, 1), "Microsoft", "Boot")
        windows(part(device, 3), 26100, fill=300 * MiB)
        found, place = scan(device, "uefi")
        expect("system", found["drives"][0]["partitions"][2]["system"]["name"], "Windows 11")
        expect("possible", place["possible"], True)
        expect("kind", place["places"][0]["kind"], "shrink")
        room = change.space_needed(part(device, 3))
        target = change.Drive(device)
        steps = []
        old = target.table.find(part(device, 3)).end
        target.shrink(part(device, 3), max(room["smallest"], 40 * GiB), steps.append)
        new = change.Drive(device).table.find(part(device, 3)).end
        places = target.create_places(new, old - new, efi=part(device, 1))
        expect("shared start partition", places["efi"], part(device, 1))
        expect("file", letter(part(device, 3), "ntfs"), "still here")
        run("ntfsresize", "--info", "--force", part(device, 3))
        print("   ", layout(device), "progress:", len(steps), "steps")
        expect("numbers", [entry[0] for entry in layout(device)], ["p1", "p2", "p3", "p4", "p5", "p6"])


def test_sleeping_windows():
    with drive(80 * GiB, WINDOWS_11) as device:
        efi(part(device, 1), "Microsoft")
        windows(part(device, 3), 19045, asleep=True)
        found, place = scan(device, "uefi")
        expect("system", found["drives"][0]["partitions"][2]["system"], {"kind": "windows", "name": "Windows 10",
                                                                         "asleep": True})
        expect("possible", place["possible"], False)
        expect("reason", place["why"], change.WINDOWS_ASLEEP)


def test_bitlocker():
    with drive(80 * GiB, WINDOWS_11) as device:
        efi(part(device, 1), "Microsoft")
        bitlocker(part(device, 3))
        found, place = scan(device, "uefi")
        print("   ", found["drives"][0]["partitions"][2]["fs"], "|", place["why"])
        expect("possible", place["possible"], False)
        expect("names", place["names"], ["Windows"])


def test_next_to_ubuntu():
    table = f"label: gpt\nsize=1GiB, type={EFI}\nsize=78GiB, type={LINUX}\n"
    with drive(80 * GiB, table) as device:
        efi(part(device, 1), "ubuntu", "BOOT")
        linux(part(device, 2), "Ubuntu", fill=200 * MiB)
        _, place = scan(device, "uefi")
        expect("names", place["names"], ["Ubuntu"])
        room = change.space_needed(part(device, 2))
        target = change.Drive(device)
        old = target.table.find(part(device, 2)).end
        target.shrink(part(device, 2), room["size"] // 2, lambda percent: None)
        new = target.table.find(part(device, 2)).end
        places = target.create_places(new, old - new, efi=part(device, 1))
        expect("file", letter(part(device, 2), "ext4"), "still here")
        run("e2fsck", "-f", "-n", part(device, 2))
        print("   ", layout(device), places)


def test_next_to_fedora_btrfs():
    table = f"label: gpt\nsize=600MiB, type={EFI}\nsize=1GiB, type={LINUX}\nsize=70GiB, type={LINUX}\n"
    with drive(80 * GiB, table) as device:
        efi(part(device, 1), "fedora", "BOOT")
        run("mkfs.ext4", "-q", part(device, 2))
        linux(part(device, 3), "Fedora Linux", "btrfs", "root", fill=300 * MiB)
        _, place = scan(device, "uefi")
        expect("names", place["names"], ["Fedora Linux"])
        room = change.space_needed(part(device, 3))
        target = change.Drive(device)
        old = target.table.find(part(device, 3)).end
        target.shrink(part(device, 3), room["size"] // 2, lambda percent: None)
        new = target.table.find(part(device, 3)).end
        places = target.create_places(new, old - new)
        expect("file", letter(part(device, 3), "btrfs", "root"), "still here")
        run("btrfs", "check", "--readonly", part(device, 3))
        expect("own start partition", sorted(places), ["boot", "efi", "root"])
        print("   ", layout(device))


def test_old_table_with_windows_7():
    """MBR: two partitions of Windows, so a third and a fourth one follow."""
    table = "label: dos\nsize=100MiB, type=7, bootable\nsize=79GiB, type=7\n"
    with drive(80 * GiB, table) as device:
        run("mkntfs", "--quick", "--force", "--label", "System Reserved", part(device, 1))
        windows(part(device, 2), 7601, 6, 1)
        found, place = scan(device, "bios")
        expect("names", place["names"], ["Windows 7"])
        expect("label", found["drives"][0]["partitions"][0]["label"], "System Reserved")
        _, wrong = scan(device, "uefi")
        print("   ", wrong["why"])
        expect("possible in UEFI mode", wrong["possible"], False)
        scan(device, "bios")
        target = change.Drive(device)
        old = target.table.find(part(device, 2)).end
        target.shrink(part(device, 2), 40 * GiB, lambda percent: None)
        new = target.table.find(part(device, 2)).end
        target.create_places(new, old - new)
        print("   ", layout(device))
        expect("numbers", [entry[0] for entry in layout(device)], ["p1", "p2", "p3", "p4"])
        text = run("sfdisk", "--dump", device)
        expect("start mark", "bootable" in text.split("p1 :")[1].split("\n")[0], True)


def test_old_table_with_three_partitions():
    """MBR: only one number is free, so an extended partition is made for the two of Lin09."""
    table = "label: dos\nsize=100MiB, type=7, bootable\nsize=40GiB, type=7\nsize=500MiB, type=27\n"
    with drive(80 * GiB, table) as device:
        run("mkntfs", "--quick", "--force", part(device, 1))
        windows(part(device, 2), 19045)
        run("mkntfs", "--quick", "--force", part(device, 3))
        _, place = scan(device, "bios")
        expect("kind", place["places"][0]["kind"], "free")
        target = change.Drive(device)
        places = target.create_places(place["places"][0]["start"], place["places"][0]["size"])
        print("   ", layout(device), places)
        expect("numbers", [entry[0] for entry in layout(device)], ["p1", "p2", "p3", "p4", "p5", "p6"])
        found, _ = scan(device, "bios")
        expect("kinds", [entry.get("type") for entry in found["drives"][0]["partitions"]],
               ["Primary", "Primary", "Recovery", "Extended", "Logical", "Logical"])
        target = change.Drive(device)
        target.delete(part(device, 5))
        expect("numbers after deleting", [entry[0] for entry in layout(device)], ["p1", "p2", "p3", "p4", "p5"])


def test_drive_options():
    """New, Format, Extend, Delete and the whole drive."""
    with drive(60 * GiB) as device:
        found, _ = scan(device, "bios")
        expect("rows of an empty drive", len(found["drives"][0]["partitions"]), 1)
        target = change.Drive(device)
        target.erase()
        first = target.new(MiB, 30 * GiB)
        target.format(first)
        expect("format", drives.content(first)["TYPE"], "ext4")
        change.Drive(device).extend(first, 45 * GiB)
        expect("size after extending", layout(device)[0][2], 45 * 1024)
        with tools.mounted(first, "ext4") as folder:
            if os.statvfs(folder).f_blocks * os.statvfs(folder).f_frsize < 43 * GiB:
                raise AssertionError("the file system did not grow")
        target = change.Drive(device)
        place = target.table.find(first)
        target.delete(first)
        places = target.create_places(place.start, place.size)
        print("   ", layout(device), places)
        expect("places", sorted(places), ["biosboot", "boot", "root"])


def test_other_places():
    """A drive without a table, a file system without a table, and xfs."""
    with drive(40 * GiB) as device:
        linux(device, "Arch Linux", "xfs")
        found, place = scan(device, "uefi")
        expect("whole drive", found["drives"][0]["whole"]["system"]["name"], "Arch Linux")
        expect("possible", place["possible"], False)
        target = change.Drive(device)
        target.erase()
        places = target.create_places(target.table.first, target.table.last - target.table.first)
        print("   ", layout(device), places)
        expect("places", sorted(places), ["boot", "efi", "root"])


def main():
    subprocess.run(["modprobe", "--quiet", "vfat"], check=False)
    tools.start_log(os.environ.get("TMPDIR", "/tmp") + "/lin09-setup-test")
    tests = {name.removeprefix("test_"): function for name, function in globals().items()
             if name.startswith("test_")}
    failed = 0
    for name in sys.argv[1:] or tests:
        print(name.replace("_", " "))
        try:
            tests[name]()
            print("    ok")
        except Exception as problem:                                  # pylint: disable=broad-except
            failed += 1
            print(f"    FAILED: {type(problem).__name__}: {problem}")
    print("All tests passed." if not failed else f"{failed} tests failed.")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
