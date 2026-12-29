# SPDX-License-Identifier: GPL-2.0-or-later
"""Repairs the way an installed Lin09 starts: its boot loader and the menu with all systems."""

import contextlib
import json
import os

import drives
from nextto import systems
from tools import FOLDER, CommandFailed, Problem, log, read, run

VIRTUAL = ("/dev", "/proc", "/sys", "/run")


def installed(scan):
    """All installed systems, for the list on the page "System Recovery Options"."""
    names = {drive["path"]: number for number, drive in enumerate(scan["drives"])}
    result = []
    for system in systems(scan["drives"]):
        drive = next(drive for drive in scan["drives"] if drive["path"] == system["drive"])
        part = next((part for part in drive["partitions"] if part.get("path") == system["partition"]), drive)
        result.append(system | {"disk": names[system["drive"]], "number": part.get("number"), "size": part["size"],
                                "label": part.get("label", "")})
    return result


def startup(system, report):
    """Puts the boot loader of an installed system back and writes a new menu."""
    if system.get("kind") != "linux" or system.get("id") not in ("lin09", "fedora"):
        raise Problem("Startup Repair is only for Lin09. Windows has its own repair on its installation disc or stick.")
    folder = f"{FOLDER}/system"
    os.makedirs(folder, exist_ok=True)
    options = "rw"
    if system["fs"] == "btrfs":
        options += f",subvol={system['root']}" if system["root"] != "." else ""
    report({"event": "doing", "text": "Setup is looking at the installed system..."})
    run("mount", "-o", options, system["partition"], folder)
    try:
        for place in VIRTUAL:
            run("mount", "--rbind", place, folder + place)
            run("mount", "--make-rslave", folder + place)
        inside = ("chroot", folder)
        run(*inside, "mount", "--all", ok=(0, 32, 64))
        report({"event": "doing", "text": "Setup is repairing the start files..."})
        if drives.firmware() == "uefi":
            repair_uefi(folder, system)
        else:
            run(*inside, "grub2-install", "--target=i386-pc", system["drive"], seconds=600)
        run(*inside, "sh", "-c", "for kernel in /lib/modules/*/vmlinuz; do version=$(basename $(dirname $kernel)); "
                                 "[ -e /boot/vmlinuz-$version ] || kernel-install add $version $kernel; done",
            seconds=900)
        report({"event": "doing", "text": "Setup is writing the list of systems..."})
        run(*inside, "grub2-mkconfig", "-o", "/boot/grub2/grub.cfg", seconds=600)
    except CommandFailed as failure:
        log.error("Repair failed: %s", failure)
        raise Problem("Startup Repair could not repair this system. The details are in "
                      f"{FOLDER}/setup.log.") from failure
    finally:
        with contextlib.suppress(CommandFailed):
            run("umount", "--recursive", folder, ok=(0, 1, 32), seconds=120)


def repair_uefi(folder, system):
    """Copies missing start files from the stick and enters the system in the computer's boot menu again."""
    target = f"{folder}/boot/efi/EFI/fedora"
    source = "/boot/efi/EFI/fedora"
    os.makedirs(target, exist_ok=True)
    for name in ("shimx64.efi", "shim.efi", "grubx64.efi", "mmx64.efi", "BOOTX64.CSV"):
        if os.path.exists(f"{source}/{name}"):
            run("cp", f"{source}/{name}", f"{target}/{name}")
    boot = run("chroot", folder, "findmnt", "--noheadings", "--output", "UUID", "/boot").strip()
    stub = f"{target}/grub.cfg"
    if boot and f"{boot}" not in read(stub):
        with open(stub, "w", encoding="utf-8") as file:
            file.write(f"search --no-floppy --root-dev-only --fs-uuid --set=dev {boot}\n"
                       "set prefix=($dev)/grub2\nexport $prefix\nconfigfile $prefix/grub.cfg\n")
    device = run("chroot", folder, "findmnt", "--noheadings", "--output", "SOURCE", "/boot/efi").strip()
    number = read(f"/sys/class/block/{os.path.basename(device)}/partition")
    drive = next(iter(drives.drives_below(device)))
    name = system.get("name", "Lin09")
    if not known_to_firmware(name, device):
        run("efibootmgr", "--create", "--disk", drive, "--part", number, "--label", name,
            "--loader", "\\EFI\\fedora\\shimx64.efi")


def known_to_firmware(name, device):
    uuid = json.loads(run("lsblk", "--json", "--output", "PARTUUID", device))["blockdevices"][0]["partuuid"]
    return any(name in line and uuid and uuid.lower() in line.lower()
               for line in run("efibootmgr").splitlines())
