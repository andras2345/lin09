# Notes for work on Lin09

Things that are not visible in the code and took time to find out. Versions: Qt 6.12, KDE Frameworks 6.33, Plasma 6.8, Fedora 45.

## Rules

- Everything is a package of its own on top of unchanged Fedora and KDE packages. That way Fedora's updates keep coming.
- All drawings, sounds and texts are made for Lin09. Files of Microsoft, Fedora's logos and Fedora's wallpapers never go in.
- Raise `Release` in a package's spec with every change, or installed systems never see it. `scripts/check-releases.sh FOLDER` compares the source with the published packages in a folder and names those where it was forgotten. Raise `build_number` in `packages/lin09-release/lin09-release.spec` with every new image.
- `lin09-aero` contains window effects for KWin. KWin loads them only if they were built for exactly its version. So the package requires that version: after a KWin update from Fedora, `lin09-aero` has to be built again. Until then, installed systems keep the old KWin and still get all other updates.

## Plasma and KWin

- `scripts/check-qml.py` finds animations and timers that use `parent`. They have none, so a value bound to it falls back to its default without a message. That once made the taskbar empty.
- KWin's keyboard shortcuts of new users come from `/etc/skel/.config/kglobalshortcutsrc`. A file in `/etc/xdg` is not read. A change for users who exist already has to be made before KWin starts, by a script in `/etc/xdg/plasma-workspace/env/`: KWin reads and writes that file itself.
- Plasma runs each script in `contents/updates/` of the desktop shell once for every user. That is the place for changes to the taskbar and the desktop of users who exist already.
- Plasma shows the tip of a plasmoid only for its small form. One that is always shown in full needs a `ToolTipArea` of its own.
- A layer-shell window does not know its own place on the screen under Wayland, and tips appear where Qt thinks the window is. So `AeroPopup.qml` tells Qt the place that its margins give.
- The blur below glass is a copy of what is painted so far, without what the solid part of the window covers. When only the window itself is painted anew, the copy has holes, and the frame flickers. The effect `lin09-steady` makes KWin paint these parts as well while a frame is blurred again.
- The movements of windows (`packages/lin09-aero/src/motion/`) follow a recording of Windows 7 with 15 pictures per second. For each of 29 pictures, a program looked for the four corners and the opacity that turn the resting window into the moving one. A sheet of 1 x 1, seen from the distance 1, explains nearly all of them within 1 to 3 of 960 pixels. The angles and times of the MIT-licensed Windhawk mod `win7-window-animations-restorer` fit as well. For a look in slow motion, set `AnimationDurationFactor` in the group `KDE` of `kdeglobals` to 20.
- KWin turns all animations off when it draws without a graphics card. `KWIN_EFFECTS_FORCE_ANIMATIONS=1` brings them back, for example in the test desktop.
- An effect that paints a window at another size needs `Region(viewport.deviceRect())`. With `Region::infinite()` KWin cuts the window off at the wrong place.
- KWin shows the outline of Aero Snap above all windows, and hides and destroys the window of `outline.qml` at once. So the sheet of glass is a `QtObject` with its window inside, and it leaves out the place of the dragged window.
- A window that changes its own size keeps its middle in place. The KWin script `lin09-windows` keeps the corner instead.
- KWin can maximize every window whose size can change, whatever buttons it has. Only a window rule stops that. Lin09's small windows get the tag `lin09-small` (`lib/window.cpp` in `lin09-apps`), and `/etc/xdg/kwinrulesrc` (`lin09-desktop`) keeps windows with this tag from being maximized. There is no rule against snapping: the effect `lin09-motion` turns it off while such a window is being dragged. For small windows of other programs, the frame (`aerodecoration.cpp`) takes the second press of a double-click.
- Never write `kdeglobals` through `openConfig("kdeglobals")` with `KConfig::Global`. Use `KConfig::Notify`.
- When somebody logs off, KWin asks all programs to close. After 10 seconds it sends the notification `cancellogout`, after 2 minutes it ends the programs by force. Closing that notification calls the log off off. The tray (`FlagSign.qml`) does this after 100 seconds, so nothing unsaved is lost.
- The screen locker asks for the password with a signal, and only after that signal it starts to wait for the answer. An answer from inside the signal is lost, and nobody asks again. So `Locker.qml` answers a moment later, also with an empty password, and after a minute without a result it lets the user type again.
- The screen locker makes one `LockScreen.qml` for each monitor. Many monitors drop their signal for a moment while they wake up. Then their page is deleted and a new one is made, but an open question is not asked again. So everything that has to survive this is in `Locker.qml`, one object for all pages: the question, the answer and the text typed so far. To try it in a virtual machine, write `off` and later `detect` to `/sys/class/drm/card1-Virtual-1/status`, and call `udevadm trigger -c change /sys/class/drm/card1` after each one. Without the second command KWin doesn't notice.
- The programs of Lin09 set `PLASMA_DEFAULT_SHELL` to Plasma's own package for all programs that they start (`App` in `lib/app.cpp`). So "Preview" of the lock screen names Lin09's package: `kscreenlocker_greet --testing --shell org.lin09.screens`. Only with `--testing` a click or a key closes the lock screen (`Access.preview`).
- The start screen, the question for the password of the drive and the update screen come from the start file (initramfs), which has its own copy of the theme `lin09` of Plymouth. The screens at a restart and a shutdown from the desktop come from the installed files. So `plymouth-theme-lin09` calls `lin09-start-file` after an update, which makes the start file again if its copy is an older one. An update that is installed at the restart still shows the old screens to its end.
- Plymouth draws one picture for all monitors, as large as the largest one, and each monitor shows the middle of it. A picture can't have another place on one of them, so what stands at the lower edge is measured from the lowest line that all monitors show (`BOTTOM`). To try two monitors, set `PLY_CREATE_FAKE_MULTI_HEAD_SETUP=1` for plymouthd in an X server of 1440 x 600. `DeviceScale=1` in `plymouthd.conf` keeps Plymouth from enlarging it. `lin09.script` sets all sizes: the screens with the wallpaper have the sizes of the sign-in screen (100 % up to 1440 lines), and the start screen follows the height. `scripts/test-boot-screen.sh` shows them without a restart.
- Open a menu when the mouse button is released. A menu that opens at the press takes the release away from the QML item, which then ignores the next click.
- A Plasma style needs its own `colors` file. Without it, texts take their color from the color scheme, also on glass that is always dark.
- Every frame of a gadget draws the whole desktop anew, and the start of any animation draws every window of plasmashell once. A gadget that changes every second must not animate small changes. `WAYLAND_DEBUG=client plasmashell` lists the frames as `commit`; on an idle desktop there is one per minute, for the clock, or one per second if its second hand is on.
- Qt takes a window for hidden when its last picture is not on the screen within 100 ms, and draws it anew when it comes back. Without a graphics driver a picture takes longer than that, so the desktop drew without an end. `lin09-drawing.sh` in `lin09-desktop` raises the limit to two seconds, and the glass (`glassitem.cpp`) asks for a new picture only after its window was really hidden.
- When a pinned program starts or ends, the task model takes its row away and puts another one there, in several steps. `TaskButton.qml` waits a moment before it moves its neighbors.
- `KFilePlacesModel` reports a drive that is in use twice: `teardownDone` with an error, then `errorMessage` with the names of the programs. Solid shows the inside of an encrypted stick as a drive of its own.
- `KFilePlacesModel` lists neither disc drives without a disc nor cameras. `Drives::list()` in the Explorer asks Solid for them.
- KDE's system tray takes the one-color version of a program's sign (`NAME-symbolic`) if there is one, and Kirigami paints it in the color of the text: `ink` in `Cell.qml` is white on the taskbar and dark in the window behind the arrow. A picture that a program sends itself can't be colored that way. `Shell.onLight()` turns white ones into their negative for that window.
- The password of a network folder is asked for by KDE's service `kiod6`, for all programs that use KIO. Its window is a `KPasswordDialog`, and the style of Lin09 gives it other words and another layout (`style/passwords.cpp` in lin09-aero). The fields, the check box and the way into the vault stay KDE's, so Lin09 neither keeps nor passes on a password. When KDE renames one of the parts, its own window appears as it is. The window gets its new layout when it is shown: `KPasswordDialog` is polished in its own constructor already, and a new layout at that moment crashes the service. KDE's question "Do you want to retry?" is answered with yes by itself, and the next window shows the reason. The service for Windows shares gives no reason, so the style compares place and user name with the last answer. On Wayland, nobody knows which window waits for the answer, so the KWin script `lin09-windows` keeps the question in front.

## Settings

- `replaced()` in `packages/lin09-apps/controlpanel/catalog.cpp` names the page of our own for each settings page of KDE that Lin09 has replaced. What KDE adds later turns up under "More Settings" by itself. `lin09-controlpanel --modules` lists all of them.
- The windows with OK, Cancel and Apply are pages of `lin09-properties`, built with `lib/propertysheet.h`. Call `whenSaved()` after all controls exist, because it looks for them.
- A `KConfigGroup` made from a plain `KConfig *` does not keep the file open. Keep a `KSharedConfigPtr` beside it.
- The picture on the page "Make it easier to read what's on your screen" (`controlpanel/screenpicture.cpp`) is the whole desktop, painted with every pixel that the display has and then reduced. Windows and glass come from the functions that also paint the real ones. The taskbar, the gadgets and the places of the icons are painted again after `lin09-shell`: change both.
- What only an administrator may change goes through `lin09-settings-helper` or `lin09-accounts-helper`, with an action of polkit each.
- `lin09-uac` asks for the password. `polkit-kde` stays installed, because `plasma-workspace` needs it, but its unit starts `lin09-uac`. That one also answers at `/org/kde/Polkit1AuthAgent`, where KDE's libraries ask.
- `05-lin09-uac.rules` decides when an administrator is asked. The level of the slider is in a file of its own, which `lin09-uac-level` writes.

## Files

- "Open" and "Save As" of Qt and KDE programs come from the platform theme `lin09` (`packages/lin09-aero/src/theme/`). It passes everything on to KDE's theme, except the file window, which is a part of the Explorer. GTK programs, Firefox and Flatpaks reach the same window through the portal `lin09.portal`.
- The platform theme uses private headers of Qt. When Fedora brings a new minor version of Qt, `lin09-aero` has to be built again. Until then, that update waits.
- KDE's "Open with" is replaced on the desktop through `KIO::setDefaultJobUiDelegateFactory()` (`packages/lin09-aero/src/qml/openwith.cpp`), and for other programs through the portal.

## Programs for Windows

- `lin09-windowsprograms` starts Wine for .exe and .msi files. `/etc/binfmt.d/wine.conf` stands in for the file of the same name that Wine brings.
- The folder with drive C: is made once for every user, without a display (`prepare()` in `lib/wine.cpp`). The wineserver of that run has to end before a program starts, or the program gets no window.
- Fedora's Gecko for Wine (2.47.4-11) crashes as soon as a page opens. `lin09-wine-gecko` makes packages with the same names from the original files of the Wine project. Their Release is 90, and the next Version of Fedora's packages takes over again. `scripts/build-packages.sh` downloads the files (`downloads` has their addresses and checksums). Wine prefers a copy in drive C:, so a rule for `systemd-tmpfiles` removes that at sign-in.
- Wine writes its registry to disk only every half a minute. A program that was just installed can take that long to show up in "Programs and Features".

## Qt

- Enter in an editable combo box replaces the typed text with the first list entry that starts the same way. `typeInto()` in `lib/dialogs.h` prevents that. The list of suggestions also keeps the key for itself and only closes, so `typeInto()` lets Enter press the default button of the window too.
- A `Lin09::Window` deletes itself when it is closed. Create it with `new`.
- A `QProcess` that is deleted while its program still runs sends `finished()` once more, to a window whose widgets are gone. `processOf()` in `lib/system.h` prevents that. `runLater()` lets the program go on, because "OK" closes a window at once.
- Create a `QQuickWidget` before its window is shown. Otherwise Qt makes the window anew, and it flashes.
- `QStackedWidget` is as large as its largest page. Hidden pages get the size policy `Ignored`.
- `QTextDocument::drawContents()` takes the text color from the theme, so a print is white in the dark theme. `drawOnPaper()` in `lib/widgets.h` prints black text.
- On Wayland, `QPrintDialog` proposes only a folder for "Print to File". `lib/window.cpp` adds the name of the document.
- A D-Bus error reply has its message as first argument, and as a truth value that message counts as "yes". `Bus::ask()` in `lib/system.h` checks for errors first.
- systemd and its helpers (names of the computer, time, language, sessions) give a user 25 seconds to type a password, and firewalld answers nobody else in the meantime. `authorize()` in `lib/system.h` asks polkit first, without a limit.
- An action of polkit passes its answer on only to the actions that it lists itself (`org.freedesktop.policykit.imply`), not to those that they list.
- polkit tells an agent only the numbers of two processes: the one that asks and the one that speaks for it (`pkexec`). `uac/program.cpp` reads the rest from `/proc`.
- The setup removes the installer from the new system, and with it every package that only the installer needed. A program that Lin09 starts itself has to be a `Requires` of our packages, also when it is in the image already. `dbus-run-session`, which "Run as administrator" needs, was missing for that reason.
- A slow or broken USB stick answers after minutes. Nothing in the main thread of a program may ask it for its size (`QStorageInfo`); see `Drives::measure()` in the Explorer.
- A dialog that opens inside the result of a KIO job can hide behind the window and block it. Open it with `QTimer::singleShot(0, …)`.
- A program without a window that uses KIO needs `setQuitLockEnabled(false)`, or it ends with its first job.
- KIO-FUSE gives programs a path for files that are elsewhere. It refuses phones, and its paths into a zipped folder lead nowhere. `Files::withPaths()` in the Explorer copies such files instead.
- KIO copies a file from a phone under another name (`.part`) and renames it at the end. Small pictures and the selection have to wait for that (`Model::settled()`).
- UDisks does not close an open volume before it formats or deletes it. Disk Management does that itself.

## Packages and updates

- `pkexec` stops if its parent process ends. Start it through `/bin/sh -c 'pkexec "$@"; exit $?'`.
- Don't open a window inside a signal of a PackageKit transaction.
- PackageKit asks for a password only if the program has set the hint `interactive=true`: call `packagesMayAsk()` in `lib/system.h` first. Otherwise it refuses at once, with "Failed to obtain authentication". `pkcon -y` sets the hint to "no". Only a test in the user's own session on an installed system shows this.
- PackageKit answers only after it has read all package lists, and the first time it also downloads them. systemd would end it after 45 seconds, and its Qt library gives up after 25. So `lin09-desktop` gives the service ten minutes, and programs call `startPackageKit()` before anything else.
- PackageKit does one thing after the other. Shortly after a search or an installation ends, its main thread waits until the next one is done and answers nobody. So a question can get no answer within the 25 seconds of the Qt library, although nothing is wrong: `noAnswer()` in `lib/system.h` recognizes that. Ask again, and wait with `startPackageKit()` before. Programs of Lin09 that look for updates also wait for each other, with the name `org.lin09.UpdateSearch` on the user's bus.
- PackageKit doesn't wait when dnf5 changes packages without it, for example for a driver. It fails at once, with "Failed to acquire system repo lock". `othersWork()` in `lib/system.h` recognizes this error, and the programs of Lin09 wait until dnf5 has finished.
- PackageKit reads the list of packages when it starts, when it looks for updates and two seconds after dnf5 has changed something. If the lock is still held at that moment, PackageKit sees no packages at all from then on, not even the installed ones, and it reports no error: every search is a success without results, and a download of updates is a success without packages. Only a new start or a look for updates helps. A change that fails because of the lock has the same result. So after an error or an empty answer call `wakePackageKit()` in `lib/system.h`: it waits until the lock is free, starts PackageKit again if it sees nothing, and tells whether it is worth asking again. The installation of a file is the exception: it only fails, and PackageKit sees the packages again after that. So call it before that, too.
- `pk-offline-update` waits only 25 seconds for PackageKit at the restart. The drop-in `lin09-offline-update.conf` starts PackageKit first and waits until it is ready.
- PackageKit stops at the first package that it can't download. It doesn't say which one that was, and a failed download, a wrong checksum and a full drive give the same error. `updater/download.cpp` finds the updates in question by trying them alone, leaves them out with everything that needs them, and downloads the rest as a whole. The offline update installs exactly the packages of the last successful download.
- PackageKit's list of updates also has packages that are new on the computer. `UpdatePackages` passes over them without an error, unless another update of the same call needs them. So such an update is left out together with the one that brings it.
- An empty list for PackageKit's `UpdatePackages` means all updates, not none.
- To move programs into a package of their own, name the new package in `Recommends:` of the old one. Installed systems then get it with the update, and it stays away when the user has removed it. With `Obsoletes:` in the new package, PackageKit doesn't install it. The image doesn't install recommended packages, so `image/lin09.kiwi` names them.
- Apps that can be uninstalled each have a package with `Provides: lin09-program`. `controlpanel/pages_features.cpp` lists them. A program that opens another one asks `hasProgram()` first, and hides the link when it is missing. `scripts/update-texts.py` gives these packages the number of the update without a text, so that Lin09 Update shows one entry for all of Lin09.
- An unfinished download leaves a part of the file in PackageKit's cache, or an empty file. A package is there only if its size is right.
- "Download sources" writes to `/etc/dnf/repos.override.d/99-config_manager.repo` with `dnf5 config-manager`. The files of the sources stay as they are.
- Catalogs for Get Programs: the AppStream plugin of libdnf5 puts the ones of the sources into `/var/cache/swcatalog`. A source without one, such as Google's for Chrome, is asked with `dnf5 repoquery` for packages that have a menu entry. Drivers are not there, they have their own page.
- "More codecs" is the package `libavcodec-freeworld` from RPM Fusion. It stands beside Fedora's library, in `/usr/lib64/ffmpeg`, and every program that starts from then on takes it first. A program that already runs keeps Fedora's, so Media Player and Photo Viewer start again (`lib/again.h`). HEIC pictures are H.265 inside. libheif reads them with the package `libheif-ffmpeg`, which uses the same library. `lib/codecs.cpp` has the list of what it adds: compare `ffmpeg -codecs` before and after when FFmpeg gets a new version. The helper turns on the source and installs the package in one go, because each of the two has its own action of polkit and would ask for the password.
- The build container has more packages than the machine that builds for the update site. To find a missing `BuildRequires`, build in a fresh `fedora:45` container.
- The newest entry in the changelog of a package is the text that Lin09 Update shows for its update, so write it for people who only use Lin09. The entry of `lin09-release` comes first and stands for the whole build. `scripts/update-texts.py` puts the texts on the update site.
- The line `- Part of KB1001001` in that entry names the update of Lin09 that the package belongs to. Every update needs its article `docs/updates/KB1001001.md`: `update-texts.py` makes the address for "More information" from it and stops without it. The numbers are the version (10), the build (01) and the update for this build (001). Lin09 Update reads the number from the addresses, and its history reads it from the changelogs of the installed packages.
- An RPM macro must not be called `build`: it replaces the `%build` section.
- RPM's build takes away the executable bit from files without a first line `#!`. Desktop icons need it: install them with `-m755`.

## Drivers

- `drivers/drivers.json` holds the drivers that "Device Drivers" offers, `drivers/sources.json` where they come from. Look at both when RPM Fusion or negativo17 has a new long-term version. `chips` are the PCI numbers that a driver supports: compare them with "Supported chips" in the README of the new version.
- `lin09-driver-helper` does the work. A change runs in `lin09-driver.service`, so it goes on when the window is closed. The page follows `/run/lin09-driver/state.json`, and `/var/log/lin09-driver.log` tells everything. `Report` in `controlpanel/pages_drivers.cpp` shows a message when the change is over and nobody looks at the page. It keeps the Control Panel running without a window until then.
- `akmod-nvidia` of RPM Fusion has both kernel modules and decides while it builds, with the lines in `/etc/rpm/macros.nvidia-kmod`. `akmod-nvidia-open` needs `akmod-nvidia` as well, so both would be built: don't use it.
- The tools that build the driver fit the newest Linux, so the newest Linux comes along. `dnf5 install` leaves an installed older version as it is and brings only a part of the new Linux, without Wi-Fi and sound. That is why the helper uses `dnf5 do` with `upgrade` for what is there and `install` for the rest.
- All packages are downloaded before anything changes. dnf5 works with a copy of the list of installed packages for that, without the old driver. Otherwise it takes the packages of the other maker, which have the same names, for the new ones and doesn't download them.
- The old driver goes away in a transaction of its own, because the scripts of its packages take out kernel options that the new ones add.
- The key for Secure Boot has to exist before the first module is built, or the module is not signed.
- RPM Fusion and negativo17 use the same names for different packages. So the packages of one of them are hidden while the driver comes from the other one.

## Setup

- Anaconda does not run `/usr/share/anaconda/post-scripts/` when it gets its answers from a file. The engine passes these steps on.
- Anaconda opens the SSH port in the firewall unless the answers contain `firewall --use-system-defaults`.
