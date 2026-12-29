#!/bin/bash
# Checks a finished Lin09 ISO without starting it: start files, start menu,
# the kernel with its drivers, the packed system and the checksum.
#
# Usage: check-iso.sh FILE.iso        (in the build container, as root)

set -u
iso=$(realpath "$1")
work=$(mktemp -d /var/tmp/check-iso.XXXXXX)
mnt=$work/iso esp=$work/esp live=$work/live
mkdir "$esp"
bad=0

ok() { echo "ok    $*"; }
fail() { echo "BAD   $*"; bad=1; }
check() { # check DESCRIPTION COMMAND...
	local text=$1
	shift
	if "$@" >/dev/null 2>&1; then ok "$text"; else fail "$text"; fi
}
trap 'rm -rf "$work"' EXIT

echo "      $(basename "$iso"), $(( $(stat -c %s "$iso") / 1000000 )) MB"

# The checksum inside the ISO, used by "Check the USB stick"
checkisomd5 "$iso" >"$work/md5.txt" 2>&1 &
md5=$!

# Read with tools instead of mounting: the machine that builds may not have the
# file system modules
xorriso -osirrox on -indev "$iso" -extract / "$mnt" >/dev/null 2>&1 || { fail "the ISO can be opened"; exit 1; }
chmod -R u+rwX "$mnt"
check "volume name Lin09-1.0" test "$(blkid -s LABEL -o value "$iso")" = "Lin09-1.0"

# How firmware starts it: a GPT with an EFI partition for USB sticks, El Torito
# entries for DVDs and virtual CD drives, and a start sector for older computers
xorriso -indev "$iso" -report_el_torito plain -report_system_area plain >"$work/boot.txt" 2>/dev/null
check "EFI entry for virtual CD drives" grep -q "El Torito boot img.*UEFI" "$work/boot.txt"
check "BIOS entry for DVDs and virtual CD drives" grep -q "El Torito boot img.*BIOS" "$work/boot.txt"
check "start sector for computers without UEFI" bash -c 'test "$(head -c 440 "$1" | tr -d "\0" | wc -c)" -gt 100' _ "$iso"
check "GPT partition table for USB sticks" grep -q "System area summary:.*GPT" "$work/boot.txt"
start=$(sfdisk --json "$iso" 2>/dev/null | python3 -c '
import json, sys
for part in json.load(sys.stdin)["partitiontable"]["partitions"]:
    if part["type"].upper().startswith(("C12A7328", "EF")):
        print(part["start"], part["size"])
        break')
if [ -n "$start" ]; then
	ok "EFI partition at sector ${start% *}"
	dd if="$iso" of="$work/esp.img" bs=512 skip="${start% *}" count="${start#* }" status=none
	if mcopy -s -n -Q -i "$work/esp.img" ::/EFI "$esp/" >/dev/null 2>&1; then
		for file in EFI/BOOT/BOOTX64.EFI EFI/BOOT/grubx64.efi; do
			found=$(find "$esp" -ipath "$esp/$file" | head -1)
			if [ -z "$found" ]; then
				fail "$file on the EFI partition"
			elif pesign -S -i "$found" 2>/dev/null | grep -qE "Microsoft|fedora-signer|Fedora Secure Boot"; then
				ok "$file is there and signed"
			else
				fail "$file is signed"
			fi
		done
	else
		fail "the EFI partition can be opened"
	fi
else
	fail "EFI partition"
fi

# Start menu
menu=$(find "$mnt" -name grub.cfg -not -path "*/themes/*" | head -1)
check "start menu found" test -n "$menu"
check "start menu has no leftover placeholders" bash -c '! grep -q "@[A-Z_]*@\|\${[a-z_]*}" "$1"' _ "$menu"
check "start menu names the right volume" grep -q "Lin09-1.0" "$menu"
while read -r file; do
	check "start menu file $file" test -s "$mnt$file"
done < <(grep -oE "/boot/x86_64/loader/[A-Za-z0-9._-]+" "$menu" | sort -u)

# The kernel and its start file
for kernel in "$mnt"/boot/x86_64/loader/linux*; do
	name=$(basename "$kernel")
	release=$(file -bL "$kernel" | grep -oE "version [^ ]+" | cut -d' ' -f2)
	initrd=$(dirname "$kernel")/initrd${name#linux}
	lsinitrd "$initrd" >"$work/list$name.txt" 2>/dev/null
	# drivers that are a part of the kernel itself
	lsinitrd -f "usr/lib/modules/$release/modules.builtin" "$initrd" >>"$work/list$name.txt" 2>/dev/null
	missing=
	for item in squashfs.ko overlay.ko loop.ko usb-storage.ko uas.ko nvme.ko \
		i915.ko amdgpu.ko nouveau.ko virtio_blk.ko virtio_scsi.ko sdhci-pci.ko mmc_block.ko vmd.ko hid-multitouch.ko \
		dmsquash-live plymouth/themes/lin09 "lib/modules/$release/"; do
		grep -q -- "$item" "$work/list$name.txt" || missing+=" $item"
	done
	if [ -z "$missing" ]; then
		ok "$name is $release, start file $(( $(stat -c %s "$initrd") / 1000000 )) MB has all parts"
	else
		fail "$name ($release): start file lacks$missing"
	fi
done

# The packed system
packed=$mnt/LiveOS/squashfs.img
wanted="etc/shadow etc/machine-id etc/environment etc/profile.d etc/dnf etc/pki/ca-trust/source
	usr/lib/os-release usr/bin/liveinst usr/sbin/liveinst usr/bin/bash"
# shellcheck disable=SC2086
if unsquashfs -n -d "$live" "$packed" $wanted >"$work/unpack.txt" 2>&1; then
	ok "packed system opens ($(( $(stat -c %s "$packed") / 1000000 )) MB)"
	unsquashfs -ll "$packed" 2>/dev/null | awk '{ sub("^squashfs-root/", "", $6); print $1, $6 }' >"$work/files.txt"
	check "it is Lin09" grep -q '^NAME="Lin09"' "$live/usr/lib/os-release"
	check "the kernel is inside" test "$(grep -cE '^d[^ ]* usr/lib/modules/[^/]+$' "$work/files.txt")" = 1
	check "no build proxy or certificate inside" bash -c '! grep -rqsiE "agent.?proxy|/\.?ccr/" "$1/etc"' _ "$live"
	check "no machine id inside" bash -c '! grep -qE "^[0-9a-f]{32}$" "$1/etc/machine-id"' _ "$live"
	check "root is locked" grep -qE '^root:[!*]' "$live/etc/shadow"
	check "installer is inside" grep -qE ' usr/s?bin/liveinst$' "$work/files.txt"
	check "no build leftovers" bash -c '! grep -qE "^[^ ]+ (image|\.buildenv|\.kconfig|tmp/[^.]|run/)" "$1"' _ "$work/files.txt"
	selinux=$(getfattr -n security.selinux --only-values "$live/usr/bin/bash" 2>/dev/null | tr -d '\0')
	check "SELinux labels are inside (bash: ${selinux:-none})" test "${selinux#*shell_exec_t}" != "$selinux"
else
	fail "the packed system can be opened: $(tail -1 "$work/unpack.txt")"
fi

if wait "$md5"; then ok "checksum of the whole ISO"; else fail "checksum of the whole ISO: $(tail -1 "$work/md5.txt")"; fi
exit "$bad"
