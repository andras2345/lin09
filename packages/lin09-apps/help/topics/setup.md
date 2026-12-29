# Install Lin09
<!-- Security and maintenance: install setup usb stick iso dual boot next to windows partition reinstall repair live try -->
## Make a USB drive

Download the image of Lin09, and write it to a USB drive of at least 8 GB with Fedora Media Writer, Rufus or balenaEtcher. Everything on that drive is erased.

## Start from it

Turn the computer on and press the key for the boot menu, often **F12**, **F11**, **F8** or **Esc**. Choose the USB drive.

- **Try Lin09 without installing** opens the full desktop. Nothing on your drives is changed.
- **Install now** starts the setup. On the desktop, the icon **Install Lin09** does the same.

## Which type of installation?

**Install next to** keeps the system that you have. Setup makes its partition smaller and shows you the sizes before it does anything. At every start you choose between the two.

**Custom** lets you choose the drive or partition. Everything on it is **erased**. Copy your files to another drive first.

If Windows encrypts the drive with BitLocker, its partition can't be made smaller from here. In Windows, open *Disk Management*, right-click the drive, and choose *Shrink Volume*. The free space is then offered in the setup.

## The first start

After the installation, Lin09 asks for your name and a password, how updates are installed, the time, your wireless network, and whether you are at home, at work or in a public place. You can change all of it later in the [Control Panel](<run:lin09-controlpanel>).
