# Share files on your network
<!-- Network and internet: share folder samba smb homegroup network computer other public printer -->
## Open files of another computer

Open [Network](<run:lin09-explorer network:/>). Computers that share something appear after a moment. If one is missing, type its name into the address bar, for example `\\OFFICE-PC` or `smb://office-pc`.

If Lin09 asks for a password, type the user name and the password that you have on the other computer. With **Remember my credentials**, it doesn't ask again. [Credential Manager](settings:credentials) shows the passwords that it keeps.

To keep a shared folder at hand, use **Map network drive** in the bar of [Computer](<run:lin09-explorer computer:/>).

## Share your own folder

1. Turn on **File sharing** in [Lin09 Features](settings:features).
2. Right-click the folder, choose **Properties** and then **Share**.
3. Choose who may open it.

Lin09 opens the [firewall](settings:firewall) only for home and work networks. In a public network nobody sees your folders.
