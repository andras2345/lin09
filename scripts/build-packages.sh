#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the Lin09 packages into repo/lin09. Run this in the Fedora build container.
# Usage: build-packages.sh [PACKAGE...]      without names: all of them
set -euo pipefail
umask 022

top=$(realpath "$(dirname "$0")/..")
repo=$top/repo/lin09
names=("$@")
# Later packages need earlier ones to compile.
((${#names[@]})) || names=(lin09-release lin09-artwork lin09-icons lin09-aero lin09-shell lin09-apps lin09-signin lin09-desktop lin09-wine-gecko)

python3 -I "$top/scripts/check-qml.py"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$repo"
[[ -d $repo/repodata ]] || createrepo_c --quiet "$repo"

# The pictures are drawn by scripts; draw them again only when a script changed.
art=$top/art/out
draw() {
	local script=$top/art/$1 stamp=$art/.${1%.py}
	[[ -e $stamp && ! $script -nt $stamp ]] && return
	python3 -I "$script" "$2"
	touch "$stamp"
}

for name in "${names[@]}"; do
	spec=$top/packages/$name/$name.spec
	version=$(rpmspec -q --srpm --qf '%{version}' "$spec")
	src=$work/$name-$version
	mkdir -p "$src" "$work/SOURCES"
	cp -r "$top/packages/$name/." "$src"
	cp "$top/COPYING" "$src"
	rm "$src/$name.spec"
	find "$src" -name __pycache__ -prune -exec rm -r {} +

	case $name in
	lin09-artwork)
		draw make-art.py "$art"
		draw make-themes.py "$art/themes"
		cp -r "$art" "$src/out"
		cp "$top"/art/make-*.py "$src"
		;;
	lin09-signin)
		draw make-art.py "$art"
		cp "$art/signin/ring.png" "$src/module"
		;;
	lin09-desktop)
		draw make-art.py "$art"
		theme=$src/look-and-feel/org.lin09.desktop/contents
		if [[ ! -e $theme/previews/preview.png ]]; then
			mkdir -p "$theme/previews"
			magick "$art/wallpaper/screenshot.jpg" -resize 600x "$theme/previews/preview.png"
			magick "$art/wallpaper/3840x2160.jpg" -resize 1920x "$theme/previews/fullscreenpreview.jpg"
			cp "$theme/previews/preview.png" "$theme/previews/splash.png"
		fi
		;;
	esac

	# Files of others that are too large for this source. Each line has a checksum and an address.
	if [[ -e $src/downloads ]]; then
		while read -r sum url; do
			file=$work/SOURCES/${url##*/}
			curl --fail --silent --show-error --location --retry 3 --output "$file" "$url"
			sha256sum --check --quiet <<<"$sum  $file" || { echo "$url is not the file that it was"; exit 1; }
		done <"$src/downloads"
	fi

	tar --sort=name --owner=0 --group=0 --mtime='2026-12-27 00:00Z' \
		-C "$work" -czf "$work/SOURCES/$name-$version.tar.gz" "$name-$version"
	dnf --quiet --assumeyes --refresh --repofrompath="lin09-build,file://$repo" --setopt=lin09-build.gpgcheck=0 \
		builddep "$spec" >"$work/$name.log" 2>&1 || { tail -20 "$work/$name.log"; exit 1; }
	# without separate debug packages, which would only fill the update site; User Account Control shows the vendor as publisher
	rpmbuild --define "_topdir $work" --define 'debug_package %{nil}' --define 'vendor Lin09' \
		--define "disttag $("$top/scripts/check-releases.sh" --mark "$name")" -ba "$spec" >"$work/$name.log" 2>&1 ||
		{ tail -40 "$work/$name.log"; exit 1; }
	grep '^warning:' "$work/$name.log" || true

	for new in "$work"/RPMS/*/*.rpm; do
		rm -f "$repo/$(rpm -qp --qf '%{name}' "$new")"-[0-9]*.rpm
		mv "$new" "$repo"
	done
	createrepo_c --quiet "$repo"
done
ls -l "$repo" | awk '/rpm$/ {print $5, $9}'
