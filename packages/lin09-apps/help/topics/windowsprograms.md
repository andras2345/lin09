# Run Windows programs
<!-- Programs: exe wine bottles msi windows program game proton steam compatibility virtual machine registry regedit drive c uninstall -->
Many Windows programs run in Lin09 with the help of **Wine**. Not all of them do, so look for a Linux version first in [Get Programs](run:lin09-getprograms).

## Open a program or an installation file

Double-click the .exe or .msi file. The first time, Lin09 offers to turn on Windows programs. It downloads Wine, makes a drive C: for you, and then starts the program. After that, every Windows program opens with a double-click.

You can also turn it on before you need it: open [Windows Programs](settings:windowsprograms) in the Control Panel and click **Turn on Windows programs**.

## Uninstall a Windows program

Open [Programs and Features](settings:programs). Windows programs are in the same list as all other programs. Select the program and click **Uninstall**.

## Settings, drive C: and the registry

[Windows Programs](settings:windowsprograms) in the Control Panel opens drive C:, the registry, and the settings of Wine, for example the version of Windows that the programs see. It can also end all Windows programs, and start over with an empty drive C:.

## A program doesn't start

Run the [Windows programs troubleshooter](<run:lin09-troubleshoot windowsprograms>). Some programs need a part of Windows that Wine doesn't have.

**Bottles**, from Get Programs, keeps every Windows program in its own box and sets up what it needs. It is the better choice for bigger programs.

## Games

Install **Steam** from Get Programs. In its settings, turn on *Steam Play for all other titles*. Most Windows games then start with one click. Games with some kinds of cheat protection don't run; protondb.com tells which.

## If nothing helps

A **virtual machine** runs a complete Windows in a window. Turn on **Virtual machines** in [Lin09 Features](settings:features). You need your own Windows license and its installation file from Microsoft.
