#!/usr/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copy the published update site into SITE, so packages that do not build
# this time keep their last working version. An empty site is fine.
# Usage: mirror-site.sh URL SITE
set -euo pipefail
url=$1
site=$(realpath -m "$2")
dest=$site/release/45/x86_64
mkdir -p "$dest"
# Only a clear "not found" means that there is no site yet. After any other
# error an empty copy would throw away the published packages.
code=$(curl -sSL --retry 5 --retry-all-errors -o /dev/null -w '%{http_code}' "$url/release/45/x86_64/repodata/repomd.xml") || true
case $code in
200) ;;
404) echo "no site yet"; exit 0 ;;
*) echo "The update site answers $code. Stopping." >&2; exit 1 ;;
esac
dnf -q reposync --repofrompath="lin09old,$url/release/45/x86_64/" --repo=lin09old \
	--download-path="$dest" --norepopath --setopt=lin09old.gpgcheck=0
curl -fsSL "$url/buildenv.txt" -o "$site/buildenv.txt" || true
ls "$dest"
