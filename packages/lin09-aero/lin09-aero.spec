%global kwin_version %(sed -n 's/^set(PACKAGE_VERSION "\\(.*\\)")/\\1/p' %{_libdir}/cmake/KWin/KWinConfigVersion.cmake 2> /dev/null)

Name:           lin09-aero
Version:        1.0
Release:        7%{?dist}
Summary:        Glass for Lin09: window frames, buttons and the taskbar
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  qt6-rpm-macros
BuildRequires:  cmake(KDecoration3)
BuildRequires:  cmake(KF6ColorScheme)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6GlobalAccel)
BuildRequires:  cmake(KF6GuiAddons)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6KIO)
BuildRequires:  cmake(KF6Service)
BuildRequires:  cmake(KF6Solid)
BuildRequires:  cmake(KF6WindowSystem)
BuildRequires:  cmake(KWin)
BuildRequires:  cmake(LayerShellQt)
BuildRequires:  cmake(Plasma)
BuildRequires:  cmake(PlasmaActivities)
BuildRequires:  cmake(PlasmaActivitiesStats)
BuildRequires:  cmake(PlasmaQuick)
BuildRequires:  cmake(PlasmaWaylandProtocols)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6WaylandClient)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  qt6-qtbase-private-devel
# KWin's CMake files look for these, but kwin-devel does not bring them along.
BuildRequires:  pkgconfig(epoxy)
BuildRequires:  pkgconfig(libdrm)
BuildRequires:  pkgconfig(vulkan)
BuildRequires:  pkgconfig(wayland-server)
# KWin loads the effects only if they were built for exactly its version. With this, an update of KWin waits for ours,
# and all other updates go on. (There is no version while this file is only read for the list above.)
%if "%{kwin_version}" != ""
Requires:       kwin%{?_isa} = %{kwin_version}
%endif

%description
The glass of Lin09. It draws the window frames for KWin, the buttons, lists and
other controls of all Qt programs, and the taskbar and popups of the desktop.

%package devel
Summary:        For building programs with Lin09's glass
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       cmake(Qt6Gui)

%description devel
Header files and the CMake description of Lin09's glass.

%prep
%autosetup

%build
%cmake
%cmake_build

%install
%cmake_install

%files
%license COPYING
%{_libdir}/liblin09glass.so.1*
%{_qt6_plugindir}/kwin/effects/plugins/lin09-busy.so
%{_qt6_plugindir}/kwin/effects/plugins/lin09-motion.so
%{_qt6_plugindir}/kwin/effects/plugins/lin09-steady.so
%{_qt6_plugindir}/org.kde.kdecoration3/org.lin09.aero.so
%{_qt6_plugindir}/plasma/applets/org.lin09.tray.so
%{_qt6_plugindir}/platformthemes/lin09-theme.so
%{_qt6_plugindir}/styles/lin09.so
%dir %{_qt6_qmldir}/org/lin09
%{_qt6_qmldir}/org/lin09/aero/
%{_datadir}/kstyle/themes/lin09.themerc

%files devel
%{_includedir}/lin09/
%{_libdir}/liblin09glass.so
%{_libdir}/cmake/lin09glass/

%changelog
* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-7
- Network folders ask for the user name and the password in a window of Lin09. When they are wrong, Windows shares, SFTP and FTP ask again in the same window, and it says so
- Part of KB1001005

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-6
- Desktop, right click, Screen resolution: opens the page with the resolution. It opened the one for the size of text
- Part of KB1001004

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-5
- Taskbar: when you point to an icon in the window behind the arrow, its name appears there. It was in the corner of the screen
- Part of KB1001003

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-4
- Taskbar: white signs of other programs are dark in the window behind the arrow
- Part of KB1001002

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-3
- Small windows that have only the Close button can no longer be maximized or snapped to the edges of the screen
- Explorer's list on the taskbar no longer shows "Trash" beside "Recycle Bin"
- Part of KB1001001

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-2
- Windows open, close, minimize and come back with the shape, fading and speed measured in Windows 7
- The taskbar and the desktop no longer draw without a pause in virtual machines and without a graphics driver
- Progress bars and glowing buttons no longer slow down the work that goes on, in virtual machines and without a graphics driver

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- Glass for window frames, buttons and the taskbar, with the effects of the desktop
