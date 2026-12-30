# Devices and drivers
<!-- Devices: device driver hardware usb eject graphics nvidia nouveau broadcom secure boot mok firmware camera not recognized plug autoplay insert stick disc -->
Plug a device in and use it. Almost all drivers are part of Lin09, so there is no setup file and no disc.

- [Devices and Printers](settings:devices) shows what is connected.
- [Device Manager](settings:devicemanager) shows every part of the computer with its driver. A yellow sign marks parts without one.
- [System Information](topic:system) shows what is in the computer, and the health of the drives.
- Click the **drive icon** near the clock and choose **Eject** before you unplug a drive.

## When you insert a drive, a disc or a phone

The **AutoPlay** window shows what you can do with it, for example open its folder or look at its pictures. Select **Always do this** first, and Lin09 does the same every time for this kind of files. [AutoPlay](settings:autoplay) in the Control Panel changes that, or turns the window off.

## A device does not work

1. Try another USB port, without a hub.
2. Install the [updates](settings:update). New devices often need a new version.
3. Look at the optional updates in [Lin09 Update](settings:update). New firmware from the makers of the devices is among them, unless **Firmware updates** is turned off in [Lin09 Features](settings:features).
4. Start the [troubleshooter for devices](<run:lin09-troubleshoot devices>), the one for the [printer](<run:lin09-troubleshoot printer>) or the one for [Bluetooth](<run:lin09-troubleshoot bluetooth>).

## Choose another driver

Some devices work with several drivers, for example graphics cards from NVIDIA and Wi-Fi cards from Broadcom. [Device Drivers](settings:drivers) lists them. The driver of Lin09 is enough for everyday work. For games, NVIDIA's official driver is faster.

1. Select a driver, click **Apply** and type your password. Lin09 downloads the driver, removes the old one and builds the new one for your version of Linux. This can take 15 minutes. You can go on with your work.
2. Click **Restart now**.

To go back, select the driver of Lin09 in the same list. If the screen stays black after the restart, see [The screen stays black](topic:blackscreen).

All drivers from NVIDIA in the list are official ones. RPM Fusion and negativo17 are two makers of packages: they pack the files from NVIDIA in different ways. If you have problems with one of them, try the other one.

## Secure Boot asks for a password

With Secure Boot, the computer only takes drivers that it trusts. So [Device Drivers](settings:drivers) shows a password after the installation. Write it down, and restart the computer. A blue screen appears:

1. Press a key within 10 seconds.
2. With the arrow keys and Enter, select **Enroll MOK**, then **Continue**, then **Yes**.
3. Type the password and press Enter. Nothing appears while you type.
4. Select **Reboot**.

If you missed the blue screen, open [Device Drivers](settings:drivers) again and click **Ask again at the next start**.
