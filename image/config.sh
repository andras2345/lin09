#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Last changes inside the image, after all packages are installed.
# Based on config.sh of fedora-kiwi-descriptions (GPL-3.0-or-later).
set -euxo pipefail

# KDE Plasma needs this, see rhbz#2058657
setsebool -P selinuxuser_execmod 1

# Every installation makes its own identity.
echo uninitialized > /etc/machine-id
rm -f /var/lib/systemd/random-seed

# No root password. The first start creates an account with sudo.
passwd -d root
passwd -l root

# Start menu of the installed system, as on Fedora
cat >> /etc/default/grub <<EOF
GRUB_DEFAULT=saved
GRUB_DISABLE_SUBMENU=true
GRUB_DISABLE_RECOVERY=true
EOF

# The stick has its own start files, and an installation makes new ones.
rm -f /boot/*rescue* /boot/initramfs-*.img /boot/loader/entries/*.conf

# English (US) keyboard first, Hungarian second. The live session takes its
# layouts from here, and so do the console and the boot screen.
cat > /etc/vconsole.conf <<EOF
KEYMAP=us
XKBLAYOUT=us,hu
EOF
install -d /etc/X11/xorg.conf.d
cat > /etc/X11/xorg.conf.d/00-keyboard.conf <<EOF
Section "InputClass"
        Identifier "system-keyboard"
        MatchIsKeyboard "on"
        Option "XkbLayout" "us,hu"
EndSection
EOF

# Services. The packages may have been installed before our presets were there.
awk '$1 == "enable" || $1 == "disable" { print $2 }' /usr/lib/systemd/system-preset/80-lin09-*.preset |
	xargs systemctl preset
awk '$1 == "enable" || $1 == "disable" { print $2 }' /usr/lib/systemd/user-preset/80-lin09-*.preset |
	xargs systemctl --global preset
systemctl set-default graphical.target
echo 'livesys_session="kde"' > /etc/sysconfig/livesys

# The installer's web interface skips the scripts in the post-scripts folder, but
# it runs the ones in this file.
cat /usr/share/anaconda/post-scripts/*-lin09-*.ks >> /usr/share/anaconda/interactive-defaults.ks
# without this it opens the port for SSH
echo 'firewall --use-system-defaults' >> /usr/share/anaconda/interactive-defaults.ks

# Updates of Lin09's own packages are checked against this key.
rpm --import /etc/pki/rpm-gpg/RPM-GPG-KEY-lin09

rm -f /etc/plymouth/plymouthd.confe

# Inhibit the ldconfig cache generation unit, see rhbz#2348669
touch -r /usr /etc/.updated /var/.updated
