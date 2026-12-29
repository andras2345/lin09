#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Starts Fedora's installer with the answers from Lin09's setup.

On a live system Fedora's installer always wants to ask its own questions: with --liveinst it ignores a
file with answers, and without it, it believes that it runs from an installation DVD and restarts the
computer at the end. This start script tells it that it runs on a live system and changes nothing else.
"""

import runpy
import sys

from pyanaconda.core.configuration.anaconda import AnacondaConfiguration
from pyanaconda.core.configuration.system import SystemType

set_from_options = AnacondaConfiguration.set_from_opts


def set_for_live_system(self, options):
    set_from_options(self, options)
    self.system._set_option("type", SystemType.LIVE_OS.value)


AnacondaConfiguration.set_from_opts = set_for_live_system
sys.argv[0] = "/usr/bin/anaconda"
runpy.run_path("/usr/bin/anaconda", run_name="__main__")
