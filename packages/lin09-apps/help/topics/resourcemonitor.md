# Resource Monitor
<!-- Lin09's own programs: resmon cpu memory disk network slow busy which program uses drive handle module port connection -->
[Open Resource Monitor](run:lin09-resourcemonitor)

It shows which programs use the processor, the memory, the drives and the network.

- **Overview** has the most important numbers of all four. Click a grey bar to open or close its list.
- **CPU** also lists services. Check a program to see which files it has open (**Associated Handles**) and which libraries it uses (**Associated Modules**).
- **Memory** shows how much is in use, and what is ready to be used again.
- **Disk** shows which files are read and written, and how busy each drive is.
- **Network** shows who your programs talk to, and which ports wait for other computers.

## One program at a time

Check the box of a program. All other lists then show only what belongs to it, and an orange line in the charts shows its share. This is the same on all tabs. Take the check mark away to see everything again.

## Who has this file open?

Open **Associated Handles** on the **CPU** tab and type a part of the file's name into the search box. This helps when Lin09 says that a file or a drive is in use.

## Programs of other users

At first you see the files and the network use of your own programs only. Click **Show the programs of all users** at the top. An administrator's password is needed.

The numbers in the lists are averages of the last minute. The network use of video calls and some websites (they use UDP) is counted only when you see the programs of all users.
