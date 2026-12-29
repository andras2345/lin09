#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Sign the packages in REPO and lay out the update site in SITE.
# The private signing key comes from $LIN09_SIGNING_KEY (an Actions secret).
# Usage: publish-repo.sh REPO SITE
set -euo pipefail

repo=$(realpath "$1")
site=$(realpath -m "$2")
: "${LIN09_SIGNING_KEY:?no signing key}"

export GNUPGHOME=$(mktemp -d)
trap 'rm -rf "$GNUPGHOME"' EXIT
printf '%s\n' "$LIN09_SIGNING_KEY" | gpg --batch --import
key=$(gpg --list-secret-keys --with-colons | awk -F: '/^sec/ {print $5; exit}')

dest=$site/release/45/x86_64
mkdir -p "$dest"
shopt -s nullglob
new=("$repo"/*.rpm)
if ((${#new[@]})); then
	rpmsign --define "_gpg_name $key" --addsign "${new[@]}"
	cp "${new[@]}" "$dest"
fi
# Keep the two newest builds of each package, so a bad update can be undone
# with "dnf downgrade".
dnf -q repomanage --old --keep=2 "$dest" 2>/dev/null | xargs -r rm -f
createrepo_c --quiet "$dest"
# What each update changes, for "Show all details" in Lin09 Update
"$(dirname "$0")/update-texts.py" "$dest" > "$GNUPGHOME/updateinfo.xml"
modifyrepo_c --mdtype=updateinfo "$GNUPGHOME/updateinfo.xml" "$dest/repodata"
gpg --batch --yes --detach-sign --armor -u "$key" "$dest/repodata/repomd.xml"

gpg --export --armor "$key" > "$site/RPM-GPG-KEY-lin09"
touch "$site/.nojekyll"
printf '<!doctype html><title>Lin09 updates</title><p>Lin09 package updates. Not a web page for people.</p>\n' > "$site/index.html"
