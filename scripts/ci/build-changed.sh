#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Decide which Lin09 packages to build and build them into repo/lin09.
#  - a package whose version-release is not on the site yet: build it
#  - a package whose build libraries changed (Qt, KDE Frameworks, Plasma):
#    build it with release suffix .bRUN, so installed systems update
#  - patched KDE packages: scripts/build-patched.sh decides by Fedora's version
# Usage: build-changed.sh SITE        (env: RUN, FORCE)
set -euo pipefail
top=$(realpath "$(dirname "$0")/../..")
site=$(realpath "$1")
published=$site/release/45/x86_64
mkdir -p "$published"
cd "$top"

# What the C++ packages build against. If this changes, they are rebuilt.
# lin09-aero requires the exact KWin version it was built with.
envkey=$(dnf -q repoquery --latest-limit=1 --arch=x86_64,noarch --qf '%{name}-%{version}-%{release}\n' \
	qt6-qtbase-devel qt6-qtdeclarative-devel kf6-kcoreaddons-devel libplasma-devel kwin-devel | sort | sha256sum | cut -c1-16)
oldkey=$(cat "$site/buildenv.txt" 2>/dev/null || true)
echo "build libraries: $envkey (published: ${oldkey:-none})"

# Packages that no longer have a spec here (for example lin09-surface) leave
# the site. Patched KDE packages are kept; build-patched.sh manages them.
for rpm in "$published"/*.rpm; do
	[[ -e $rpm ]] || continue
	name=$(rpm -qp --qf '%{sourcerpm}' "$rpm" 2>/dev/null | sed -E 's/-[^-]+-[^-]+\.src\.rpm$//')
	[[ -n $name ]] || continue
	if [[ $name == lin09-* || $name == plymouth-theme-lin09 ]] && [[ ! -e packages/$name/$name.spec ]]; then
		echo "$name: no longer in the source, removing $(basename "$rpm")"
		rm -f "$rpm"
	fi
done

# Source packages on the site, without the rebuild number: a rebuild of
# Release 5 is published as Release 5.N (N = run number). A plain number
# sorts newer than "fc45", so 5.12.fc45 > 5.fc45 and 6.fc45 > 5.12.fc45.
published_src=$(find "$published" -name '*.rpm' -exec rpm -qp --nosignature --qf '%{sourcerpm}\n' {} + 2>/dev/null |
	sed -E 's/-([0-9]+)\.[0-9]+(\.fc[0-9]+)?\.src\.rpm$/-\1\2.src.rpm/' | sort -u)

build=()
for spec in packages/*/*.spec; do
	[[ -e $spec ]] || continue
	name=$(basename "$spec" .spec)
	nvr=$(rpmspec -q --srpm --qf '%{name}-%{version}-%{release}' "$spec")
	if [[ ${FORCE:-false} == true ]] || ! grep -qxF "$nvr.src.rpm" <<<"$published_src"; then
		echo "$name: new version $nvr"
		build+=("$name")
	elif [[ $envkey != "$oldkey" ]] && grep -qE '^BuildRequires:.*(qt6|kf6|plasma|kwin|KF6|Qt6|Plasma|KDecoration|KWin)' "$spec"; then
		echo "$name: build libraries changed, rebuilding as Release N.$RUN"
		sed -i -E "s/^(Release:[[:space:]]*[0-9]+)/\1.$RUN/" "$spec"
		build+=("$name")
	fi
done

if ((${#build[@]})); then
	# Keep the build order of build-packages.sh: later packages need earlier ones.
	order=$(sed -nE 's/^\(\(\$\{#names\[@\]\}\)\) \|\| names=\((.*)\)$/\1/p' scripts/build-packages.sh)
	sorted=()
	for name in $order; do
		[[ " ${build[*]} " == *" $name "* ]] && sorted+=("$name")
	done
	for name in "${build[@]}"; do
		[[ " ${sorted[*]} " == *" $name "* ]] || sorted+=("$name")
	done
	# Later packages build against earlier ones. Give the build the published
	# packages, and take back out those that were not rebuilt.
	mkdir -p repo/lin09
	cp -n "$published"/*.rpm repo/lin09/ 2>/dev/null || true
	createrepo_c --quiet repo/lin09
	scripts/build-packages.sh "${sorted[@]}"
	for rpm in repo/lin09/*.rpm; do
		if [[ -e $published/$(basename "$rpm") ]] && cmp -s "$rpm" "$published/$(basename "$rpm")"; then
			rm -f "$rpm"
		fi
	done
else
	echo "nothing new to build"
	mkdir -p repo/lin09
fi

if [[ -x scripts/build-patched.sh ]]; then
	scripts/build-patched.sh --site "$published" --out repo/lin09 ||
		echo "::warning::patched KDE packages failed; the site keeps the last working ones"
fi
echo "$envkey" > "$site/buildenv.txt"
