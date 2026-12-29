# Coming from Windows: where things are
<!-- Getting started: windows switch move from where find equivalent instead difference drive letter c: exe registry -->
Most things are where you expect them. This list helps with the rest.

| In Windows | In Lin09 |
| --- | --- |
| Drive C: | [Computer](<run:lin09-explorer computer:/>) shows all drives. The system itself is in the folder **/** |
| C:\Users\Name | [Your personal folder](<run:lin09-explorer ~>), at the top right of the Start menu |
| Program Files | Programs have no folder of their own. Remove them in [Programs and Features](settings:programs) |
| Download a setup.exe | [Get Programs](run:lin09-getprograms) finds and installs programs. No web search is needed |
| Windows Update | [Lin09 Update](settings:update). It also updates all your programs |
| Task Manager | [Task Manager](run:lin09-taskmanager), Ctrl+Shift+Esc |
| Device Manager | [Device Manager](settings:devicemanager). Most drivers are part of Lin09 |
| Command Prompt | [Command Prompt](run:lin09-commandprompt). `dir`, `cls`, `copy` and other Windows commands work, too |
| Notepad, Paint, WordPad | The same names, in the Start menu under Accessories |
| Microsoft Office | LibreOffice opens and saves Office files. Install it with [Get Programs](run:lin09-getprograms) |
| Run as administrator | Lin09 asks for your password when a step needs it |
| Hidden files | Their names begin with a dot. Folder Options shows them |
| Commands such as msconfig, msinfo32 or cmd | They work in the Run window, **Windows key + R** |
| User Account Control | [The same window, with a password](topic:accountcontrol) |
| The registry | There is none. Each program keeps its settings in your personal folder |

## Small differences

- **Names of files** are case-sensitive: *Letter.txt* and *letter.txt* are two different files.
- Folders are separated by **/** instead of **\\**.
- Unplug USB drives only after you click the drive icon near the clock and choose **Eject**.

## Your Windows programs

Many Windows programs run in Lin09. See [Run Windows programs](topic:windowsprograms).

## Your Windows files

If Windows is still on this computer, its drive is in [Computer](<run:lin09-explorer computer:/>). See [Transfer files from another computer or drive](topic:transfer).
