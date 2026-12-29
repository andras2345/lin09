# SPDX-License-Identifier: GPL-2.0-or-later
"""Changes drives: delete, format, new, extend, and makes room next to another system."""

import re

from drives import content, drives_below, drives_in_use, firmware, look, mounts
from table import BIOS_BOOT, EFI, LINUX, Table
from tools import CommandFailed, GiB, MiB, Problem, follow, log, mounted, read, run, settle

# The other system keeps at least this much free room for its own updates.
KEEP = {"ntfs": 10 * GiB}
KEEP_OTHERS = 5 * GiB
SMALLEST_PLACE = 20 * GiB

SHRINKABLE = ("ntfs", "ext2", "ext3", "ext4", "btrfs")
GROWABLE = SHRINKABLE + ("xfs",)

FORMATS = {
    "ntfs": ("mkntfs", "--quick", "--force"), "vfat": ("mkfs.vfat", "-F", "32"), "exfat": ("mkfs.exfat",),
    "ext4": ("mkfs.ext4", "-F", "-q"), "btrfs": ("mkfs.btrfs", "--force", "--quiet"),
    "xfs": ("mkfs.xfs", "-f", "-q"),
}

WINDOWS_ASLEEP = ("Windows was not shut down completely, so its drive can't be changed now. Start Windows, hold "
                  "the Shift key while you click Shut down, and then start this setup again.")
WINDOWS_CHECK = ("Windows has to check its drive first. Start Windows, wait until it has checked the drive, shut it "
                 "down, and then start this setup again. If that doesn't help, type chkdsk /f in a Command Prompt of "
                 "Windows that runs as administrator, and restart Windows twice.")


def size_of(device):
    return int(run("blockdev", "--getsize64", device))


def drive_of(partition):
    return next(iter(drives_below(partition)))


class Drive:
    """A drive that is about to change. Nothing on it may be in use."""

    def __init__(self, path):
        if path in drives_in_use():
            raise Problem("Lin09 runs from this drive, so setup can't change it.")
        self.path = path
        self.release()
        self.table = Table(path, size_of(path))
        self.keep_copy()

    def release(self):
        """Unmounts the partitions of this drive and stops its swap areas."""
        for source, folder in reversed(mounts()):
            if self.path in drives_below(source):
                try:
                    run("umount", folder)
                except CommandFailed as failure:
                    raise Problem("A program still uses this drive. Close all windows that show files from it, "
                                  "and try again.") from failure
        for line in read("/proc/swaps").splitlines()[1:]:
            area = line.split()[0]
            if area.startswith("/dev/") and self.path in drives_below(area):
                run("swapoff", area)

    def keep_copy(self):
        """Saves the old partition table, so that a mistake can be repaired by hand."""
        if self.table.header:
            text = "\n".join(self.table.header + [""] + [part.line for part in self.table.partitions])
            log.info("Old partition table of %s:\n%s", self.path, text)

    # What the page "Where do you want to install Lin09?" offers.

    def delete(self, partition):
        self.table.remove(partition)
        run("wipefs", "--all", "--force", partition)
        self.table.write()

    def erase(self):
        """Deletes everything and starts with an empty table of today's kind."""
        for part in self.table.partitions:
            if not part.extended:
                run("wipefs", "--all", "--force", part.path)
        run("wipefs", "--all", "--force", self.path)
        self.table.start_new("gpt")
        self.table.write()
        if firmware() == "bios":
            # Some older computers only start from a drive that carries this mark.
            run("parted", "--script", self.path, "disk_set", "pmbr_boot", "on", ok=(0, 1))

    def new(self, start, size):
        gap = self.gap_at(start)
        self.prepare_logical(gap)
        size = min(size // MiB * MiB, gap.size)
        path = self.table.add(gap.start, size, LINUX, "Lin09", self.logical_place(gap.start))
        self.table.write()
        run("wipefs", "--all", "--force", path)
        return path

    def format(self, partition):
        part = self.table.find(partition)
        kind = content(partition).get("TYPE", "")
        kind = kind if kind in FORMATS else "ext4"
        run("wipefs", "--all", "--force", part.path)
        run(*FORMATS[kind], part.path, seconds=1800)
        settle()

    def room_behind(self, partition):
        """The largest size that a partition can get, without moving anything."""
        part = self.table.find(partition)
        gap = next((gap for gap in self.table.gaps(MiB) if 0 <= gap.start - part.end < 2 * MiB
                    and gap.logical == self.table.is_logical(part)), None)
        return gap.end - part.start if gap else part.size

    def extend(self, partition, size):
        kind = content(partition).get("TYPE", "")
        if kind and kind not in GROWABLE:
            raise Problem("Setup can't make a partition with this file system larger.")
        size = min(size // MiB * MiB, self.room_behind(partition))
        if size <= self.table.find(partition).size:
            raise Problem("There is no unallocated space directly behind this partition.")
        self.table.resize(partition, size)
        self.table.write()
        grow(partition, kind)

    # Making room and creating the partitions of Lin09.

    def shrink(self, partition, size, progress):
        """Makes the file system smaller and then the partition around it."""
        size = -(-size // MiB) * MiB
        if size >= self.table.find(partition).size:
            raise Problem("The new size of the partition is not smaller than the old one.")
        shrink(partition, content(partition).get("TYPE", ""), size, progress)
        self.table.resize(partition, size)
        self.table.write()

    def gap_at(self, start):
        gap = next((gap for gap in self.table.gaps() if gap.start <= start < gap.end), None)
        if not gap:
            raise Problem("The unallocated space isn't there any more. Click Refresh and try again.")
        return gap

    def logical_place(self, start):
        extended = self.table.extended
        return bool(extended and extended.start <= start < extended.end)

    def prepare_logical(self, gap):
        """An old MBR table has room for four partitions. The last one becomes a frame for more."""
        free = self.table.free_numbers(False)
        if self.table.kind != "mbr" or gap.logical or len(free) >= 2:
            return
        if self.table.extended or not free:
            raise Problem("This drive already has four partitions, which is the most that its partition table allows. "
                          "Delete a partition that you don't need, or choose another place.")
        self.table.add_extended(gap.start, gap.size)
        gap.start += MiB

    def create_places(self, start, size, efi=None):
        """Creates the partitions for Lin09 in one free place. Returns their device names by purpose.

        `efi` is a system partition of this drive that Lin09 can share.
        """
        gap = self.gap_at(start)
        end = min(-(-start // MiB) * MiB + size, gap.end)
        gap.start = max(gap.start, -(-start // MiB) * MiB)
        size = end - gap.start
        if size < SMALLEST_PLACE - 4 * MiB:
            raise Problem("Lin09 needs at least 20 GB in one piece.")
        mode = firmware()
        existing = None
        wishes = []
        if mode == "uefi" and not efi:
            wishes.append(("efi", EFI, "EFI system partition", 600 * MiB))
        if mode == "bios" and self.table.kind == "gpt":
            existing = next((part for part in self.table.partitions if part.type == BIOS_BOOT), None)
            if not existing:
                wishes.append(("biosboot", BIOS_BOOT, "Boot loader", MiB))
        wishes.append(("boot", LINUX, "Lin09 start files", 2 * GiB if size >= 40 * GiB else 1 * GiB))
        wishes.append(("root", LINUX, "Lin09", None))
        if self.table.kind == "mbr" and not gap.logical and len(self.table.free_numbers(False)) < len(wishes):
            self.prepare_logical(gap)
        position = gap.start
        logical = self.logical_place(gap.start)
        places = {}
        for role, kind, name, wanted in wishes:
            room = (wanted or end - position) // MiB * MiB
            places[role] = self.table.add(position, room, kind, name, logical)
            position += room + (MiB if logical else 0)
        self.table.write()
        for path in places.values():
            run("wipefs", "--all", "--force", path)
        if existing:
            places["biosboot"] = existing.path
        if efi:
            places["efi"] = efi
        settle()
        return places


def space_needed(partition):
    """The smallest size of a partition that can be made smaller, and the size that is sensible."""
    size = size_of(partition)
    kind = content(partition).get("TYPE", "")
    if kind == "ntfs":
        least = ntfs_least(partition)
    elif kind in ("ext2", "ext3", "ext4"):
        least = ext_least(partition)
    elif kind == "btrfs":
        least = btrfs_least(partition)
    else:
        raise Problem("Setup can't make a partition with this file system smaller.")
    smallest = -(-(least + KEEP.get(kind, KEEP_OTHERS)) // MiB) * MiB
    if size - smallest < SMALLEST_PLACE:
        raise Problem("There is not enough free room on this partition. Lin09 needs at least 20 GB, and the other "
                      "system needs some free room for its own updates.")
    return {"size": size, "smallest": smallest, "largest": size - SMALLEST_PLACE}


def ntfs_least(partition):
    found = look(partition, size_of(partition))
    if (found["system"] or {}).get("asleep"):
        raise Problem(WINDOWS_ASLEEP)
    try:
        text = run("ntfsresize", "--info", "--no-progress-bar", partition, seconds=600)
    except CommandFailed as failure:
        raise ntfs_problem(failure) from failure
    match = re.search(r"You might resize at (\d+) bytes", text)
    if not match:
        raise Problem("Windows can't be made smaller: there is no free room on its partition.")
    return int(match.group(1))


def ntfs_problem(failure):
    text = failure.output.lower()
    if "hibernat" in text or "unsafe state" in text:
        return Problem(WINDOWS_ASLEEP)
    if "chkdsk" in text or "scheduled for check" in text or "inconsisten" in text or "unclean" in text:
        return Problem(WINDOWS_CHECK)
    if "bad sectors" in text:
        return Problem("The drive has damaged places. Setup doesn't change it, to keep your files safe.")
    return Problem("This partition of Windows can't be made smaller.")


def ext_least(partition):
    text = run("dumpe2fs", "-h", partition, seconds=60)
    values = {name: int(value) for name, value in re.findall(r"^(Block count|Free blocks|Block size):\s+(\d+)", text,
                                                             re.M)}
    used = (values["Block count"] - values["Free blocks"]) * values["Block size"]
    return used + used // 10


def btrfs_least(partition):
    with mounted(partition, "btrfs") as folder:
        devices = re.search(r"Total devices (\d+)", run("btrfs", "filesystem", "show", folder, seconds=60))
        if devices and devices.group(1) != "1":
            raise Problem("This system uses several drives together. Setup can't make it smaller.")
        text = run("btrfs", "filesystem", "usage", "--raw", folder, seconds=60)
        allocated = int(re.search(r"Device allocated:\s+(\d+)", text).group(1))
    return allocated


PERCENT = re.compile(r"(\d+(?:[.,]\d+)?)\s*(?:%|percent)")


def shrink(partition, kind, size, progress):
    def line(text):
        found = PERCENT.search(text)
        if found:
            progress(float(found.group(1).replace(",", ".")))

    try:
        if kind == "ntfs":
            # First only a try: it finds every problem without writing anything.
            run("ntfsresize", "--no-action", "--no-progress-bar", "--size", str(size), partition, seconds=1800)
            follow(["ntfsresize", "--size", str(size), partition], line, text="y\n")
        elif kind in ("ext2", "ext3", "ext4"):
            run("e2fsck", "-f", "-p", partition, ok=(0, 1), seconds=3600)
            follow(["resize2fs", "-p", partition, f"{size // 1024}K"], line)
        elif kind == "btrfs":
            with mounted(partition, "btrfs", "rw,subvolid=5") as folder:
                run("btrfs", "filesystem", "resize", str(size), folder, seconds=7200)
        else:
            raise Problem("Setup can't make a partition with this file system smaller.")
    except CommandFailed as failure:
        log.error("Shrinking failed: %s", failure)
        if kind == "ntfs":
            raise ntfs_problem(failure) from failure
        raise Problem("The other system's partition could not be made smaller. Nothing was deleted. Start that system "
                      "once, let it check its drive, and try again.") from failure


def grow(partition, kind):
    """Lets the file system use the whole partition."""
    if kind == "ntfs":
        run("ntfsresize", "--force", partition, text="y\n", seconds=1800)
    elif kind in ("ext2", "ext3", "ext4"):
        run("e2fsck", "-f", "-p", partition, ok=(0, 1), seconds=3600)
        run("resize2fs", partition, seconds=1800)
    elif kind in ("btrfs", "xfs"):
        with mounted(partition, kind, "rw") as folder:
            if kind == "btrfs":
                run("btrfs", "filesystem", "resize", "max", folder, seconds=600)
            else:
                run("xfs_growfs", folder, seconds=600)
