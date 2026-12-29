#!/bin/bash
# Runs in the emulated system, as root: opens a root shell on the serial line
# for "vm.py DIR sh". Only for tests, it is not part of the image.
stty -F /dev/ttyS0 raw -echo 115200
systemd-run --quiet --unit=vm-serial-shell --property=IgnoreSIGPIPE=no \
	sh -c 'exec bash --noprofile --norc </dev/ttyS0 >/dev/ttyS0 2>&1'
