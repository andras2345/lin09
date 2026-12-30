Name:           lin09-signin
Version:        1.0
Release:        3%{?dist}
Summary:        Sign-in screen and lock screen of Lin09
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz
BuildRequires:  cmake >= 3.22
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  qt6-rpm-macros
BuildRequires:  systemd-rpm-macros
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6Screen)
BuildRequires:  cmake(LayerShellQt)
BuildRequires:  cmake(LibKWorkspace)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6Quick)

Requires:       lin09-backgrounds
Requires:       kf6-kdeclarative
Requires:       kscreenlocker
Requires:       kwin
Requires:       plasma-desktop
Requires:       plasma-login-manager
Requires:       plasma-workspace
Requires:       python3
Requires:       qt6-qtsvg
%{?systemd_requires}

%description
The sign-in screen, the lock screen and the screen of Ctrl+Alt+Del. The sign-in
service, the checking of passwords and the locking itself are Plasma's.

%prep
%autosetup

%build
%cmake -GNinja
%cmake_build

%install
%cmake_install

%post
%systemd_post lin09-signin.service lin09-signin.path

%preun
%systemd_preun lin09-signin.service lin09-signin.path

%postun
%systemd_postun lin09-signin.service lin09-signin.path

%files
%license COPYING
%dir %{_qt6_qmldir}/org/lin09
%{_qt6_qmldir}/org/lin09/signin/
%{_libexecdir}/lin09-greeter
%{_libexecdir}/lin09-greeter-start
%{_libexecdir}/lin09-signin-accounts
%{_datadir}/plasma/shells/org.lin09.screens/
%{_sysconfdir}/xdg/plasma-workspace/env/lin09-screens.sh
%{_unitdir}/lin09-signin.service
%{_unitdir}/lin09-signin.path
%{_presetdir}/80-lin09-signin.preset
%dir %{_userunitdir}/plasma-login.service.d
%{_userunitdir}/plasma-login.service.d/10-lin09-greeter.conf
%dir %{_userunitdir}/plasma-.service.d
%{_userunitdir}/plasma-.service.d/10-lin09-plasma-shell.conf
%dir %{_userunitdir}/plasma-kwin_wayland.service.d
%{_userunitdir}/plasma-kwin_wayland.service.d/20-lin09-lock-screen.conf
%dir %{_datadir}/lin09
%dir %{_datadir}/lin09/xdg
%{_datadir}/lin09/xdg/autostart/

%changelog
* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-3
- The first password after a longer break opens the lock screen again. It failed after a minute of "Welcome" when the monitor lost its signal for a moment while it woke up
- Preview in the Screen Lock Settings shows Lin09's lock screen, and a click or a key closes it
- Ctrl+Alt+Del, "Change a password...": opens the page for your password
- Part of KB1001004

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-2
- The lock screen no longer stays at "Welcome" after Enter without a password, or after a password that was typed very quickly
- Part of KB1001001

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- The Welcome screen
