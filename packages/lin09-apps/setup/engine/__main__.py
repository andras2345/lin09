# SPDX-License-Identifier: GPL-2.0-or-later
"""The part of Lin09's setup that works on the drives. It runs as root.

The window of the setup starts it and writes one request per line, as JSON: {"do": "scan"}. The answers
are JSON lines as well. Each request ends with one line that has "event": "done", "problem" or "canceled".
"""

import argparse
import contextlib
import json
import os
import subprocess
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import drives                                                         # noqa: E402
import repair                                                         # noqa: E402
from change import Drive, drive_of, space_needed                      # noqa: E402
from install import Canceled, Installation                            # noqa: E402
from nextto import next_to                                            # noqa: E402
from tools import LOG, CommandFailed, Problem, log, run, start_log    # noqa: E402

writing = threading.Lock()


def answer(values):
    with writing:
        print(json.dumps(values), flush=True)


class Engine:
    def __init__(self, only):
        self.only = only
        self.installation = None

    def look(self, *question):
        """Looks at the drives in a room of its own, so that no other program sees the mounted folders."""
        command = ["unshare", "--mount", "--propagation", "private", sys.executable, "-I", HERE]
        command += [argument for drive in self.only for argument in ("--drive", drive)]
        done = subprocess.run(command + ["--look", *question], stdout=subprocess.PIPE, encoding="utf-8",
                              check=False, timeout=1200)
        if done.returncode != 0:
            raise RuntimeError(f"looking at the drives ended with code {done.returncode}")
        found = json.loads(done.stdout)
        if "problem" in found:
            raise Problem(found["problem"])
        return found

    def do_scan(self, _):
        return self.look("scan")

    def do_room(self, request):
        return self.look("room", request["partition"])

    def do_keyboard(self, request):
        """The keyboard of the live system, which its window manager takes from here."""
        layouts = [request["layout"]] + (["us"] if request["layout"] != "us" else [])
        variants = [request["variant"]] + [""] * (len(layouts) - 1)
        with contextlib.suppress(CommandFailed):
            run("localectl", "set-x11-keymap", ",".join(layouts), "", ",".join(variants), seconds=20)

    def do_delete(self, request):
        Drive(drive_of(request["partition"])).delete(request["partition"])

    def do_format(self, request):
        Drive(drive_of(request["partition"])).format(request["partition"])

    def do_extend(self, request):
        Drive(drive_of(request["partition"])).extend(request["partition"], request["size"])

    def do_room_behind(self, request):
        return {"largest": Drive(drive_of(request["partition"])).room_behind(request["partition"])}

    def do_new(self, request):
        drive = Drive(request["drive"])
        if drive.table.kind == "none":
            drive.erase()
        return {"partition": drive.new(request["start"], request["size"])}

    def do_erase(self, request):
        Drive(request["drive"]).erase()

    def do_install(self, request):
        self.installation = Installation(request["plan"], answer)
        try:
            self.installation.run()
        finally:
            self.installation = None

    def do_repair(self, request):
        repair.startup(request["system"], answer)

    def handle(self, request):
        """Does one request and reports how it ended."""
        name = request.get("do", "")
        log.info("Request: %s", json.dumps(request))
        try:
            action = getattr(self, "do_" + name.replace("-", "_"))
            answer({"event": "done", "do": name} | (action(request) or {}))
        except Canceled:
            answer({"event": "canceled", "do": name})
        except Problem as problem:
            log.warning("Problem: %s", problem)
            answer({"event": "problem", "do": name, "text": str(problem)})
        except Exception:                                             # pylint: disable=broad-except
            log.exception("The request %s failed", name)
            answer({"event": "problem", "do": name, "text": f"Something went wrong. The details are in {LOG}."})

    def serve(self):
        worker = None
        for line in sys.stdin:
            request = json.loads(line)
            if request["do"] == "cancel":
                if self.installation:
                    self.installation.cancel()
                continue
            if worker:
                worker.join()
            worker = threading.Thread(target=self.handle, args=(request,))
            worker.start()
        # The window is gone. Nobody could restart the computer or see an error any more.
        if self.installation:
            self.installation.cancel()
        if worker:
            worker.join()


def look(question, only):
    """Runs in its own room, see Engine.look()."""
    try:
        if question[0] == "scan":
            scan = drives.scan(only)
            result = scan | {"next_to": next_to(scan), "systems": repair.installed(scan)}
        else:
            result = space_needed(question[1])
    except Problem as problem:
        result = {"problem": str(problem)}
    print(json.dumps(result))


def main():
    parser = argparse.ArgumentParser(description="Works on the drives for Lin09's setup.")
    parser.add_argument("--drive", action="append", default=[], metavar="DEVICE",
                        help="work only with this drive; also takes loop devices, for tests with image files")
    parser.add_argument("--look", nargs="+", metavar="QUESTION", help=argparse.SUPPRESS)
    options = parser.parse_args()
    start_log()
    if options.look:
        look(options.look, options.drive)
    else:
        Engine(options.drive).serve()


if __name__ == "__main__":
    main()
