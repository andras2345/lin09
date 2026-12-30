<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="art/out/logo/lin09-wordmark-white.svg">
    <img alt="Lin09" src="art/out/logo/lin09-wordmark.svg" width="360">
  </picture>
</p>

Lin09 is a Linux distribution with the glass look and the working habits of the Windows 7 desktop. It is built on Fedora 45 with KDE Plasma, and it brings its own desktop and its own apps, all written and drawn for Lin09.

**Build 1** is the first release. [Download it here](#download).

<p align="center">
  <img src="docs/screenshots/desktop.png" alt="The desktop with gadgets and the open Start menu" width="840">
</p>

| | |
|:---:|:---:|
| <img src="docs/screenshots/windows.png" alt="A folder window with large pictures behind the Media Player"><br>Glass windows | <img src="docs/screenshots/flip-3d.png" alt="Five windows standing behind each other"><br>Flip 3D |
| <img src="docs/screenshots/programs.png" alt="WordPad, Solitaire and the Calculator"><br>WordPad, Solitaire and Calculator | <img src="docs/screenshots/control-panel.png" alt="The Control Panel with its eight categories"><br>Control Panel |

<p align="center">
  <img src="docs/screenshots/setup.png" alt="The first page of the setup with Install now and Try Lin09 without installing" width="420"><br>Setup
</p>

## Features

- **Glass windows.** Real blur, light streaks and glowing buttons. Windows swing open, fall away to their button on the taskbar, and stretch to their new place when you maximize or snap them.
- **The desktop habits you know.** Aero Snap, Shake, Peek, a glass Alt+Tab with live previews, and Flip 3D.
- **Taskbar and Start menu.** Grouped taskbar buttons with live previews and jump lists. A two-column Start menu with search. Messages come up as balloons and wait in the Action Center.
- **AutoPlay.** Plug in a USB stick or a camera card, and a window asks what to do with it. A page in the Control Panel keeps the answers.
- **Gadgets.** A gallery with calendar, clock, CPU meter, currency, news, picture puzzle, slide show and weather.
- **Its own setup.** Try Lin09 from the USB stick, install it next to the system that you have, or use a whole drive. The first start asks for name, password, updates, time and network.
- **Its own look, made from scratch.** A widget style, icons, pointers and sounds, all made by scripts in this repository. The sign-in, lock and update screens match.
- **One Control Panel for everything.** All settings of the system, sorted as you expect them, with a search that knows single tasks. Mouse, sound, date and time, system properties and others are windows with OK, Cancel and Apply. Lin09 Update is one of its pages.
- **Device Drivers.** One list with NVIDIA's official drivers for your graphics card, in several versions and from two sources. Lin09 installs the one that you select, and helps with Secure Boot.
- **User Account Control.** Before a program changes the computer, the desktop gets dark and Lin09 asks. A slider sets how often.
- **Troubleshooters.** For the Internet, sound, printers, updates, performance and more: they look for the cause, repair what they can, and tell what they found.
- **The same windows everywhere.** "Open", "Save As", "Open with" and the properties of files are Lin09's own, also in Firefox.
- **Programs for Windows.** Turn them on under Lin09 Features, and many .exe and .msi files start with a double-click. This part uses Wine.
- **Its own apps.** File manager, Notepad, WordPad (opens and saves .docx, .odt and .rtf), Paint, Calculator, Sticky Notes, Snipping Tool, Media Player, Photo Viewer, Font Viewer, Sound Recorder, Task Manager, Resource Monitor, System Information, Event Viewer, Disk Management, Command Prompt, Mobility Center, Remote Desktop Connection, Magnifier, Character Map, Help and Support, Get Programs, Solitaire, FreeCell, Spider Solitaire and Minesweeper.
- **Lighter than Fedora KDE.** No LibreOffice, no mail and calendar suite, no crash reports sent to Fedora.
- **Fedora underneath.** Every Lin09 part is a normal package on top of Fedora, so Fedora's updates keep coming.

## Download

Lin09 needs a PC with a 64-bit processor (x86-64), 4 GB of memory and 20 GB of free space. Secure Boot can stay on.

1. Get both parts of the ISO from [Releases](https://github.com/andras2345/lin09/releases). GitHub allows 2 GiB per file, so there are two.
2. Join them.
   - Windows, in the Command Prompt: `copy /b Lin09-1.0-build1.iso.001 + Lin09-1.0-build1.iso.002 Lin09-1.0-build1.iso`
   - Linux: `cat Lin09-1.0-build1.iso.00? > Lin09-1.0-build1.iso`
3. Compare the checksum with the one on the release page.
   - Windows: `certutil -hashfile Lin09-1.0-build1.iso SHA256`
   - Linux: `sha256sum Lin09-1.0-build1.iso`
4. Write the ISO to a USB stick of 4 GB or more, for example with [Fedora Media Writer](https://github.com/FedoraQt/MediaWriter/releases). This erases the stick.
5. Start the computer from the stick. **Try Lin09 without installing** changes nothing on your drives. Back up your files before you click **Install now**.

## Updates

Installed Lin09 systems get updates from two places:

- **Fedora**, for the system, the kernel, KDE and Firefox.
- **The Lin09 update site**, https://andras2345.github.io/lin09/, for Lin09's own packages. GitHub builds and signs them (workflow `Packages`). Signing key fingerprint: `B322 3D80 071F 395B 50A5  B4ED EEF3 B58D 9582 4E34`.

## Folders

| Folder | What is in it |
|---|---|
| `image/` | the image description for KIWI: package list, last changes (`config.sh`), start menu of the stick |
| `packages/` | Lin09's own packages |
| `art/` | the program that draws logo, wallpaper and boot screen, with its results in `art/out/` |
| `scripts/` | building, checking and testing; `scripts/dev/` is the fast test desktop |
| `container/` | the container that all of this runs in |
| `docs/` | notes for work on Lin09, and the pictures of this page |
| `repo/` | made by the scripts: the packages from `packages/` |

## Packages

| Package | What is in it |
|---|---|
| `lin09-release` | name and version of the system, source of Lin09's updates |
| `lin09-artwork` | logo, wallpapers, boot and update screen |
| `lin09-aero` | glass: window frame, buttons and menus, movements of windows, drawing library |
| `lin09-shell` | taskbar, Start menu, clock, Action Center, gadgets, Alt+Tab, Flip 3D, Aero Snap |
| `lin09-icons` | icons, pointers and sounds, all drawn and made by scripts |
| `lin09-apps` | the apps, the Control Panel, the setup and the first start |
| `lin09-paint`, `lin09-solitaire` and 14 more | the apps that can be uninstalled one by one, all made by `lin09-apps` and `lin09-shell` |
| `lin09-signin` | sign-in screen, lock screen and the screen for Ctrl+Alt+Delete |
| `lin09-desktop` | default settings, All Programs menu, settings of the live system |
| `lin09-wine-gecko` | web pages and help files in Windows programs, with the original files of the Wine project |

## Build

Needs Docker, about 25 GB of free space and an internet connection.

```
docker build -t lin09-builder container/
docker run -d --name lin09 --privileged --network host -v "$PWD:$PWD" -w "$PWD" -v /dev:/dev lin09-builder

docker exec lin09 scripts/build-packages.sh         # Lin09's own packages
docker exec lin09 scripts/build-iso.sh /var/tmp/lin09
docker exec lin09 scripts/check-image.sh /var/tmp/lin09/root
docker exec lin09 scripts/check-iso.sh /var/tmp/lin09/iso/*.iso
```

## Test in an emulator

`scripts/vm.py` starts the ISO in an emulator and controls it: pictures of the screen, keys, mouse, commands. Its help text lists everything. `--secure` starts it with Secure Boot on.

`scripts/try-tree.sh` runs a command in a throwaway copy of the system tree, without an emulator.

The emulator cannot show touch, pen, Wi-Fi, sound, sleep or speed. Those need a real PC.

## Good to know

- Lin09 uses Fedora's kernel, so it starts with Secure Boot on or off.
- Lin09's setup is a window with an engine behind it (`packages/lin09-apps/setup/engine/`). The engine looks for other systems and makes room; Fedora's Anaconda does the installation. `scripts/test-setup-engine.py` tests the engine with practice drives.
- Anaconda skips `/usr/share/anaconda/post-scripts/` when it gets its answers from a file. The engine passes Lin09's steps on, and `image/config.sh` does the same for Anaconda's own web interface.
- The first start saves the chosen keyboard for the system, but not for the new user's desktop. `packages/lin09-desktop/system/lin09-keyboard.sh` does that at the first sign-in.
- `scripts/check-image.sh` compares the Control Panel with all settings pages of the system, so none can get lost. It also finds programs that Lin09 starts and that an installed system would not have.
- Fedora names, logos and wallpapers are left out, because they are trademarks. `scripts/check-image.sh` checks that.

## Disclaimer

Please be aware that this operating system has been entirely coded by Claude, minus the Fedora base, of course. For that reason, I would refrain from installing it on a personal computer, unless it is exclusively meant for testing or for messing around with. Do not rely on this operating system as a daily driver. We do not take responsibility for any damages or losses caused by this operating system.

The Lin09 Update service does exist to provide updates, but updates will not be guaranteed. There is always the risk of staying on a buggy and unstable operating system, so please carefully consider before installing this operating system on anything important.

---

Nothing made by Microsoft is inside Lin09. Lin09 is not affiliated with Microsoft or the Fedora Project.
