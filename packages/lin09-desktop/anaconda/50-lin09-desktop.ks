%post --nochroot
# The new system starts with the time zone that the live system uses.
# The first start asks for it again.
root=${ANA_INSTALL_PATH:-/mnt/sysroot}
zone=$(readlink /etc/localtime)
if [ -n "$zone" ] && [ -e "$root/usr/share/zoneinfo/${zone##*/zoneinfo/}" ]; then
    ln -sfn "../usr/share/zoneinfo/${zone##*/zoneinfo/}" "$root/etc/localtime"
fi
%end
