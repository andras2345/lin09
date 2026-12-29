#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# The pre-release builds look for updates at SITE/45/x86_64, apart from the
# public builds. Lay out that address again with the packages it has now, or
# with the packages in FOLDER instead.
# Usage: old-address.sh URL SITE [FOLDER]
set -euo pipefail
: "${LIN09_SIGNING_KEY:?no signing key}"
url=$1/45/x86_64
dest=$(realpath -m "$2")/45/x86_64
rm -rf "$dest"
mkdir -p "$dest"
GNUPGHOME=$(mktemp -d)
export GNUPGHOME
trap 'rm -rf "$GNUPGHOME"' EXIT
gpg --batch --quiet --import <<<"$LIN09_SIGNING_KEY"
key=$(gpg --list-secret-keys --with-colons | awk -F: '/^sec/ {print $5; exit}')
if [[ $# -gt 2 ]]; then
	cp "$3"/*.rpm "$dest"
	rpmsign --define "_gpg_name $key" --addsign "$dest"/*.rpm
else
	dnf -q reposync --repofrompath="lin09pr,$url/" --repo=lin09pr \
		--download-path="$dest" --norepopath --setopt=lin09pr.gpgcheck=0
fi
createrepo_c --quiet "$dest"
gpg --batch --yes --detach-sign --armor -u "$key" "$dest/repodata/repomd.xml"
ls -l "$dest"
