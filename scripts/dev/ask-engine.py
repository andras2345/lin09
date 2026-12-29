#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Sends one request to the engine of Lin09's setup and prints its answers, for tests without the window.

    ask-engine.py ENGINE-FOLDER '{"do": "scan"}'
"""
import json
import subprocess
import sys

engine = subprocess.Popen([sys.executable, "-I", sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          encoding="utf-8")
engine.stdin.write(sys.argv[2] + "\n")
engine.stdin.flush()
for line in engine.stdout:
    print(line, end="", flush=True)
    if json.loads(line)["event"] in ("done", "problem", "canceled"):
        break
engine.stdin.close()
sys.exit(engine.wait())
