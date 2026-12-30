Name:           lin09-artwork
Version:        1.0
Release:        3%{?dist}
Summary:        Lin09 pictures: logo, wallpapers and boot screen
License:        GPL-2.0-or-later AND CC-BY-SA-4.0
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch

%description
The Lin09 logo, wallpapers and boot screen. All pictures are drawn by
make-art.py and make-themes.py, which are part of the source package.

%package -n lin09-logos
Summary:        Lin09 logo and icons
Provides:       system-logos = 1:%{version}-%{release}
Provides:       redhat-logos = 1:%{version}-%{release}
Conflicts:      fedora-logos
Conflicts:      generic-logos

%description -n lin09-logos
The Lin09 logo in the sizes that the desktop, the installer and the boot
screen use.

%package -n lin09-backgrounds
Summary:        Lin09 wallpapers
Provides:       system-backgrounds-kde = 1:%{version}-%{release}
Conflicts:      desktop-backgrounds-kde

%description -n lin09-backgrounds
The Lin09 wallpaper, used on the desktop, the lock screen and the sign-in
screen, and the wallpapers of the Aero themes.

%package -n plymouth-theme-lin09
Summary:        Lin09 boot screen
Requires:       plymouth
Requires:       plymouth-plugin-script
Requires:       plymouth-plugin-label
Requires(post): plymouth-scripts
Requires(posttrans): dracut
Requires(posttrans): grubby

%description -n plymouth-theme-lin09
Three lights circle in and become the three leaves of the Lin09 logo while
the system starts. Installing updates, restarting and shutting down have the
Lin09 wallpaper with a turning ring.

%prep
%autosetup

%build

%install
# --- icons
I=%{buildroot}%{_datadir}/icons/hicolor
for d in out/icons/*; do
    s=$(basename $d)
    install -Dpm644 $d/lin09-logo-icon.png $I/$s/apps/lin09-logo-icon.png
    ln -s lin09-logo-icon.png $I/$s/apps/fedora-logo-icon.png
    install -d $I/$s/places
    ln -s ../apps/lin09-logo-icon.png $I/$s/places/start-here.png
done
install -Dpm644 out/logo/lin09-logo.svg $I/scalable/apps/lin09-logo-icon.svg
install -d $I/scalable/places
ln -s lin09-logo-icon.svg $I/scalable/apps/start-here.svg
ln -s ../apps/lin09-logo-icon.svg $I/scalable/places/start-here.svg
for n in org.fedoraproject.AnacondaInstaller anaconda; do
    install -Dpm644 out/logo/lin09-installer.svg $I/scalable/apps/$n.svg
done
install -Dpm644 icons/org.fedoraproject.AnacondaInstaller-symbolic.svg -t $I/symbolic/apps

# --- pictures other programs look for by name
P=%{buildroot}%{_datadir}/pixmaps
install -Dpm644 out/pixmaps/system-logo.png $P/system-logo-white.png
install -Dpm644 out/pixmaps/system-logo.png $P/lin09-logo.png
install -Dpm644 out/pixmaps/wordmark.png $P/lin09-wordmark.png
install -Dpm644 out/pixmaps/wordmark-white.png $P/lin09-wordmark-white.png
install -d %{buildroot}%{_sysconfdir}
ln -s ../usr/share/icons/hicolor/16x16/apps/lin09-logo-icon.png %{buildroot}%{_sysconfdir}/favicon.png
install -Dpm644 out/pixmaps/wordmark-white.png %{buildroot}%{_datadir}/plymouth/themes/spinner/watermark.png

# --- installer
A=%{buildroot}%{_datadir}/anaconda/pixmaps
install -Dpm644 out/anaconda/*.png installer/lin09.css installer/webui.css -t $A
B=%{buildroot}%{_datadir}/cockpit/branding/lin09
install -Dpm644 installer/branding.css $B/branding.css
ln -s ../../../anaconda/pixmaps/webui.css $B/anaconda-branding.css
ln -s ../../../anaconda/pixmaps/webui-header-logo.png $B/webui-header-logo.png
ln -s ../../../pixmaps/lin09-logo.png $B/logo.png
ln -s ../../../pixmaps/lin09-logo.png $B/apple-touch-icon.png
ln -s ../../../icons/hicolor/32x32/apps/lin09-logo-icon.png $B/favicon.ico

# --- wallpaper
W=%{buildroot}%{_datadir}/wallpapers
install -Dpm644 out/wallpaper/*x*.jpg -t $W/Lin09/contents/images
install -Dpm644 out/wallpaper/screenshot.jpg $W/Lin09/contents/screenshot.jpg
install -Dpm644 wallpaper/metadata.json $W/Lin09/metadata.json
ln -s Lin09 $W/Default
for t in out/themes/*; do
    install -d $W/Lin09-$(basename $t)
    cp -r $t/. $W/Lin09-$(basename $t)
done

# --- boot screen
T=%{buildroot}%{_datadir}/plymouth/themes/lin09
install -Dpm644 plymouth/lin09.plymouth plymouth/lin09.script out/plymouth/background.png -t $T
for s in large small; do install -Dpm644 out/plymouth/$s/*.png -t $T/$s; done
# for lin09-start-file, which compares the start file with it
(cd $T && find * -type f | LC_ALL=C sort | xargs sha256sum) > files.sha256
install -Dpm644 files.sha256 -t $T
install -Dpm755 plymouth/lin09-start-file -t %{buildroot}%{_libexecdir}

%post -n plymouth-theme-lin09
# First installation only: a later choice by the user stays.
if [ $1 -eq 1 ]; then
    plymouth-set-default-theme lin09 || :
    # The boot screen has its own large pictures, so Plymouth must not enlarge them again.
    grep -q '^DeviceScale=' %{_sysconfdir}/plymouth/plymouthd.conf 2>/dev/null ||
        echo 'DeviceScale=1' >> %{_sysconfdir}/plymouth/plymouthd.conf
fi

%posttrans -n plymouth-theme-lin09
%{_libexecdir}/lin09-start-file || :

%postun -n plymouth-theme-lin09
if [ $1 -eq 0 ] && [ "$(plymouth-set-default-theme 2>/dev/null)" = lin09 ]; then
    plymouth-set-default-theme --reset || :
fi

%files -n lin09-logos
%license COPYING
%{_datadir}/icons/hicolor/*/apps/*
%{_datadir}/icons/hicolor/*/places/*
%{_datadir}/pixmaps/*
%{_sysconfdir}/favicon.png
%dir %{_datadir}/anaconda
%{_datadir}/anaconda/pixmaps/
%dir %{_datadir}/cockpit
%dir %{_datadir}/cockpit/branding
%{_datadir}/cockpit/branding/lin09/
%dir %{_datadir}/plymouth
%dir %{_datadir}/plymouth/themes
%dir %{_datadir}/plymouth/themes/spinner
%{_datadir}/plymouth/themes/spinner/watermark.png

%files -n lin09-backgrounds
%license COPYING
%dir %{_datadir}/wallpapers
%{_datadir}/wallpapers/Lin09/
%{_datadir}/wallpapers/Lin09-*/
%{_datadir}/wallpapers/Default

%files -n plymouth-theme-lin09
%license COPYING
%{_datadir}/plymouth/themes/lin09/
%{_libexecdir}/lin09-start-file

%changelog
* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-3
- With two monitors of different sizes, both show the Lin09 logo while Lin09 installs updates, restarts and shuts down
- Part of KB1001005

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-2
- The screens while Lin09 starts, installs updates, restarts and shuts down have the right size on every monitor. They were far too large from 1440 lines on
- The new screens are used from the next start on, also without a new Linux
- Part of KB1001004

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- Logos, backgrounds and the start screen
