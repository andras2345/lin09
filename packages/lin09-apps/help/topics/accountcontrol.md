# What is User Account Control?
<!-- Security and maintenance: uac user account control notify ask permission shield administrator password dim allow yes no -->
Some changes concern the whole computer, for example when a program is installed. Before that, the desktop gets dark and a window asks: **Do you want to allow the following program to make changes to this computer?**

- You know the program, and you started it yourself: type your password and click **Yes**.
- You don't know it, or you did not start anything: click **No**. Then nothing changes.

The window tells the name of the program and where it comes from. **Show details** has more. A yellow band means that Lin09 does not know the publisher. Look twice then.

A small **shield** on a button or a link says before the click that Lin09 will ask.

## Choose when Lin09 asks

Open [User Account Control Settings](settings:users/10) and move the slider.

| Step | Lin09 asks |
| --- | --- |
| Always notify | When a program wants to change the computer, and when you change settings that concern everybody |
| Default | When a program wants to change the computer. You can set the clock or the name of the computer without a question |
| The step below | The same, but the desktop does not get dark |
| Never notify | Never. This is not recommended: every program that an administrator starts can then change the whole computer |

The slider is for administrators. People with a **standard** account always need the password of an administrator.

## See also

- [Users and passwords](topic:users)
- [Security](topic:security)
