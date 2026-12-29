# Devices and drivers
<!-- Devices: device driver hardware usb eject graphics nvidia firmware camera not recognized plug autoplay insert stick disc -->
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
3. Turn on **Firmware updates** in [Lin09 Features](settings:features). They come from the makers of the devices.
4. Start the [troubleshooter for devices](<run:lin09-troubleshoot devices>), the one for the [printer](<run:lin09-troubleshoot printer>) or the one for [Bluetooth](<run:lin09-troubleshoot bluetooth>).

## NVIDIA graphics

The driver of Lin09 is enough for everyday work. For games, NVIDIA's own driver is faster. It comes from the separate rpmfusion.org sources, and their page tells how to add it to Fedora 45, which fits Lin09, too.
