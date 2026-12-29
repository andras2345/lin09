# Gecko shows web pages and help files in programs for Windows. Fedora compiles its own for Wine, and the one in Fedora 45
# (2.47.4-11) crashes as soon as a page opens. These packages have the files of the Wine project instead.
#
# They have the names of Fedora's packages and a high Release, so Wine takes them, and who has Wine already gets them as an
# update. A Wine that wants a newer Gecko gets it from Fedora again, because the higher Version wins. Then this can go.
#
# Fedora's packages have an installer that copies Gecko into the folder of every user. Wine also takes it from here directly.
Name:           lin09-wine-gecko
Version:        2.47.4
Release:        90%{?dist}
Summary:        Web pages in Windows programs
License:        MPL-2.0
URL:            https://gitlab.winehq.org/wine/wine/-/wikis/Gecko
Source0:        %{name}-%{version}.tar.gz
# scripts/build-packages.sh downloads these and compares their checksums with the file "downloads"
Source1:        https://dl.winehq.org/wine/wine-gecko/%{version}/wine-gecko-%{version}-x86.tar.xz
Source2:        https://dl.winehq.org/wine/wine-gecko/%{version}/wine-gecko-%{version}-x86_64.tar.xz
BuildArch:      noarch
BuildRequires:  systemd-rpm-macros

%description
Gecko of the Wine project.

%package -n mingw32-wine-gecko
Summary:        Web pages in Windows programs (32-bit)
Requires:       wine-filesystem

%description -n mingw32-wine-gecko
Shows web pages and help files in 32-bit programs for Windows. These are the
unchanged files of the Wine project. Source code:
https://dl.winehq.org/wine/wine-gecko/%{version}/wine-gecko-%{version}-src.tar.xz

%package -n mingw64-wine-gecko
Summary:        Web pages in Windows programs (64-bit)
Requires:       wine-filesystem

%description -n mingw64-wine-gecko
Shows web pages and help files in 64-bit programs for Windows. These are the
unchanged files of the Wine project. Source code:
https://dl.winehq.org/wine/wine-gecko/%{version}/wine-gecko-%{version}-src.tar.xz

%prep
%autosetup

%build

%install
install -d %{buildroot}%{_datadir}/wine/gecko
tar -xf %{SOURCE1} --no-same-owner -C %{buildroot}%{_datadir}/wine/gecko
tar -xf %{SOURCE2} --no-same-owner -C %{buildroot}%{_datadir}/wine/gecko
install -Dpm 644 -t %{buildroot}%{_user_tmpfilesdir} wine-gecko-x86.conf wine-gecko-x86_64.conf

%files -n mingw32-wine-gecko
%license LICENSE
%doc README
%{_datadir}/wine/gecko/wine-gecko-%{version}-x86/
%{_user_tmpfilesdir}/wine-gecko-x86.conf

%files -n mingw64-wine-gecko
%license LICENSE
%doc README
%{_datadir}/wine/gecko/wine-gecko-%{version}-x86_64/
%{_user_tmpfilesdir}/wine-gecko-x86_64.conf

%changelog
* Tue Dec 29 2026 Lin09 <lin09@localhost> - 2.47.4-90
- Windows programs that show a web page or a help file no longer close with an error
- Part of KB1001001
