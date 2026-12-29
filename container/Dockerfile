# The Fedora container that builds and tests Lin09.
FROM fedora:45
RUN dnf -y install \
	kiwi kiwi-cli kiwi-systemdeps distribution-gpg-keys dnf5-plugins \
	rpm-build rpmdevtools createrepo_c attr \
	librsvg2-tools ImageMagick libjxl-utils python3-fonttools python3-numpy python3-pillow \
	google-noto-sans-vf-fonts default-fonts-core-sans \
	plymouth plymouth-devel plymouth-plugin-label plymouth-plugin-script xorg-x11-server-Xvfb xwd \
	pesign sbsigntools isomd5sum mtools xorriso \
	qemu-system-x86-core edk2-ovmf
CMD ["sleep", "infinity"]
