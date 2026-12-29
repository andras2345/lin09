# SPDX-License-Identifier: GPL-2.0-or-later
"""Installs Lin09: prepares the drive and lets Fedora's installer do its work with the chosen settings."""

import contextlib
import datetime
import glob
import os
import re
import signal
import subprocess
import time

import drives
from change import Drive
from tools import ENVIRONMENT, FOLDER, CommandFailed, MiB, Problem, log, read, run

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = "/usr/share/anaconda/post-scripts/*.ks"
IMAGES = ("/run/initramfs/live/LiveOS/squashfs.img", "/run/initramfs/squashed.img")

# The steps that the page "Installing Lin09..." shows, and their part of the whole bar in percent.
PREPARE, EXPAND, FEATURES, START_FILES, COMPLETE = range(5)
SHARES = ((0, 5), (5, 80), (80, 88), (88, 94), (94, 100))

# What Fedora's installer prints when it begins the later steps.
SIGNS = ((FEATURES, "Installing boot loader"), (START_FILES, "Generating initramfs"),
         (COMPLETE, "Running post-installation scripts"))

ANSWERS = """\
# The answers from Lin09's setup for Fedora's installer.
cmdline
lang en_US.UTF-8
keyboard --xlayouts={keyboards}
timezone {zone}{clock}
rootpw --lock
firstboot --disable
firewall --use-system-defaults
xconfig --startxonboot
liveimg --url=file://{image}
ignoredisk --only-use={drive}
bootloader --location=mbr --boot-drive={drive}
{partitions}

%post --erroronfail
cat > /etc/locale.conf << 'LOCALE_EOF'
{locale}
LOCALE_EOF
%end

{scripts}

%post --nochroot
mkdir -p "$ANA_INSTALL_PATH/var/log/anaconda"
cp {folder}/*.log "$ANA_INSTALL_PATH/var/log/anaconda/"
%end
"""

BTRFS = """\
part btrfs.lin09 --onpart={root} --fstype=btrfs
btrfs none --data=single --label=lin09 btrfs.lin09
btrfs / --subvol --name=root LABEL=lin09
btrfs /home --subvol --name=home LABEL=lin09"""

FORMATS = ("LC_NUMERIC", "LC_TIME", "LC_MONETARY", "LC_PAPER", "LC_ADDRESS", "LC_TELEPHONE", "LC_MEASUREMENT")


class Canceled(Exception):
    """The person clicked Cancel."""


class Installation:
    def __init__(self, plan, report):
        self.plan = plan
        self.report = report
        self.process = None
        self.canceled = False

    def step(self, number, percent=None):
        begin, end = SHARES[number]
        whole = begin + (end - begin) * (percent or 0) / 100
        self.report({"event": "step", "step": number, "percent": percent, "whole": round(whole, 1)})

    def cancel(self):
        """Stops the installer. The preparation of the drive is never interrupted."""
        self.canceled = True
        if self.process:
            with contextlib.suppress(ProcessLookupError):
                os.killpg(self.process.pid, signal.SIGTERM)

    def run(self):
        with awake():
            self.work()

    def work(self):
        self.step(PREPARE)
        image = next((image for image in IMAGES if os.path.exists(image)), None)
        if not image:
            raise Problem("The files of Lin09 can't be found. Is the stick still plugged in?")
        places = self.prepare()
        if self.canceled:
            raise Canceled
        answers = f"{FOLDER}/answers.ks"
        with open(answers, "w", encoding="utf-8") as file:
            file.write(self.answers(places, image))
        log.info("Answers for the installer:\n%s", read(answers))
        self.install(answers)
        start_next(product()["ANACONDA_PRODUCTNAME"])

    # The drive

    def prepare(self):
        """Makes the place that was chosen and returns the partitions for Lin09."""
        target = self.plan["target"]
        drive = Drive(target["drive"])
        kind = target["kind"]
        if kind == "drive":
            drive.erase()
            start, size = drive.table.first, drive.table.last - drive.table.first
        elif kind == "free":
            if drive.table.kind == "none":
                drive.erase()
            start, size = target["start"], target["size"]
        elif kind == "partition":
            part = drive.table.find(target["partition"])
            start, size = part.start, part.size
            drive.delete(target["partition"])
        elif kind == "shrink":
            part = drive.table.find(target["partition"])
            old_end = part.end
            drive.shrink(target["partition"], target["keep"], lambda percent: self.step(PREPARE, percent))
            part = drive.table.find(target["partition"])
            start, size = part.end, old_end - part.end
        else:
            raise ValueError(f"unknown kind of place: {kind}")
        return drive.create_places(start, size, self.shared_efi(drive))

    @staticmethod
    def shared_efi(drive):
        """The system partition of another system, if Lin09's start files fit on it."""
        if drives.firmware() != "uefi":
            return None
        for part in drive.table.partitions:
            if part.type in (drives.EFI, "ef"):
                found = drives.look(part.path, part.size)
                # Two systems made from Fedora would overwrite each other's files.
                if found["fs"] == "vfat" and (found["free"] or 0) >= 40 * MiB \
                        and "fedora" not in found.get("loaders", []):
                    return part.path
        return None

    # The installer

    def answers(self, places, image):
        plan = self.plan
        lines = []
        if "biosboot" in places:
            lines.append(f"part biosboot --onpart={places['biosboot']} --fstype=biosboot")
        if "efi" in places:
            shared = " --noformat" if self.is_shared(places["efi"]) else ""
            lines.append(f"part /boot/efi --onpart={places['efi']} --fstype=efi{shared}")
        lines.append(f"part /boot --onpart={places['boot']} --fstype=ext4")
        lines.append(BTRFS.format(root=places["root"]))
        keyboards = [plan["keyboard"]] + (["us"] if plan["keyboard"] != "us" else [])
        locale = [f"LANG={plan['language']}"]
        if plan["formats"] != plan["language"]:
            locale += [f"{name}={plan['formats']}" for name in FORMATS]
        # Our "hu(qwerty)" is written with a space there.
        return ANSWERS.format(
            keyboards=",".join("'" + keyboard.replace("(", " (") + "'" for keyboard in keyboards), zone=self.zone(),
            clock="" if clock_shows_local_time(plan.get("windows", False)) else " --utc", image=image,
            drive=os.path.basename(plan["target"]["drive"]), partitions="\n".join(lines),
            locale="\n".join(locale), scripts=self.scripts(), folder=FOLDER)

    @staticmethod
    def scripts():
        """Lin09's last changes in the new system. With a file of answers the installer doesn't read these itself."""
        return "\n".join(read(path) for path in sorted(glob.glob(SCRIPTS)))

    @staticmethod
    def is_shared(partition):
        return bool(drives.content(partition).get("TYPE"))

    @staticmethod
    def zone():
        path = os.path.realpath("/etc/localtime")
        return path.partition("/zoneinfo/")[2] or "Etc/UTC"

    def install(self, answers):
        begin_of_installer()
        configuration = f"{FOLDER}/anaconda.conf"
        with contextlib.suppress(FileNotFoundError):
            os.remove(configuration)
        environment = ENVIRONMENT | product() | {
            "ANACONDA_CONFIG_TMP": configuration, "LANG": "en_US.UTF-8", "PATH": "/usr/sbin:/usr/bin:/sbin:/bin",
            "PYTHONUNBUFFERED": "1"}
        del environment["LC_ALL"]
        command = ["/usr/bin/python3", f"{HERE}/anaconda.py", "--cmdline", "--noninteractive", "--kickstart", answers]
        try:
            with open(f"{FOLDER}/installer.log", "wb") as record, \
                    subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, cwd="/",
                                     stderr=subprocess.STDOUT, env=environment, start_new_session=True) as process:
                self.process = process
                with contextlib.suppress(BrokenPipeError):
                    process.stdin.write(b"\n")    # the answer to "Press ENTER to quit"
                    process.stdin.close()
                complete = self.watch(process, record)
            log.info("The installer ended with code %s", process.returncode)
        finally:
            end_of_installer()
        if self.canceled:
            raise Canceled
        if process.returncode != 0 or not complete:
            raise Problem("The installation stopped because of an error. Your answers were right; the details are in "
                          f"{FOLDER}/installer.log.")
        self.step(COMPLETE, 100)

    def watch(self, process, record):
        """Follows what the installer prints. Returns True when it says that everything is done."""
        step, complete, rest = PREPARE, False, ""
        self.step(PREPARE, 100)
        while piece := os.read(process.stdout.fileno(), 4096):
            record.write(piece)
            record.flush()
            lines = (rest + piece.decode("utf-8", "replace")).split("\n")
            rest = lines[-1][-200:]
            for line in lines:
                found = re.search(r"Installing software (\d+)%", line)
                if found and step <= EXPAND:
                    step = EXPAND
                    self.step(EXPAND, int(found.group(1)))
                for number, sign in SIGNS:
                    if sign in line and step < number:
                        step = number
                        self.step(number)
                complete = complete or "Installation complete" in line
        return complete


def product():
    """The name that Fedora's installer uses, for example for the entry in the computer's boot menu."""
    release = read("/etc/system-release")
    name, _, rest = release.partition(" release ")
    return {"ANACONDA_PRODUCTNAME": name or "Lin09", "ANACONDA_PRODUCTVERSION": rest.split(" ")[0] or "1.0",
            "ANACONDA_ISFINAL": "true"}


@contextlib.contextmanager
def awake():
    """The computer doesn't go to sleep or switch off, also when the lid is closed."""
    command = ["systemd-inhibit", "--what=sleep:idle:shutdown:handle-lid-switch", "--who=Lin09",
               "--why=Lin09 is being installed", "--mode=block", "sleep", "infinity"]
    with subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                          env=ENVIRONMENT) as guard:
        try:
            yield
        finally:
            guard.terminate()


def start_next(name):
    """The next start is the one of the new system, whatever the computer's own list says first."""
    if drives.firmware() != "uefi":
        return
    with contextlib.suppress(CommandFailed):
        shown = run("efibootmgr", seconds=30)
        entries = dict(re.findall(r"^Boot([0-9A-F]{4})\*? ([^\t\n]+)", shown, re.MULTILINE))
        order = re.search(r"^BootOrder: ([0-9A-F,]+)", shown, re.MULTILINE)
        for number in order.group(1).split(",") if order else []:
            if entries.get(number, "").strip() == name:
                run("efibootmgr", "--quiet", "--bootnext", number, seconds=30)
                return


def begin_of_installer():
    """The same preparations that Fedora's own start script for live systems makes."""
    for module in ("vfat", "btrfs", "dm-mod", "ext4"):
        with contextlib.suppress(CommandFailed):
            run("modprobe", module)
    if read("/sys/fs/selinux/enforce") == "1":
        run("setenforce", "0")
        with open(f"{FOLDER}/enforcing", "w", encoding="utf-8"):
            pass
    with contextlib.suppress(CommandFailed):
        run("anaconda-cleanup", "anaconda --liveinst", seconds=300)


def end_of_installer():
    with contextlib.suppress(CommandFailed):
        run("sync", seconds=1800)
        run("anaconda-cleanup", "anaconda --liveinst", seconds=300)
    for folder in ("/mnt/sysroot", "/mnt/sysimage"):
        with contextlib.suppress(CommandFailed):
            run("umount", "--recursive", folder, ok=(0, 1, 32), seconds=120)
    if os.path.exists(f"{FOLDER}/enforcing"):
        os.remove(f"{FOLDER}/enforcing")
        with contextlib.suppress(CommandFailed):
            run("setenforce", "1")


def clock_shows_local_time(windows):
    """Windows keeps the computer's own clock in local time, Linux in world time. Both must agree."""
    if not windows:
        return False
    with contextlib.suppress(CommandFailed, ValueError, IndexError):
        if run("timedatectl", "show", "--property=NTPSynchronized", "--value", seconds=10).strip() == "yes":
            for clock in glob.glob("/sys/class/rtc/rtc0"):
                shown = datetime.datetime.fromisoformat(f"{read(clock + '/date')}T{read(clock + '/time')}")
                world = datetime.datetime.fromtimestamp(time.time(), datetime.UTC).replace(tzinfo=None)
                if abs((shown - world).total_seconds()) < 300 and datetime.datetime.now().astimezone().utcoffset():
                    return False
    return True
