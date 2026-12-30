#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Check the system tree before it becomes an ISO.
# Usage: check-image.sh ROOT      (OUTDIR/root of build-iso.sh)
root=${1:?Usage: check-image.sh ROOT}
bad=0

is() { # is NAME WANTED FOUND
	if [[ $2 == "$3" ]]; then echo "ok    $1: $3"; else echo "BAD   $1: wanted '$2', found '$3'"; bad=1; fi
}
has() { # has NAME FILE PATTERN
	if grep -q -- "$3" "$root/$2" 2>/dev/null; then echo "ok    $1"; else echo "BAD   $1: no '$3' in $2"; bad=1; fi
}
unit() { is "service $1" "$2" "$(systemctl --root="$root" is-enabled "$1" 2>/dev/null)"; }
inside() { # inside COMMAND...      runs a program of the tree; what it writes goes to a folder in memory
	unshare --mount bash -c 'mount -t tmpfs tmpfs "$0/tmp" && mount -t tmpfs tmpfs "$0/run" && mount --bind /proc "$0/proc" &&
		exec chroot "$0" env -i PATH=/usr/bin:/usr/sbin HOME=/tmp XDG_RUNTIME_DIR=/tmp LANG=C.UTF-8 QT_QPA_PLATFORM=offscreen "$@"' "$root" "$@" 2>/dev/null
}

packages=$(rpm --root "$root" -qa --qf '%{name}\n' | sort -u)
for p in lin09-{release,logos,backgrounds,desktop,live,aero,shell,icons,apps,settings,firststart,setup,signin} \
	`# the apps that can be uninstalled` \
	lin09-{calculator,charmap,freecell,gadgets,mediaplayer,minesweeper,paint,photoviewer,remotedesktop,scan,snippingtool,solitaire,soundrecorder,spidersolitaire,stickynotes,wordpad} lin09-shell-gadgets \
	plymouth-theme-lin09 kernel-core kernel-modules kernel-modules-extra \
	thermald iio-sensor-proxy plasma-keyboard plasma-desktop konsole-part firefox flatpak appstream-data sane-airscan sane-backends-drivers-scanners \
	anaconda-live slitherer shim-x64 grub2-pc grub2-efi-x64 grub2-efi-ia32 power-profiles-daemon rpm-plugin-systemd-inhibit \
	`# Fedora's hardware support` \
	alsa-sof-firmware amd-gpu-firmware atheros-firmware b43-fwcutter b43-openfwwf brcmfmac-firmware cirrus-audio-firmware \
	intel-audio-firmware intel-gpu-firmware intel-lpmd intel-vsc-firmware iwlegacy-firmware iwlwifi-dvm-firmware \
	iwlwifi-mvm-firmware libertas-firmware mt7xxx-firmware nvidia-gpu-firmware nxpwireless-firmware qcom-wwan-firmware \
	realtek-firmware tiwilink-firmware usb_modeswitch linux-firmware microcode_ctl amd-ucode-firmware mesa-dri-drivers \
	mesa-vulkan-drivers ModemManager NetworkManager-wwan NetworkManager-ppp switcheroo-control bluez cups hplip \
	kamera fwupd smartmontools mdadm lvm2 cryptsetup open-vm-tools-desktop qemu-guest-agent spice-vdagent hyperv-daemons \
	virtualbox-guest-additions; do
	grep -qx "$p" <<<"$packages" || { echo "BAD   package $p is missing"; bad=1; }
done
unwanted=$(grep -E '^(libreoffice|akonadi|kdepim|kontact|kmail|korganizer|kleopatra|digikam|k3b|krusader|ktorrent|neochat|kmouth|qrca|kamoso|mediawriter|abrt|fedora-(release|logos|bookmarks|flathub)|toolbox|sos$|rsyslog|f45-backgrounds|plasma-workspace-wallpapers|xwaylandvideobridge|kunifiedpush|tuned|at$|minicom|kcalc|kcharselect|kfind|khelpcenter|kinfocenter|kolourpaint|kwalletmanager|kwrite$|gwenview|dragon|elisa-player|kpat|kmines|plasma-(discover|drkonqi|setup|systemmonitor|systemsettings|welcome)|ark$|dolphin|filelight|firewall-config|kde-(connect|partitionmanager)|kdebugsettings|kjournald|kmahjongg|konsole$|krdc|krfb|okular$|skanpage|spectacle)' <<<"$packages")
is "unwanted packages" "" "$unwanted"
echo "      $(wc -l <<<"$packages") packages, $(du -sxm "$root" 2>/dev/null | cut -f1) MiB"

is "name" 'Lin09 1.0' "$(. "$root/etc/os-release"; echo "$PRETTY_NAME")"
has "number of the build" usr/lib/os-release '^LIN09_BUILD=[0-9]'
is "release" 'Lin09 release 1.0 (Fedora-45-based)' "$(cat "$root/etc/system-release")"
is "kernels" 1 "$(ls -d "$root"/usr/lib/modules/*/ | wc -l)"
is "kernel signed by" "kernel-signer" "$(pesign -S -i "$root"/usr/lib/modules/*/vmlinuz 2>/dev/null | grep -oE 'kernel-signer|Fedora Secure Boot' | head -1)"
# drivers for all PCs: graphics; network; Bluetooth and mobile broadband; sound; input; storage; virtual machines; file systems
for driver in i915 xe amdgpu radeon nouveau simpledrm \
	e1000e igb igc r8169 atlantic tg3 bnx2 sky2 alx iwlwifi iwlmvm iwldvm iwlmld ath9k ath10k_pci ath11k_pci ath12k mt7921e mt7925e \
	mt76x2u rtw88_pci rtw89_pci rtl8xxxu brcmfmac brcmsmac b43 mwifiex_pcie r8152 asix cdc_ether cdc_ncm \
	btusb btintel btmtk btrtl cdc_mbim qmi_wwan option \
	snd_hda_intel snd_usb_audio snd_sof_pci_intel_tgl snd_sof_amd_renoir snd_soc_avs \
	hid_multitouch hid_sensor_hub i2c_hid_acpi psmouse xpad hid_playstation hid_logitech_dj wacom uvcvideo \
	ahci nvme vmd usb_storage uas sdhci_pci rtsx_pci ufshcd_pci xhci_pci thunderbolt firewire_ohci megaraid_sas mpt3sas \
	virtio_blk virtio_scsi virtio_net virtio_gpu vmwgfx vboxguest hv_netvsc hyperv_drm bochs qxl \
	asus_wmi thinkpad_acpi ideapad_laptop dell_laptop hp_wmi acer_wmi battery ac \
	squashfs overlay loop btrfs ext4 xfs vfat exfat ntfs3 isofs udf dm_crypt raid1; do
	grep -qE "(^|/)${driver//_/[-_]}\.ko" "$root"/usr/lib/modules/*/modules.{dep,builtin} ||
		{ echo "BAD   driver $driver is missing"; bad=1; }
done
is "boot screen" lin09 "$(chroot "$root" plymouth-set-default-theme)"
has "boot screen scale" etc/plymouth/plymouthd.conf '^DeviceScale=1'
is "wallpaper link" Lin09 "$(readlink "$root/usr/share/wallpapers/Default")"
is "files and folders that everybody can write" "" "$(cd "$root" && find . -xdev \( -path ./dev -o -path ./proc -o -path ./sys -o -path ./run -o -path ./tmp -o -path ./image \) -prune -o \
	-perm -0002 ! -type l ! \( -type d -perm -1000 \) -print | head -20 | paste -sd ' ')"
is "time zone" Europe/Budapest "$(readlink "$root/etc/localtime" | sed 's|.*/zoneinfo/||')"
has "language" etc/locale.conf '^LANG="\?en_US.UTF-8'
has "keyboard of the console" etc/vconsole.conf '^XKBLAYOUT=us,hu'
has "keyboard of the desktop" etc/X11/xorg.conf.d/00-keyboard.conf 'us,hu'
is "machine id" uninitialized "$(cat "$root/etc/machine-id")"
is "root password" locked "$(chroot "$root" passwd -S root | awk '{print $2}' | sed 's/^L.*/locked/')"
has "installer steps" usr/share/anaconda/interactive-defaults.ks 'remove lin09-live'
has "keyboard of the setup" etc/xdg/plasma-workspace/env/lin09-keyboard.sh 'X11 Layout'
has "memory settings" usr/lib/sysctl.d/60-lin09-memory.conf 'vm.swappiness = 180'
has "live session" etc/sysconfig/livesys 'kde'
has "source of Lin09 updates" etc/yum.repos.d/lin09.repo '^baseurl=https://.*/lin09/'
is "key of Lin09 updates" 1 "$(rpm --root "$root" -qa gpg-pubkey --qf '%{summary}\n' | grep -c '^Lin09 packages')"
is "start of the system" graphical.target "$(basename "$(readlink "$root/etc/systemd/system/default.target")")"
is "Flathub" flathub.flatpakrepo "$(ls "$root/etc/flatpak/remotes.d")"
for zone in home public work; do
	has "firewall for $zone" etc/firewalld/zones/$zone.xml samba-client
	is "port for SSH in $zone" "" "$(grep -o ssh "$root/etc/firewalld/zones/$zone.xml")"
done
is "firewall zone" public "$(sed -n 's/^DefaultZone=//p' "$root/etc/firewalld/firewalld.conf")"

unit power-profiles-daemon.service enabled
unit thermald.service enabled
unit smartd.service enabled
unit mdmonitor.service enabled
unit lvm2-monitor.service enabled
unit ModemManager.service enabled
unit switcheroo-control.service enabled
unit vmtoolsd.service enabled
unit NetworkManager.service enabled
unit livesys.service enabled
unit lin09-firststart.service enabled
unit lin09-signin.service enabled
unit lin09-signin.path enabled
unit display-manager.service alias
is "looks for updates" lin09-update.timer "$(find "$root"/etc/systemd/user -name lin09-update.timer -printf '%f\n' | head -1)"
unit firewalld.service enabled
unit sshd.service disabled
while read -r name; do
	unit "$name" disabled
done < <(awk '$1 == "disable" { print $2 }' "$root"/usr/lib/systemd/system-preset/80-lin09-*.preset)

# our programs: every settings page of the system has its place in the Control Panel, and nothing points to nowhere
"$(dirname "$0")/check-help.sh" "$root" || bad=1
"$(dirname "$0")/check-icons.py" "$root" || bad=1
"$(dirname "$0")/check-programs.py" "$root" "$(dirname "$0")/../packages" || bad=1
modules=$(inside lin09-controlpanel --modules | cut -f1 | sort -u)
is "settings pages in the Control Panel" "" "$(inside kcmshell6 --list | awk '/^[a-z]/ { print $1 }' | grep -vxF -e "$modules" | paste -sd ' ')"
echo "      $(wc -l <<<"$modules") settings pages"
# what our programs start
for program in bash efibootmgr flatpak fwupdmgr gio gtk-launch ksecretd liveinst locale lpstat \
	nmcli orca pactl pkexec plasma-apply-wallpaperimage plasma-print-queue \
	plymouth rpm sdl-freerdp systemctl systemsettings systemd-run wpctl xdg-email xdg-open \
	`# the setup` \
	anaconda grub2-install grub2-mkconfig mkfs.btrfs mkfs.exfat mkfs.ext4 mkfs.vfat mkfs.xfs ntfs-3g os-prober systemd-inhibit \
	$(grep -hoE '\brun\("[a-z0-9._-]+"' "$root"/usr/share/lin09/setup/engine/*.py | cut -d'"' -f2 | sort -u); do
	inside bash -c 'command -v "$0" >/dev/null' "$program" || { echo "BAD   program $program is missing"; bad=1; }
done
while read -r file; do
	# the hidden ones only take programs out of the menus, some of which come later
	[[ -f $root$file && $file != /usr/share/lin09/hidden/* ]] || continue
	program=$(sed -n '/^\[Desktop Entry\]/,/^\[/ s/^Exec=\([^ ]*\).*/\1/p' "$root$file" | head -1)
	[[ -z $program ]] || inside bash -c 'command -v "$0" >/dev/null' "$program" || { echo "BAD   $file starts $program, which is missing"; bad=1; }
done < <(rpm --root "$root" -qa 'lin09-*' --qf '[%{filenames}\n]' | grep '\.desktop$')

# links in our own packages
is "links that point nowhere" "" "$(rpm --root "$root" -qa 'lin09-*' 'plymouth-theme-lin09' --qf '[%{filenames} %{filelinktos}\n]' | awk 'NF == 2 && $2 != "/dev/null" {print $1}' |
	inside bash -c 'while read -r link; do [[ -e $link ]] || echo "$link"; done' | paste -sd ' ')"
exit $bad
