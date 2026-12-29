# Drives and volumes
<!-- Security and maintenance: disk management partition volume format shrink extend delete drive letter new ssd hard usb stick -->
[Disk Management](run:lin09-disks) shows the drives of this computer and how they are divided into volumes. The upper half lists the volumes. The lower half draws each drive as a bar.

- **Black** areas are empty and belong to no volume. **Blue** areas are volumes.
- Right-click a volume or an empty area to see what you can do with it.

## Use a new drive

1. A new drive is **Not initialized**. Right-click its gray box at the left and choose **Initialize Disk**.
2. Right-click the black area and choose **New Simple Volume**.
3. Follow the steps: choose the size, a name and the file system.

Choose **exFAT** or **NTFS** if Windows also uses the drive, and **Btrfs** or **ext4** if only Linux does.

## Make a volume smaller

Right-click it and choose **Shrink Volume**. The files stay. Make a copy of important files first anyway.

## Careful

**Format** and **Delete Volume** remove everything on the volume. Disk Management asks before it does that. It does not let you delete the volume that Lin09 runs from.
