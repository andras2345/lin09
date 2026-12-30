Name:           lin09-apps
Version:        1.0
Release:        4%{?dist}
Summary:        Lin09's own programs
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  boost-devel
BuildRequires:  cmake
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  plasma-wayland-protocols-devel
BuildRequires:  wayland-protocols-devel
BuildRequires:  qt6-qtbase-private-devel
BuildRequires:  qt6-rpm-macros
BuildRequires:  systemd-rpm-macros
BuildRequires:  cmake(AppStreamQt)
BuildRequires:  cmake(KF6Archive)
BuildRequires:  cmake(KF6Auth)
BuildRequires:  cmake(KF6Bookmarks)
BuildRequires:  cmake(KF6ColorScheme)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6ConfigWidgets)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6DBusAddons)
BuildRequires:  cmake(KF6FileMetaData)
BuildRequires:  cmake(KF6GlobalAccel)
BuildRequires:  cmake(KF6GuiAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6ItemModels)
BuildRequires:  cmake(KF6JobWidgets)
BuildRequires:  cmake(KF6KCMUtils)
BuildRequires:  cmake(KF6KIO)
BuildRequires:  cmake(KF6Notifications)
BuildRequires:  cmake(KF6Parts)
BuildRequires:  cmake(KF6Runner)
BuildRequires:  cmake(KF6Screen)
BuildRequires:  cmake(KF6Service)
BuildRequires:  cmake(KF6Solid)
BuildRequires:  cmake(KF6StatusNotifierItem)
BuildRequires:  cmake(KF6SyntaxHighlighting)
BuildRequires:  cmake(KF6Wallet)
BuildRequires:  cmake(KF6WindowSystem)
BuildRequires:  cmake(KSaneCore6)
BuildRequires:  cmake(LayerShellQt)
BuildRequires:  cmake(LibTaskManager)
BuildRequires:  cmake(PolkitQt6-1)
BuildRequires:  cmake(Qt6Keychain)
BuildRequires:  cmake(Qt6Multimedia)
BuildRequires:  cmake(Qt6QuickWidgets)
BuildRequires:  cmake(Qt6Svg)
BuildRequires:  cmake(Qt6WaylandClient)
BuildRequires:  cmake(lin09glass)
BuildRequires:  cmake(packagekitqt6)
BuildRequires:  pkgconfig(flatpak)
BuildRequires:  pkgconfig(icu-i18n)
BuildRequires:  pkgconfig(libarchive)
BuildRequires:  pkgconfig(libcanberra)
BuildRequires:  pkgconfig(libsystemd)
BuildRequires:  pkgconfig(xkbcommon)

Requires:       lin09-aero%{?_isa}
Requires:       lin09-icons
# programs and services that the pages of the Control Panel and the menus open
Requires:       NetworkManager
Requires:       PackageKit
Requires:       appstream-data
Requires:       chrony
Requires:       cups-client
Requires:       dbus-daemon
Requires:       ffmpeg-free
Requires:       firewalld
Requires:       flatpak
Requires:       freerdp
Requires:       fwupd
Requires:       glib2
Requires:       glx-utils
Requires:       gtk3
Requires:       iproute
Requires:       kf6-baloo
Requires:       kf6-kwallet
Requires:       konsole-part
Requires:       libva-utils
Requires:       lm_sensors
Requires:       openssl
Requires:       orca
Requires:       pciutils
Requires:       pipewire-utils
Requires:       plasma-desktop
Requires:       plasma-print-manager
Requires:       plasma-workspace
Requires:       polkit
Requires:       polkit-kde
Requires:       pulseaudio-utils
Requires:       qt6-qtmultimedia
Requires:       samba-common-tools
Requires:       sane-airscan
Requires:       sane-backends-drivers-scanners
Requires:       udisks2
Requires:       usbutils
Requires:       vulkan-tools
Requires:       wayland-utils
Requires:       wireplumber
Requires:       xdg-user-dirs
Requires:       xdg-utils
# documents and notes look the same on every computer
Requires:       dejavu-sans-mono-fonts
Requires:       google-carlito-fonts
Requires:       google-crosextra-caladea-fonts
Requires:       wagesreiter-patrick-hand-fonts
Recommends:     clinfo
Recommends:     comic-neue-fonts
Recommends:     plasma-keyboard
# file systems for Disk Management
Recommends:     btrfs-progs
Recommends:     dosfstools
Recommends:     e2fsprogs
Recommends:     exfatprogs
Recommends:     ntfs-3g
Recommends:     ntfsprogs
Recommends:     xfsprogs

%description
The programs of Lin09, in the style of the programs that came with desktops
around 2009: Explorer, Control Panel, Lin09 Update, Media Player, Photo Viewer,
Paint, WordPad, Notepad, Calculator, Sticky Notes, Snipping Tool, Sound Recorder,
Task Manager, Command Prompt, Character Map, Magnifier, Mobility Center, Remote
Desktop Connection, Get Programs, Scan, Volume Mixer, Disk Cleanup, Disk
Management, Event Viewer, Help and Support, Solitaire, FreeCell, Spider Solitaire
and Minesweeper.

%package -n lin09-firststart
Summary:        First start of an installed Lin09
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       NetworkManager
Requires:       kwin
Requires:       plasma-keyboard
Requires:       plasma-login-manager
Requires:       python3
Requires:       shadow-utils

%description -n lin09-firststart
Asks for the name of the user and the computer, a password, updates, the time
zone and the network when an installed Lin09 starts for the first time.

%package -n lin09-setup
Summary:        Installs Lin09 from the USB stick
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       lin09-firststart
Requires:       anaconda-live
Requires:       btrfs-progs
Requires:       dosfstools
Requires:       e2fsprogs
Requires:       efibootmgr
Requires:       exfatprogs
Requires:       grub2-tools
Requires:       ntfs-3g
Requires:       ntfsprogs
Requires:       os-prober
Requires:       parted
Requires:       python3

%description -n lin09-setup
The setup of Lin09 on the USB stick: "Install now", "Try Lin09 without
installing" and "Repair your computer". It makes room next to an installed
system, and Fedora's installer copies the files.

%package -n lin09-settings
Summary:        The Control Panel in place of KDE's settings program
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       kf6-kcmutils
# KDE's parts require its settings program by name. This package answers for it, also after updates.
Provides:       plasma-systemsettings = 99
Provides:       plasma-systemsettings%{?_isa} = 99
Obsoletes:      plasma-systemsettings < 99

%description -n lin09-settings
All settings of Lin09 are in the Control Panel. This package takes the place of
KDE's System Settings: what calls it opens the page in the Control Panel, and
the search of the Start menu finds settings there.

%prep
%autosetup

%build
%cmake
%cmake_build

%install
%cmake_install

%post
%systemd_user_post lin09-update.timer

%preun
%systemd_user_preun lin09-update.timer

%post -n lin09-firststart
%systemd_post lin09-firststart.service

%preun -n lin09-firststart
%systemd_preun lin09-firststart.service

%files
%license COPYING
%{_bindir}/lin09-*
%exclude %{_bindir}/lin09-setup
%{_libdir}/liblin09ui.so.1*
%{_libexecdir}/lin09-accounts-helper
%{_libexecdir}/lin09-asadmin
%{_libexecdir}/lin09-cleanup-helper
%{_libexecdir}/lin09-kiosk
%{_libexecdir}/lin09-resource-probe
%{_libexecdir}/lin09-settings-helper
%{_libexecdir}/lin09-uac
%{_libexecdir}/lin09-uac-level
%config(noreplace) %{_sysconfdir}/binfmt.d/wine.conf
%config(noreplace) %{_sysconfdir}/xdg/autostart/org.lin09.*.desktop
%config(noreplace) %{_sysconfdir}/xdg/kde-mimeapps.list
%{_userunitdir}/lin09-update.*
%{_userunitdir}/plasma-polkit-agent.service.d/
%{_userpresetdir}/80-lin09-apps.preset
%{_datadir}/applications/org.lin09.*.desktop
%exclude %{_datadir}/applications/org.lin09.setup.desktop
%{_datadir}/dbus-1/services/org.freedesktop.impl.portal.desktop.lin09.service
%{_datadir}/dbus-1/services/org.lin09.*.service
%{_datadir}/kglobalaccel/org.lin09.*.desktop
%{_datadir}/knotifications6/org.lin09.update.notifyrc
%{_datadir}/konsole/Lin09.colorscheme
%dir %{_datadir}/lin09
%dir %{_datadir}/lin09/sessions
%{_datadir}/lin09/commandprompt.bashrc
%{_datadir}/lin09/help/
%{_datadir}/lin09/windowsprograms.reg
%{_datadir}/mime/packages/lin09.xml
%{_datadir}/polkit-1/actions/org.lin09.accounts.policy
%{_datadir}/polkit-1/actions/org.lin09.asadmin.policy
%{_datadir}/polkit-1/actions/org.lin09.cleanup.policy
%{_datadir}/polkit-1/actions/org.lin09.events.policy
%{_datadir}/polkit-1/actions/org.lin09.programs.policy
%{_datadir}/polkit-1/actions/org.lin09.resourcemonitor.policy
%{_datadir}/polkit-1/actions/org.lin09.services.policy
%{_datadir}/polkit-1/actions/org.lin09.settings.policy
%{_datadir}/polkit-1/actions/org.lin09.taskmanager.policy
%{_datadir}/polkit-1/actions/org.lin09.uac.policy
%{_datadir}/polkit-1/rules.d/05-lin09-uac.rules
%{_datadir}/xdg-desktop-portal/portals/lin09.portal

%files -n lin09-settings
%{_bindir}/systemsettings
%{_libexecdir}/lin09/
%{_libdir}/qt6/plugins/kf6/krunner/krunner_lin09settings.so
%{_sysconfdir}/xdg/plasma-workspace/env/lin09-settings.sh

%files -n lin09-firststart
%{_libexecdir}/lin09-firststart*
%{_unitdir}/lin09-firststart.service
%{_presetdir}/80-lin09-firststart.preset
%{_sysusersdir}/lin09-firststart.conf
%{_datadir}/lin09/sessions/lin09-firststart.desktop
%{_datadir}/polkit-1/actions/org.lin09.firststart.policy
%{_datadir}/polkit-1/rules.d/lin09-firststart.rules

%files -n lin09-setup
%{_bindir}/lin09-setup
%{_libexecdir}/lin09-live-session
%{_libexecdir}/lin09-setup-engine
%{_datadir}/applications/org.lin09.setup.desktop
%{_datadir}/lin09/sessions/lin09-live.desktop
%{_datadir}/lin09/setup/
%{_datadir}/polkit-1/actions/org.lin09.setup.policy
%{_datadir}/polkit-1/rules.d/lin09-setup.rules

%changelog
* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-4
- Lin09 Update: when an update can't be downloaded, all others are installed. You see which ones were left out and why, and the next check tries them again
- Lin09 Update: a red shield beside the clock when a security update is missing
- Lin09 Update tells you when the system drive is full
- Make it easier to read what's on your screen: the picture shows your own screen with each size. Point to a place in it to see it in its real size
- Part of KB1001002

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-3
- Lin09 Update shows the numbers of the updates for Lin09
- Turn Lin09 features on or off: the progress bar moves from the start
- Part of KB1001001

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-2
- Installing and uninstalling asks for the password again and works: Windows programs and other features, languages, Get Programs, Programs and Features, .rpm files
- Windows programs: on a slow computer the preparation for the first program was cut off, and many programs did not open
- Programs and Features uninstalls Windows programs that came as an .msi file, and uninstalled ones leave the Start menu at once
- Command Prompt could crash while its window closed
- User Account Control and User Accounts show the same picture as the Start menu
- Sound and Volume Mixer: a computer without speakers no longer shows a device "Dummy Output"
- Some small windows cut off the last line of a text
- Explorer calls common files by their names in Windows: Application, Windows Installer Package, Text Document
- The first "Open" window of a program shows the Documents library. It showed an empty one

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- Lin09's own programs, the Control Panel, the setup and the first start
