# SPDX-License-Identifier: GPL-2.0-or-later
"""Reads and writes partition tables through sfdisk.

A change is written as one complete new table: the lines of all partitions that stay are copied as they
are, so their numbers, names and identifiers do not change.
"""

import re

from tools import CommandFailed, MiB, Problem, log, run, settle

EFI = "C12A7328-F81F-11D2-BA4B-00A0C93EC93B"
BIOS_BOOT = "21686148-6449-6E6F-744E-656564454649"
LINUX = "0FC63DAF-8483-4772-8E79-3D69D8477DE4"
BASIC = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"

# The same purposes in an old MBR table.
OLD_TYPES = {EFI: "ef", LINUX: "83", BASIC: "7"}
EXTENDED = ("5", "f", "85")

SMALLEST_GAP = 16 * MiB


class Partition:
    """One line of the table. Start and size are in bytes."""

    def __init__(self, path, line, sector):
        self.path = path
        self.line = line
        self.number = int(re.search(r"\d+$", path).group())
        self.start = int(self.field("start")) * sector
        self.size = int(self.field("size")) * sector
        self.type = self.field("type").upper() if "-" in self.field("type") else self.field("type").lower()
        self.name = self.field("name")

    def field(self, name):
        found = re.search(rf'\b{name}\s*=\s*("[^"]*"|[^,\s]+)', self.line)
        return found.group(1).strip('"') if found else ""

    @property
    def end(self):
        return self.start + self.size

    @property
    def extended(self):
        return self.type in EXTENDED


class Gap:
    """A place without a partition."""

    def __init__(self, start, end, logical=False):
        self.start = start
        self.end = end
        self.logical = logical

    @property
    def size(self):
        return self.end - self.start


class Table:
    def __init__(self, drive, drive_size):
        self.drive = drive
        self.drive_size = drive_size
        self.kind = "none"
        self.header = []
        self.partitions = []
        self.sector = 512
        self.first = MiB
        self.last = drive_size
        self.read()

    def read(self):
        try:
            text = run("sfdisk", "--dump", self.drive, seconds=60)
        except CommandFailed as failure:
            if "does not contain a recognized partition table" not in failure.output:
                self.kind = "unreadable"
            return
        lines = [line for line in text.splitlines() if line.strip() and not line.startswith("sfdisk:")]
        self.header = [line for line in lines if not line.startswith("/dev/")]
        values = dict(line.split(": ", 1) for line in self.header if ": " in line)
        self.kind = {"gpt": "gpt", "dos": "mbr"}.get(values.get("label"), "other")
        self.sector = int(values.get("sector-size", 512))
        self.partitions = [Partition(line.split(" :", 1)[0].strip(), line, self.sector)
                           for line in lines if line.startswith("/dev/")]
        self.partitions = [part for part in self.partitions if part.size]
        if self.kind == "gpt":
            self.first = max(MiB, int(values.get("first-lba", 34)) * self.sector)
            self.last = (int(values.get("last-lba", self.drive_size // self.sector - 34)) + 1) * self.sector
        elif self.kind == "mbr":
            self.last = min(self.drive_size, (2 ** 32 - 1) * self.sector)

    def device(self, number):
        between = "p" if self.drive[-1].isdigit() else ""
        return f"{self.drive}{between}{number}"

    @property
    def extended(self):
        return next((part for part in self.partitions if part.extended), None) if self.kind == "mbr" else None

    def gaps(self, smallest=SMALLEST_GAP):
        """All free places, in whole MiB."""
        if self.kind not in ("gpt", "mbr"):
            return []
        found = self.between(self.first, self.last, [part for part in self.partitions if not self.is_logical(part)])
        extended = self.extended
        if extended:
            inside = [part for part in self.partitions if self.is_logical(part)]
            found += self.between(extended.start, extended.end, inside, logical=True)
        return sorted((gap for gap in found if gap.size >= smallest), key=lambda gap: gap.start)

    def is_logical(self, part):
        return self.kind == "mbr" and part.number > 4

    @staticmethod
    def between(first, last, parts, logical=False):
        # Each partition inside an extended partition needs a little room in front of it for its entry.
        head = MiB if logical else 0
        gaps, position = [], first
        for start, end in sorted((part.start, part.end) for part in parts) + [(last, last)]:
            begin = -(-position // MiB) * MiB + head
            stop = (start - head) // MiB * MiB
            if stop > begin:
                gaps.append(Gap(begin, stop, logical))
            position = max(position, end)
        return gaps

    def find(self, path):
        for part in self.partitions:
            if part.path == path:
                return part
        raise Problem("The partition isn't there any more. Click Refresh and try again.")

    def free_numbers(self, logical):
        used = {part.number for part in self.partitions}
        if self.kind == "gpt":
            return [number for number in range(1, 129) if number not in used]
        if logical:
            return [number for number in range(5, 60) if number not in used]
        return [number for number in range(1, 5) if number not in used]

    def add(self, start, size, purpose, name, logical=False):
        """Adds a partition to the table in memory and returns its device name."""
        numbers = self.free_numbers(logical)
        if not numbers:
            raise Problem("This drive already has the largest possible number of partitions.")
        kind = purpose if self.kind == "gpt" else OLD_TYPES[purpose]
        line = f"{self.device(numbers[0])} : start={start // self.sector}, size={size // self.sector}, type={kind}"
        if self.kind == "gpt":
            line += f', name="{name}"'
        part = Partition(self.device(numbers[0]), line, self.sector)
        self.partitions.append(part)
        return part.path

    def add_extended(self, start, size):
        number = self.free_numbers(False)[-1]
        line = f"{self.device(number)} : start={start // self.sector}, size={size // self.sector}, type=f"
        self.partitions.append(Partition(self.device(number), line, self.sector))

    def remove(self, path):
        gone = self.find(path)
        self.partitions.remove(gone)
        if self.is_logical(gone):
            # The numbers from 5 on have no holes: the partitions behind it move up.
            for part in self.partitions:
                if part.number > gone.number:
                    part.number -= 1
                    old, part.path = part.path, self.device(part.number)
                    part.line = part.line.replace(old, part.path, 1)
        if gone.extended:
            self.partitions = [part for part in self.partitions if not self.is_logical(part)]

    def resize(self, path, size):
        part = self.find(path)
        part.size = size
        part.line = re.sub(r"\bsize\s*=\s*\d+", f"size={size // self.sector}", part.line, count=1)

    def start_new(self, kind):
        """Forgets the old table and begins an empty one."""
        self.kind = kind
        self.header = [f"label: {'gpt' if kind == 'gpt' else 'dos'}"]
        self.partitions = []
        self.first = MiB
        self.last = self.drive_size - MiB if kind == "gpt" else min(self.drive_size, (2 ** 32 - 1) * self.sector)

    def write(self):
        """Writes the table and waits until the system uses it."""
        script = "\n".join(self.header + [""] + [part.line for part in sorted(self.partitions,
                                                                              key=lambda part: part.number)]) + "\n"
        log.info("New partition table of %s:\n%s", self.drive, script)
        run("sfdisk", "--wipe", "always" if not self.partitions else "auto", "--wipe-partitions", "never",
            self.drive, text=script, seconds=120)
        settle()
        run("partx", "--update", self.drive, ok=(0, 1), seconds=60)
        settle()
