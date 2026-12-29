#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Start Lin09 in an emulator without a screen, and use it from scripts.

  vm.py DIR start [--iso FILE] [--disk FILE]... [--secure|--bios] [--share PATH] [--size WxH] [--mem MIB] [--text]
                  [--qemu "MORE OPTIONS"]
  vm.py DIR shot FILE.png          save a picture of the screen
  vm.py DIR key KEY...             press keys, for example: key ctrl-alt-f3 ret
  vm.py DIR type TEXT              type text on a US keyboard
  vm.py DIR click X Y [double|right]
  vm.py DIR move X Y
  vm.py DIR sh COMMAND [--wait S]  run a command as root in the machine and print what it says.
                                   Needs a root shell on ttyS0 there: start it with "serial-shell.sh"
  vm.py DIR eject                  take the ISO out
  vm.py DIR plug FILE | unplug     put in a USB stick whose contents are in FILE, or pull it out
  vm.py DIR stop

DIR keeps the state of one machine: firmware settings, socket, serial log.
With --text the live system starts without the desktop and has a root shell on the serial line at once.
The emulator is slow (no hardware acceleration), but it does not need any.
"""
import argparse
import base64
import json
import os
import re
import shlex
import shutil
import socket
import subprocess
import sys
import time

FIRMWARE = '/usr/share/edk2/ovmf'
KEYS = {' ': 'spc', '\n': 'ret', '-': 'minus', '=': 'equal', '[': 'bracket_left', ']': 'bracket_right',
        ';': 'semicolon', "'": 'apostrophe', '`': 'grave_accent', '\\': 'backslash', ',': 'comma',
        '.': 'dot', '/': 'slash'}
SHIFTED = dict(zip('!@#$%^&*()_+{}:"~|<>?', "1234567890-=[];'`\\,./"))


class Qmp:
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX)
        self.sock.connect(path)
        self.file = self.sock.makefile('rw')
        self.file.readline()
        self('qmp_capabilities')

    def __call__(self, command, **arguments):
        self.file.write(json.dumps({'execute': command, 'arguments': arguments}) + '\n')
        self.file.flush()
        while True:
            answer = json.loads(self.file.readline())
            if 'error' in answer:
                raise SystemExit(f"{command}: {answer['error']['desc']}")
            if 'return' in answer:
                return answer['return']


def text_start(d, iso):
    """The options that start the live system of an ISO without its boot menu and without a desktop."""
    def extract(name, target):
        if os.path.exists(target):
            os.remove(target)
        subprocess.run(['xorriso', '-osirrox', 'on', '-indev', iso, '-extract', name, target], check=True,
                       stderr=subprocess.DEVNULL)

    extract('/boot/grub2/grub.cfg', f'{d}/grub.cfg')
    menu = open(f'{d}/grub.cfg').read()
    extract('/boot/x86_64/loader/linux', f'{d}/linux')
    extract('/boot/x86_64/loader/initrd', f'{d}/initrd')
    label = re.search(r'root=(live:\S+)', menu).group(1)
    return ['-kernel', f'{d}/linux', '-initrd', f'{d}/initrd', '-append',
            f'root={label} rd.live.image console=ttyS0 enforcing=0 systemd.unit=multi-user.target '
            'systemd.mask=systemd-firstboot.service systemd.debug_shell=ttyS0 systemd.mask=serial-getty@ttyS0.service rd.plymouth=0 plymouth.enable=0']


def start(d, o):
    os.makedirs(d, exist_ok=True)
    kind = '.secboot' if o.secure else ''
    variables = f'{d}/firmware.qcow2'
    if not o.bios and not os.path.exists(variables):
        shutil.copy(f'{FIRMWARE}/OVMF_VARS_4M{kind}.qcow2', variables)
    command = [
        'qemu-system-x86_64', '-machine', 'q35' + (',smm=on' if o.secure else ''),
        # No AVX: QEMU 11.1 wrongly faults on masked AVX2 loads at the end of a page,
        # which crashes Qt programs. Real processors do not.
        '-accel', 'tcg,thread=multi,tb-size=1024', '-cpu', 'max,avx=off,avx2=off,f16c=off,fma=off', '-smp', str(o.cpus), '-m', str(o.mem),
        '-device', 'VGA,edid=on,xres=%s,yres=%s,vgamem_mb=64' % tuple(o.size.split('x')),
        '-device', 'qemu-xhci', '-device', 'usb-kbd', '-device', 'usb-tablet',
        '-nic', 'user,model=virtio-net-pci', '-display', 'none',
        '-chardev', f'socket,id=serial,path={d}/serial,server=on,wait=off,logfile={d}/serial.log,logappend=on',
        '-serial', 'chardev:serial', '-qmp', f'unix:{d}/qmp,server=on,wait=off',
        '-pidfile', f'{d}/pid', '-daemonize']
    if o.secure:
        command += ['-global', 'driver=cfi.pflash01,property=secure,value=on']
    if not o.bios:
        command += ['-drive', f'if=pflash,format=qcow2,unit=0,readonly=on,file={FIRMWARE}/OVMF_CODE_4M{kind}.qcow2',
                    '-drive', f'if=pflash,format=qcow2,unit=1,file={variables}']
    for number, disk in enumerate(o.disk):
        command += ['-drive', f'file={disk},if=none,id=disk{number},format=raw,discard=unmap',
                    '-device', f'nvme,drive=disk{number},serial=lin09test{number},bootindex={number + 2}']
    if o.iso:
        # like a USB stick
        command += ['-drive', f'file={o.iso},if=none,id=stick,format=raw,readonly=on',
                    '-device', 'usb-storage,drive=stick,id=usbstick,bootindex=1,removable=on']
    if o.share:
        command += ['-virtfs', f'local,path={o.share},mount_tag=share,security_model=mapped-file']
    if o.text:
        command += text_start(d, o.iso)
    command += shlex.split(o.qemu)
    subprocess.run(command, check=True)


def send(q, *keys):
    q('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 60})
    time.sleep(0.12 if len(keys) == 1 else 0.3)     # or shift stays down for the next key


def pointer(q, d, x, y):
    width, height = map(int, open(f'{d}/size').read().split('x'))
    q('input-send-event', events=[
        {'type': 'abs', 'data': {'axis': 'x', 'value': x * 32767 // (width - 1)}},
        {'type': 'abs', 'data': {'axis': 'y', 'value': y * 32767 // (height - 1)}}])
    time.sleep(0.2)


def press(q, button='left'):
    for down in (True, False):
        q('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': button}}])
        time.sleep(0.12)


def shell(d, command, wait):
    """Run a command in the root shell on the serial line."""
    mark = f'end{time.time_ns()}'
    line = base64.b64encode(command.encode()).decode()
    sock = socket.socket(socket.AF_UNIX)
    sock.connect(f'{d}/serial')
    sock.settimeout(wait)
    # the terminal takes at most 4095 characters per line
    sock.sendall(b'\n')
    for i in range(0, len(line), 1000):
        sock.sendall(f"{'>>' if i else '>'}/tmp/.vm echo {line[i:i + 1000]}\n".encode())
        time.sleep(.1)
    sock.sendall(f'base64 -d /tmp/.vm >/tmp/.vm.sh; PAGER=cat bash /tmp/.vm.sh 2>&1 </dev/null; echo {mark[:3]}""{mark[3:]} $?\n'.encode())
    got = b''
    try:
        while f'{mark} '.encode() not in got or b"\n" not in got.split(f"{mark} ".encode())[-1]:
            got += sock.recv(65536)
    except TimeoutError:
        print(got.decode(errors='replace').replace('\r', ''))
        raise SystemExit(f'no answer within {wait} s')
    text = got.decode(errors='replace').replace('\r', '')
    text, code = text.rsplit(f'{mark} ', 1)
    print(text.strip())
    return int(code.split()[0])


def main():
    p = argparse.ArgumentParser(usage=__doc__)
    p.add_argument('dir')
    p.add_argument('action')
    p.add_argument('words', nargs='*')
    p.add_argument('--iso')
    p.add_argument('--disk', action='append', default=[])
    p.add_argument('--share')
    p.add_argument('--secure', action='store_true')
    p.add_argument('--bios', action='store_true')
    p.add_argument('--text', action='store_true')
    p.add_argument('--size', default='1368x912')
    p.add_argument('--mem', type=int, default=4096)
    p.add_argument('--cpus', type=int, default=4)
    p.add_argument('--wait', type=int, default=50)
    p.add_argument('--qemu', default='')
    o = p.parse_args()
    d = os.path.abspath(o.dir)
    if o.action == 'start':
        start(d, o)
        open(f'{d}/size', 'w').write(o.size)
        return
    if o.action == 'sh':
        sys.exit(shell(d, ' '.join(o.words), o.wait))
    q = Qmp(f'{d}/qmp')
    if o.action == 'shot':
        q('screendump', filename=os.path.abspath(o.words[0]), format='png')
        with open(o.words[0], 'rb') as f:   # width and height, for the mouse
            head = f.read(24)
        open(f'{d}/size', 'w').write(f"{int.from_bytes(head[16:20], 'big')}x{int.from_bytes(head[20:24], 'big')}")
    elif o.action == 'key':
        for combination in o.words:
            send(q, *combination.split('-'))
    elif o.action == 'type':
        for c in ' '.join(o.words).encode().decode('unicode_escape'):
            shift = c.isupper() or c in SHIFTED
            c = SHIFTED.get(c, c.lower())
            send(q, *(['shift'] if shift else []), KEYS.get(c, c))
    elif o.action in ('click', 'move'):
        pointer(q, d, int(o.words[0]), int(o.words[1]))
        kind = o.words[2] if len(o.words) > 2 else ''
        if o.action == 'click':
            press(q, 'right' if kind == 'right' else 'left')
            if kind == 'double':
                press(q)
    elif o.action == 'eject':
        q('device_del', id='usbstick')
    elif o.action == 'plug':
        q('blockdev-add', **{'driver': 'raw', 'node-name': 'plugged', 'discard': 'unmap',
                             'file': {'driver': 'file', 'filename': os.path.abspath(o.words[0])}})
        q('device_add', driver='usb-storage', drive='plugged', id='plugged', removable=True)
    elif o.action == 'unplug':
        q('device_del', id='plugged')
        time.sleep(1)
        q('blockdev-del', **{'node-name': 'plugged'})
    elif o.action == 'stop':
        q('quit')
    else:
        sys.exit(p.usage)


main()
