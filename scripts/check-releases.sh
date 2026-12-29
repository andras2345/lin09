#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Installed systems get a changed package only when its number is higher. This finds packages that were changed since they
# were published but still have the same Release in their spec. Run it before a new version goes out.
#
#   check-releases.sh FOLDER        FOLDER has the published packages, for example a copy of the update site
#   check-releases.sh --mark NAME   prints the mark of a package's source; build-packages.sh stores it in the packages
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."

# A rebuild for new libraries (Release 5.12) counts as the same source.
mark() {
	local from=("packages/$1") file
	[[ $1 != lin09-artwork ]] || from+=(art/*.py)
	find "${from[@]}" -type f -not -path '*/__pycache__/*' | sort | while read -r file; do
		echo "$file"
		sed -E 's/^(Release:[[:space:]]*[0-9]+)\.[0-9]+/\1/' "$file" | sha256sum
	done | sha256sum | cut -c1-16
}

[[ $1 != --mark ]] || { mark "$2"; exit; }

wrong=0
while read -r source published; do
	source=$(sed -E 's/-([0-9]+)\.[0-9]+(\.fc[0-9]+)?\.src\.rpm$/-\1\2/; s/\.src\.rpm$//' <<<"$source")
	name=${source%-*-*}
	spec=packages/$name/$name.spec
	[[ -e $spec && $published != '(none)' ]] || continue
	[[ $source == "$(rpmspec -q --srpm --qf '%{name}-%{version}-%{release}' "$spec")" ]] || continue
	[[ $published != "$(mark "$name")" ]] || continue
	echo "$name was changed, but ${source#"$name"-} is already published: raise Release in $spec"
	wrong=1
done < <(find "$1" -name '*.rpm' -exec rpm -qp --nosignature --qf '%{sourcerpm} %{disttag}\n' {} + | sort -u)
((wrong)) || echo "Releases: all right"
exit $wrong
