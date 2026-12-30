Name:           lin09-desktop
Version:        1.0
Release:        4%{?dist}
Summary:        Lin09 desktop settings
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch
BuildRequires:  systemd-rpm-macros

Requires:       lin09-release
Requires:       lin09-logos
Requires:       lin09-backgrounds
Requires:       plymouth-theme-lin09
Requires:       lin09-aero
Requires:       lin09-apps
Requires:       lin09-firststart
Requires:       lin09-icons
Requires:       lin09-settings
Requires:       lin09-shell
Requires:       lin09-signin
Requires:       kde-settings-plasma
Requires:       firewalld
Requires:       flatpak
Requires:       xdg-user-dirs
# replaced by Lin09's own first start, Getting Started and Lin09 Update
Obsoletes:      plasma-setup < 99
Obsoletes:      plasma-welcome < 99
Obsoletes:      plasma-discover-notifier < 99

%description
Everything that makes Plasma the desktop of Lin09: colors, themes, the folders of
the Start menu, the icons on the desktop, the default settings, and the Flathub
app source.

%package -n lin09-live
Summary:        Lin09 settings for the USB stick and the installer
Requires:       lin09-logos
Requires:       lin09-setup
Requires:       anaconda-live
Requires:       livesys-scripts

%description -n lin09-live
Settings that the live system on the USB stick and the installer use.

%prep
%autosetup

%build

%install
X=%{buildroot}%{_sysconfdir}/xdg
D=%{buildroot}%{_datadir}/lin09
install -d %{buildroot}%{_datadir}/plasma/look-and-feel
cp -r look-and-feel/org.lin09.desktop %{buildroot}%{_datadir}/plasma/look-and-feel/
install -Dpm644 xdg/kcminputrc xdg/kdeglobals xdg/kicker-extra-favoritesrc xdg/kiorc xdg/kscreenlockerrc xdg/ksmserverrc xdg/ksplashrc xdg/kwinrc xdg/kwinrulesrc xdg/kxkbrc xdg/plasmaparc xdg/plasmarc xdg/xdg-terminals.list -t $X
install -Dpm644 xdg/xdg-desktop-portal/kde-portals.conf -t $X/xdg-desktop-portal
# programs without a desktop around them, like the setup and the sign-in screen, take their colors from here
{ echo; sed '/^\[General\]/,/^$/d; /^#/d' colors/Lin09.colors; } >> $X/kdeglobals
install -Dpm644 xdg/kcm-about-distrorc -t %{buildroot}%{_datadir}/kde-settings/kde-profile/default/xdg
install -Dpm644 colors/*.colors -t %{buildroot}%{_datadir}/color-schemes
install -Dpm644 themes/*.theme -t $D/themes
install -Dpm755 desktop-icons/*.desktop -t $D/desktop-icons
install -Dpm644 menu/plasma-applications.menu -t $D/xdg/menus
install -Dpm644 hidden/*.desktop -t $D/hidden/applications
install -Dpm644 menu/directories/*.directory -t %{buildroot}%{_datadir}/desktop-directories
# without a first activity the desktop's layout can come too early at the very first sign-in, and is then lost
install -Dpm644 skel/.config/{kactivitymanagerdrc,kglobalshortcutsrc} -t %{buildroot}%{_sysconfdir}/skel/.config
install -Dpm644 flatpak/flathub.flatpakrepo -t %{buildroot}%{_sysconfdir}/flatpak/remotes.d
install -Dpm644 firefox/bookmarks.html -t %{buildroot}%{_datadir}/lin09
install -Dpm644 firefox/lin09-default-prefs.js -t %{buildroot}%{_prefix}/lib64/firefox/browser/defaults/preferences
install -Dpm644 system/80-lin09-desktop.preset -t %{buildroot}%{_presetdir}
install -Dpm644 system/60-lin09-memory.conf -t %{buildroot}%{_sysctldir}
install -Dpm644 system/lin09-memory.conf -t %{buildroot}%{_tmpfilesdir}
install -Dpm644 system/lin09-desktop-icons.sh system/lin09-drawing.sh system/lin09-files.sh system/lin09-fonts.sh system/lin09-keyboard.sh system/lin09-menu.sh -t $X/plasma-workspace/env
# closed, except for what printers and shared folders need. "home" and "work" are the private networks in the
# Control Panel, "public" is every other network
install -Dpm644 firewall/*.xml -t %{buildroot}%{_sysconfdir}/firewalld/zones
install -Dpm644 system/lin09-firewall.rules -t %{buildroot}%{_datadir}/polkit-1/rules.d
install -Dpm644 system/lin09-zram.conf -t %{buildroot}%{_prefix}/lib/systemd/zram-generator.conf.d
install -Dpm644 system/81-lin09-start-files.rules -t %{buildroot}%{_udevrulesdir}
install -Dpm644 system/lin09-packagekit.conf %{buildroot}%{_unitdir}/packagekit.service.d/lin09.conf
install -Dpm644 system/lin09-offline-update.conf %{buildroot}%{_unitdir}/packagekit-offline-update.service.d/lin09.conf
# KDE's search bar: the Start menu searches, and Windows+R opens the Run window
install -d %{buildroot}%{_sysconfdir}/systemd/user
ln -s /dev/null %{buildroot}%{_sysconfdir}/systemd/user/plasma-krunner.service

install -Dpm644 anaconda/lin09.conf -t %{buildroot}%{_sysconfdir}/anaconda/profile.d
install -Dpm644 anaconda/50-lin09-desktop.ks anaconda/90-lin09-remove-installer.ks -t %{buildroot}%{_datadir}/anaconda/post-scripts
install -Dpm644 livesys/livesys-session-extra -t %{buildroot}%{_sharedstatedir}/livesys

%files
%license COPYING
%{_datadir}/plasma/look-and-feel/org.lin09.desktop/
%config(noreplace) %{_sysconfdir}/xdg/kcminputrc
%config(noreplace) %{_sysconfdir}/xdg/kdeglobals
%config(noreplace) %{_sysconfdir}/xdg/kicker-extra-favoritesrc
%config(noreplace) %{_sysconfdir}/xdg/kiorc
%config(noreplace) %{_sysconfdir}/xdg/kscreenlockerrc
%config(noreplace) %{_sysconfdir}/xdg/ksmserverrc
%config(noreplace) %{_sysconfdir}/xdg/ksplashrc
%config(noreplace) %{_sysconfdir}/xdg/kwinrc
%config(noreplace) %{_sysconfdir}/xdg/kwinrulesrc
%config(noreplace) %{_sysconfdir}/xdg/kxkbrc
%config(noreplace) %{_sysconfdir}/xdg/plasmaparc
%config(noreplace) %{_sysconfdir}/xdg/plasmarc
%config(noreplace) %{_sysconfdir}/xdg/xdg-terminals.list
%{_sysconfdir}/xdg/plasma-workspace/env/lin09-*.sh
%dir %{_sysconfdir}/xdg/xdg-desktop-portal
%config(noreplace) %{_sysconfdir}/xdg/xdg-desktop-portal/kde-portals.conf
%config(noreplace) %{_sysconfdir}/firewalld/zones/*.xml
%{_datadir}/polkit-1/rules.d/lin09-firewall.rules
%config(noreplace) %{_sysconfdir}/skel/.config/kactivitymanagerdrc
%config(noreplace) %{_sysconfdir}/skel/.config/kglobalshortcutsrc
%{_datadir}/kde-settings/kde-profile/default/xdg/kcm-about-distrorc
%{_datadir}/color-schemes/Lin09*.colors
%{_datadir}/desktop-directories/lin09-*.directory
%dir %{_datadir}/lin09
%{_datadir}/lin09/bookmarks.html
%{_datadir}/lin09/desktop-icons/
%{_datadir}/lin09/themes/
%{_datadir}/lin09/hidden/
%{_datadir}/lin09/xdg/
%dir %{_sysconfdir}/flatpak
%dir %{_sysconfdir}/flatpak/remotes.d
%{_sysconfdir}/flatpak/remotes.d/flathub.flatpakrepo
%{_prefix}/lib64/firefox/browser/defaults/preferences/lin09-default-prefs.js
%{_presetdir}/80-lin09-desktop.preset
%{_sysctldir}/60-lin09-memory.conf
%{_tmpfilesdir}/lin09-memory.conf
%dir %{_prefix}/lib/systemd/zram-generator.conf.d
%{_prefix}/lib/systemd/zram-generator.conf.d/lin09-zram.conf
%{_udevrulesdir}/81-lin09-start-files.rules
%dir %{_unitdir}/packagekit.service.d
%{_unitdir}/packagekit.service.d/lin09.conf
%dir %{_unitdir}/packagekit-offline-update.service.d
%{_unitdir}/packagekit-offline-update.service.d/lin09.conf
%{_sysconfdir}/systemd/user/plasma-krunner.service

%files -n lin09-live
%{_sysconfdir}/anaconda/profile.d/lin09.conf
%{_datadir}/anaconda/post-scripts/50-lin09-desktop.ks
%{_datadir}/anaconda/post-scripts/90-lin09-remove-installer.ks
%dir %{_sharedstatedir}/livesys
%{_sharedstatedir}/livesys/livesys-session-extra

%changelog
* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-4
- Very slow computers install their updates at the restart too. Until now this could fail after 25 seconds
- Part of KB1001003

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-3
- Part of KB1001001

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-2
- Open windows no longer draw without a pause in virtual machines and without a graphics driver

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- The settings that make the desktop Lin09
