Name:           lin09-icons
Version:        1.0
Release:        1%{?dist}
Summary:        Icons, mouse pointers and sounds of Lin09
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch

BuildRequires:  librsvg2-tools
BuildRequires:  python3
BuildRequires:  python3-numpy
BuildRequires:  python3-pillow
BuildRequires:  vorbis-tools
BuildRequires:  xcursorgen

# for the pictures that Lin09 has no drawing of its own for
Requires:       breeze-cursor-theme
Requires:       breeze-icon-theme
Requires:       hicolor-icon-theme
Requires:       oxygen-icon-theme

%description
The icon theme, the pointer theme "Lin09 Aero" and the sound theme of Lin09. The
scripts in the source package draw all pictures and compute all sounds.

%prep
%autosetup

%build
mkdir -p out
python3 make-icons.py out/icons
python3 make-cursors.py out/pointers
python3 make-sounds.py out/sounds

%install
install -d %{buildroot}%{_datadir}/icons %{buildroot}%{_datadir}/sounds
cp -r out/icons %{buildroot}%{_datadir}/icons/lin09
cp -r out/pointers %{buildroot}%{_datadir}/icons/lin09-aero
cp -r out/sounds %{buildroot}%{_datadir}/sounds/lin09


%files
%license COPYING
%{_datadir}/icons/lin09/
%{_datadir}/icons/lin09-aero/
%{_datadir}/sounds/lin09/

%changelog
* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- Icons, pointers and sounds
