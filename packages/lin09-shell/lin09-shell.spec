Name:           lin09-shell
Version:        1.0
Release:        7%{?dist}
Summary:        Taskbar, Start menu and window effects of Lin09
License:        GPL-2.0-or-later
Source0:        %{name}-%{version}.tar.gz
BuildArch:      noarch

Requires:       lin09-aero >= 1.0-4
Requires:       kwin
Requires:       plasma-desktop
Requires:       plasma-workspace
# since then the gadgets are in a package of their own, which lin09-gadgets of lin09-apps brings
Conflicts:      lin09-apps < 1.0-5

%description
The parts of the Lin09 desktop: the glass taskbar with previews, the Start menu,
the clock, the Show desktop button, the window switchers and the effects of windows.
All of them run in Plasma and KWin.

%package gadgets
Summary:        Clock, weather, calendar and other gadgets for the desktop
Requires:       %{name} = %{version}-%{release}
Provides:       lin09-program = %{version}

%description gadgets
The gadgets of Lin09: Calendar, Clock, CPU Meter, Currency, Feed Headlines, Picture
Puzzle, Slide Show and Weather. They are uninstalled together with lin09-gadgets, the
window that shows them.

%prep
%autosetup

%build

%install
./install.sh %{buildroot}

%files
%license COPYING
%{_datadir}/kwin/effects/lin09-*/
%{_datadir}/kwin/outline/lin09/
%{_datadir}/kwin/scripts/lin09-*/
%{_datadir}/kwin/tabbox/lin09-*/
%{_datadir}/plasma/desktoptheme/lin09/
%{_datadir}/plasma/plasmoids/org.lin09.*/
%exclude %{_datadir}/plasma/plasmoids/org.lin09.gadget.*/

%files gadgets
%{_datadir}/plasma/plasmoids/org.lin09.gadget.*/

%changelog
* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-7
- Network folders: the question for the password stays in front of the other windows
- Part of KB1001005

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-6
- Speaker beside the clock, right click: Recording devices and Sounds open their own pages
- Part of KB1001004

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-5
- You can uninstall the desktop gadgets and install them again
- Taskbar: the names of the icons in the window behind the arrow appear above the icons
- Part of KB1001003

* Wed Dec 30 2026 Lin09 <lin09@localhost> - 1.0-4
- Taskbar: the signs in the window behind the arrow are dark, so that you can see them
- Part of KB1001002

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-3
- Start menu: Esc clears the search first. A second Esc closes the menu
- Taskbar: a slow click starts the program and no longer opens its list. Dragging the button up opens the list
- Part of KB1001001

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-2
- The loudspeaker beside the clock has a red cross when there are no speakers or headphones
- The clock gadget starts without the second hand. Its options turn it on
- The search in the Start menu calls its groups Programs, Recent Items, Folders and Files, as in Windows
- The search in the Start menu shows the programs that have such a word in their name, no longer up to half of all programs. The gaps between its groups are gone, and "No items match your search" appears again
- A program that was used stands in the Start menu only once

* Tue Dec 29 2026 Lin09 <lin09@localhost> - 1.0-1
- Start menu, taskbar, notification area, clock and gadgets
