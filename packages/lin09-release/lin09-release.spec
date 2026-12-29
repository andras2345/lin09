# The identity of the system: what it calls itself and which Fedora it is built on.
%global fedora_base 45
%global fedora_eol  2027-12-08
# Counts the builds that people get: "About Lin09" shows it, and Lin09 Update reads it from the release of this package.
# For corrections between two builds, add a second number to the release: "1.1".
%global build_number 1

Name:           lin09-release
Version:        1.0
Release:        %{build_number}%{?dist}
Summary:        Lin09 release files
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch

# Fedora tools ask for these names to learn which repositories to use.
Provides:       system-release
Provides:       system-release(%{fedora_base})
Provides:       system-release(releasever) = %{fedora_base}
Conflicts:      fedora-release
Conflicts:      fedora-release-common
Conflicts:      fedora-release-identity
Conflicts:      generic-release
Conflicts:      generic-release-common
Requires:       fedora-repos(%{fedora_base})
Requires:       redhat-systemd-presets
Requires:       redhat-systemd-presets-desktop

%description
Tells the system that it is Lin09, and tells package tools that it is built
from Fedora %{fedora_base} packages. Adds the source of Lin09's own updates.

%prep
%autosetup

%build

%install
install -d %{buildroot}%{_prefix}/lib %{buildroot}%{_sysconfdir}

echo "Lin09 release %{version} (Fedora-%{fedora_base}-based)" > %{buildroot}%{_prefix}/lib/lin09-release
# (the installer takes the last number after a space as the version)
echo "cpe:/o:lin09:lin09:%{version}" > %{buildroot}%{_prefix}/lib/system-release-cpe
ln -s lin09-release %{buildroot}%{_prefix}/lib/fedora-release
ln -s ../usr/lib/lin09-release %{buildroot}%{_sysconfdir}/lin09-release
ln -s ../usr/lib/lin09-release %{buildroot}%{_sysconfdir}/fedora-release
ln -s ../usr/lib/lin09-release %{buildroot}%{_sysconfdir}/redhat-release
ln -s ../usr/lib/lin09-release %{buildroot}%{_sysconfdir}/system-release
ln -s ../usr/lib/system-release-cpe %{buildroot}%{_sysconfdir}/system-release-cpe

# VERSION_ID stays the Fedora number: package tools and other software pick
# their downloads by it. VERSION and PRETTY_NAME carry the Lin09 number.
cat > %{buildroot}%{_prefix}/lib/os-release <<EOF
NAME="Lin09"
VERSION="%{version}"
ID=lin09
ID_LIKE=fedora
VERSION_ID=%{fedora_base}
PRETTY_NAME="Lin09 %{version}"
ANSI_COLOR="0;38;2;42;134;230"
LOGO=lin09-logo-icon
CPE_NAME="cpe:/o:lin09:lin09:%{version}"
DEFAULT_HOSTNAME="lin09"
SUPPORT_END=%{fedora_eol}
LIN09_BUILD=%{build_number}
EOF
ln -s ../usr/lib/os-release %{buildroot}%{_sysconfdir}/os-release

printf '\\S\nKernel \\r on \\m (\\l)\n\n' > %{buildroot}%{_prefix}/lib/issue
printf '\\S\nKernel \\r on \\m (\\l)\n' > %{buildroot}%{_prefix}/lib/issue.net
ln -s ../usr/lib/issue %{buildroot}%{_sysconfdir}/issue
ln -s ../usr/lib/issue.net %{buildroot}%{_sysconfdir}/issue.net

# RPM macros, the same values as Fedora so that Fedora source packages rebuild unchanged
install -d %{buildroot}%{_rpmconfigdir}/macros.d
cat > %{buildroot}%{_rpmconfigdir}/macros.d/macros.dist <<'EOF'
# dist macros.

%%__bootstrap         ~bootstrap
%%fedora              %{fedora_base}
%%fc%{fedora_base}                1
%%distcore            .fc%%{fedora}
%%dist                %%{!?distprefix0:%%{?distprefix}}%%{expand:%%{lua:for i=0,9999 do print("%%{?distprefix" .. i .."}") end}}%%{distcore}%%{?with_bootstrap:%%{__bootstrap}}%%{?buildrelease:+build%%{buildrelease}}
%%dist_vendor         Lin09
%%dist_name           Lin09
%%dist_purl_namespace fedora
%%dist_debuginfod_url ima:enforcing https://debuginfod.fedoraproject.org/ ima:ignore
EOF

# package manager defaults, as in Fedora
install -d %{buildroot}%{_datadir}/dnf5/libdnf.conf.d
cat > %{buildroot}%{_datadir}/dnf5/libdnf.conf.d/20-lin09-defaults.conf <<'EOF'
[main]
best=False
pkg_gpgcheck=True
skip_if_unavailable=True
EOF

# "dnf copr" builds its addresses from the distribution name
install -d %{buildroot}%{_datadir}/dnf/plugins
cat > %{buildroot}%{_datadir}/dnf/plugins/copr.vendor.conf <<'EOF'
[main]
distribution = fedora
releasever = %{fedora_base}
EOF

# packages that a normal removal must not take away
install -d %{buildroot}%{_sysconfdir}/dnf/protected.d
printf 'plasma-desktop\nlin09-release\nlin09-desktop\n' > %{buildroot}%{_sysconfdir}/dnf/protected.d/lin09.conf

# updates of Lin09's own packages
install -Dpm644 lin09.repo -t %{buildroot}%{_sysconfdir}/yum.repos.d
install -Dpm644 RPM-GPG-KEY-lin09 -t %{buildroot}%{_sysconfdir}/pki/rpm-gpg

%files
%{_prefix}/lib/lin09-release
%{_prefix}/lib/fedora-release
%{_prefix}/lib/system-release-cpe
%{_prefix}/lib/os-release
%{_prefix}/lib/issue
%{_prefix}/lib/issue.net
%{_sysconfdir}/os-release
%{_sysconfdir}/lin09-release
%{_sysconfdir}/fedora-release
%{_sysconfdir}/redhat-release
%{_sysconfdir}/system-release
%{_sysconfdir}/system-release-cpe
%config(noreplace) %{_sysconfdir}/issue
%config(noreplace) %{_sysconfdir}/issue.net
%{_rpmconfigdir}/macros.d/macros.dist
%dir %{_datadir}/dnf5
%dir %{_datadir}/dnf5/libdnf.conf.d
%{_datadir}/dnf5/libdnf.conf.d/20-lin09-defaults.conf
%dir %{_datadir}/dnf
%dir %{_datadir}/dnf/plugins
%{_datadir}/dnf/plugins/copr.vendor.conf
%dir %{_sysconfdir}/dnf
%dir %{_sysconfdir}/dnf/protected.d
%{_sysconfdir}/dnf/protected.d/lin09.conf
%dir %{_sysconfdir}/yum.repos.d
%config(noreplace) %{_sysconfdir}/yum.repos.d/lin09.repo
%dir %{_sysconfdir}/pki/rpm-gpg
%{_sysconfdir}/pki/rpm-gpg/RPM-GPG-KEY-lin09

%changelog
* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- First Lin09 release files, on Fedora 45
