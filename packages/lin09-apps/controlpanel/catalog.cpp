// SPDX-License-Identifier: GPL-2.0-or-later
#include "catalog.h"
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>

namespace Catalog
{
static const char *spaces[] = {"plasma/kcms/systemsettings", "plasma/kcms/systemsettings_qwidgets", "plasma/kcms/kinfocenter", "plasma/kcms", "plasma/kcms/desktop"};

static const QHash<QString, KPluginMetaData> &modules()
{
    static const auto all = [] {
        QHash<QString, KPluginMetaData> h;
        for (const char *s : spaces)
            for (const auto &m : KPluginMetaData::findPlugins(s))
                if (!h.contains(m.pluginId()))
                    h.insert(m.pluginId(), m);
        const KPluginMetaData trash("kcm_trash");
        if (trash.isValid())
            h.insert("kcm_trash", trash);
        return h;
    }();
    return all;
}
KPluginMetaData module(const QString &id) { return modules().value(id); }
QStringList allModules()
{
    auto l = modules().keys();
    l.sort();
    return l;
}

/// Modules of KDE whose settings have their place on pages of our own
static const QHash<QString, QString> &replaced()
{
    static const QHash<QString, QString> all{
        {"kcm_users", "users/1"}, {"kcm_mouse", "mouse"}, {"kcm_cursortheme", "mouse/1"}, {"kcm_touchpad", "mouse/4"}, {"kcm_keyboard", "run:lin09-properties input"}, {"kcm_clock", "datetime"}, {"kcm_regionandlang", "region"}, {"kcm_spellchecking", "region/2"},
        {"kcm_powerdevilprofilesconfig", "power/1"}, {"kcm_mobile_power", "power/1"}, {"kcm_kscreen", "display/1"}, {"kcm_nightlight", "display/2"}, {"kcm_nighttime", "display/2"}, {"kcm_componentchooser", "defaults/1"}, {"kcm_wallpaper", "background"}, {"kcm_fontinst", "fonts"}, {"kcm_fonts", "fonts/1"},
        {"kcm_mobile_wifi", "connections/1"}, {"kcm_mobile_wired", "connections"}, {"kcm_mobile_hotspot", "run:lin09-connect hotspot"}, {"kcm_proxy", "internet"}, {"kcm_webshortcuts", "internet"}, {"kcm_baloofile", "indexing"}, {"kcm_plasmasearch", "indexing"}, {"kcm_krunnersettings", "indexing"},
        {"kcm_animations", "effects"}, {"kcm_screenlocker", "lock"}, {"kcm_pulseaudio", "sound"}, {"kcm_soundtheme", "sound/2"}, {"kcm_krdpserver", "remote"}, {"kcm_about-distro", "system"},
        {"kcm_recentFiles", "privacy"}, {"kcm_feedback", "privacy/1"}, {"kcm_autostart", "startup"}, {"kcm_smserver", "startup/1"}, {"kcm_trash", "run:lin09-properties recyclebin"}, {"kcm_desktoppaths", "run:lin09-properties folders"},
        {"kcm_notifications", "notifications"}, {"kcm_access", "access"}, {"kcm_plasmalogin", "signin"},
        {"kcm_cpu", "info"}, {"kcm_memory", "info"}, {"kcm_disks", "info"}, {"kcm_block_devices", "info"}, {"kcm_pci", "info"}, {"kcm_usb", "info"}, {"kcm_audio_information", "info"}, {"kcm_sensors", "info"}, {"kcm_interrupts", "info"},
        {"kcm_firmware_security", "info"}, {"kcm_network", "info"}, {"kcm_samba", "info"}, {"kcm_edid", "info"}, {"kcm_vulkan", "info"}, {"kcm_egl", "info"}, {"kcm_glx", "info"}, {"kcm_opencl", "info"}, {"kcm_vaapi", "info"},
        {"kcm_wayland", "info"}, {"kcm_xserver", "info"}, {"kcm_kwinsupportinfo", "info"},
    };
    return all;
}
QString replacement(const QString &module) { return replaced().value(module); }

const QList<Category> &categories()
{
    static const QList<Category> l{
        {"security", "System and Security", "lin09-cat-security", {{"Review your computer's status", "actioncenter"}, {"Check for updates", "update"}, {"Find and fix problems", "troubleshooting"}}},
        {"network", "Network and Internet", "lin09-cat-network", {{"View network status and tasks", "network"}, {"Connect to a network", "run:lin09-connect join"}, {"Choose a proxy server", "internet"}}},
        {"hardware", "Hardware and Sound", "lin09-cat-hardware", {{"View devices and printers", "devices"}, {"Add a device", "bluetooth"}, {"Adjust commonly used mobility settings", "mobility"}}},
        {"programs", "Programs", "lin09-cat-programs", {{"Uninstall a program", "programs"}, {"Get programs", "getprograms"}}},
        {"users", "User Accounts", "lin09-cat-users", {{"Change your account picture", "users/6"}, {"Add or remove user accounts", "users/1"}}},
        {"appearance", "Appearance and Personalization", "lin09-cat-appearance", {{"Change the theme", "personalization"}, {"Change desktop background", "background"}, {"Adjust screen resolution", "display/1"}}},
        {"region", "Clock, Language, and Region", "lin09-cat-region", {{"Change keyboards or other input methods", "region/1"}, {"Change display language", "region/1"}}},
        {"access", "Ease of Access", "lin09-cat-access", {{"Make the computer easier to use", "access"}, {"Optimize visual display", "access/1"}}},
    };
    return l;
}

const QList<Item> &items()
{
    static const QList<Item> list = [] {
        QList<Item> l{
            // ---- System and Security
            {"actioncenter", "Action Center", "lin09-actioncenter", "Shows whether anything needs your attention", {"security"}, {{"Check your computer's status and resolve issues", "actioncenter"}, {"Troubleshoot common problems", "troubleshooting"}}, {{"Action Center", "own:actioncenter"}}, {}, "security status problems messages maintenance", {{"Lin09 Update", "update"}, {"Firewall", "firewall"}}},
            {"firewall", "Firewall", "preferences-security-firewall", "Blocks connections from outside that you did not allow", {"security"}, {{"Check firewall status", "firewall"}, {"Allow a program through the firewall", "firewall/1"}, {"Turn the firewall on or off", "firewall/2"}}, {{"Firewall", "own:firewall"}, {"Allowed Programs", "own:firewallprograms"}, {"Customize Settings", "own:firewallsettings"}, {"Restore Defaults", "own:firewalldefaults"}}, {}, "network ports security block allow firewalld", {{"Action Center", "actioncenter"}, {"Network and Sharing Center", "network"}}},
            {"system", "System", "lin09-system", "Name, processor, memory and version of this computer", {"security"}, {{"View amount of RAM and processor speed", "system"}, {"Allow remote access", "remote"}, {"See the name of this computer", "system"}, {"Device Manager", "devicemanager"}}, {{"System", "own:system"}}, {}, "about version kernel ram memory processor cpu rename computer name", {{"Action Center", "actioncenter"}, {"Lin09 Update", "update"}, {"Performance Information", "run:lin09-resourcemonitor"}}},
            {"update", "Lin09 Update", "lin09-update", "Checks for and installs updates", {"security"}, {{"Turn automatic updating on or off", "update/1"}, {"Check for updates", "update"}, {"View installed updates", "update/2"}, {"Choose download sources", "update/3"}}, {{"Lin09 Update", "own:update"}, {"Change settings", "own:updatesettings"}, {"View update history", "own:updatehistory"}, {"Download sources", "own:updatesources"}}, {}, "windows update upgrade patches security fixes automatic repository repositories server mirror source sources flathub rpm fusion nvidia driver steam chrome", {{"Installed Updates", "update/2"}}},
            {"power", "Power Options", "lin09-power", "Saves energy or gives the best performance", {"security", "hardware"}, {{"Change power-saving settings", "power"}, {"Change battery settings", "power"}, {"Require a password when the computer wakes", "power/2"}, {"Change what the power buttons do", "power/2"}, {"Change when the computer sleeps", "power/1"}, {"Adjust screen brightness", "power"}}, {{"Power Options", "own:power"}, {"Edit Plan Settings", "own:powerplan"}, {"System Settings", "own:powerbuttons"}}, {}, "battery sleep hibernate brightness lid energy performance", {{"Personalization", "personalization"}, {"Mobility Center", "mobility"}, {"User Accounts", "users"}}},
            {"remote", "Remote Desktop", "org.lin09.remotedesktop", "Lets you use this computer from another one", {"security"}, {{"Allow remote access to this computer", "remote"}, {"Connect to another computer", "run:lin09-remotedesktop"}}, {}, "lin09-properties system 3", "rdp vnc krdp control from other computer"},
            {"privacy", "Privacy", "preferences-security", "Which files are remembered, and what is sent to KDE", {"security"}, {{"Clear the list of recent files", "privacy"}, {"Choose what is sent to KDE", "privacy/1"}}, {}, "lin09-properties privacy", "history telemetry recent usage"},
            {"tools", "Administrative Tools", "lin09-tools", "Programs for looking after the computer", {"security"}, {{"Free up disk space", "run:lin09-cleanup"}, {"Create and format hard disk partitions", "run:lin09-disks"}, {"View event logs", "run:lin09-events"}, {"View local services", "run:lin09-taskmanager --services"}, {"Choose which programs start with Lin09", "startup"}}, {{"Administrative Tools", "own:tools"}}, {}, "disk management event viewer services partitions journal log"},
            {"troubleshooting", "Troubleshooting", "lin09-troubleshoot", "Finds and fixes problems", {"security"}, {{"Find and fix problems", "troubleshooting"}, {"Fix problems with sound", "run:lin09-troubleshoot sound"}, {"Fix problems with the Internet", "run:lin09-troubleshoot internet"}, {"Fix problems with updates", "run:lin09-troubleshoot update"}, {"Fix problems with a printer", "run:lin09-troubleshoot printer"}, {"Fix problems with Bluetooth", "run:lin09-troubleshoot bluetooth"}, {"Find out why the computer is slow", "run:lin09-troubleshoot performance"}, {"View troubleshooting history", "troubleshooting/2"}}, {{"Troubleshooting", "own:troubleshooting"}, {"All Categories", "own:troubleshooters"}, {"History", "own:troubleshootinghistory"}}, {}, "repair fix problem help sound network desktop restart printer slow battery", {{"Action Center", "actioncenter"}, {"Help and Support", "run:lin09-help index"}}},
            {"info", "System Information", "lin09-systeminfo", "Details of all parts of this computer", {"security", "hardware"}, {{"See details of the hardware", "info"}, {"Check the health of the drives", "run:lin09-systeminfo storage"}}, {}, "lin09-systeminfo", "msinfo hardware specifications driver graphics card"},
            // ---- Network and Internet
            {"network", "Network and Sharing Center", "lin09-netcenter", "Shows your networks and what they are connected to", {"network"}, {{"View network status and tasks", "network"}, {"Connect to a network", "run:lin09-connect join"}, {"View network computers and devices", "run:lin09-explorer network:/"}, {"Share folders", "network"}}, {{"Network and Sharing Center", "own:network"}}, {}, "ethernet wifi internet connection ip address sharing", {{"Firewall", "firewall"}, {"Internet Options", "internet"}}},
            {"connections", "Network Connections", "lin09-connections", "Wi-Fi, cable, mobile broadband and VPN", {"network"}, {{"View network connections", "connections"}, {"Manage wireless networks", "connections/1"}, {"Set up a virtual private network (VPN) connection", "run:lin09-connect vpn"}, {"Share your connection", "run:lin09-connect hotspot"}}, {{"Network Connections", "own:connections"}, {"Manage Wireless Networks", "own:wireless"}}, {}, "wireless wlan wifi adapter dns ip password lte sim hotspot", {{"Network and Sharing Center", "network"}}},
            {"internet", "Internet Options", "lin09-internet", "Proxy server, connections and programs for the Internet", {"network"}, {{"Configure proxy server", "internet"}, {"Connect to the Internet", "run:lin09-connect"}, {"Manage browser and e-mail programs", "internet/1"}}, {}, "lin09-properties internet", "browser proxy http mail"},
            // ---- Hardware and Sound
            {"devices", "Devices and Printers", "lin09-devices", "Everything that is connected to this computer", {"hardware"}, {{"Add a device", "bluetooth"}, {"Add a printer", "printers"}, {"Mouse", "mouse"}, {"Device Manager", "devicemanager"}}, {{"Devices and Printers", "own:devices"}}, {}, "usb hardware connected scanner fax webcam", {{"Device Manager", "devicemanager"}, {"Bluetooth", "bluetooth"}}},
            {"printers", "Printers", "printer", "Adds and manages printers", {"hardware"}, {{"Add a printer", "printers"}, {"Scan a document", "run:lin09-scan"}}, {{"Printers", "kcm_printer_manager"}}, {}, "cups print queue scanner", {{"Devices and Printers", "devices"}}},
            {"bluetooth", "Bluetooth", "lin09-bluetooth", "Connects headphones, mice, phones and more", {"hardware"}, {{"Add a Bluetooth device", "bluetooth"}, {"Send a file by Bluetooth", "run:bluedevil-sendfile"}}, {{"Bluetooth devices", "kcm_bluetooth"}}, {}, "wireless headset headphones pair phone", {{"Devices and Printers", "devices"}, {"Sound", "sound"}}},
            {"autoplay", "AutoPlay", "lin09-autoplay", "What happens when you insert a drive, a camera or a CD", {"hardware", "programs"}, {{"Change default settings for media or devices", "autoplay"}, {"Play CDs or other media automatically", "autoplay"}}, {{"AutoPlay", "own:autoplay"}}, {}, "usb stick cd dvd insert mount media phone camera"},
            {"sound", "Sound", "preferences-desktop-sound", "Speakers, microphones and the sounds of programs", {"hardware"}, {{"Adjust system volume", "run:lin09-mixer"}, {"Change system sounds", "sound/2"}, {"Manage audio devices", "sound"}}, {}, "lin09-properties sound", "volume speaker microphone audio headphones playback recording mute event sounds scheme"},
            {"display", "Display", "video-display", "Resolution, size of text, several screens, night light", {"hardware", "appearance"}, {{"Make text and other items larger or smaller", "display"}, {"Adjust screen resolution", "display/1"}, {"Connect to an external display", "display/1"}, {"Turn on the night light", "display/2"}}, {{"Display", "own:display"}, {"Screen Resolution", "own:resolution"}, {"Night Light", "own:nightlight"}}, {}, "monitor screen resolution scale rotate orientation refresh rate hdr projector blue light", {{"Personalization", "personalization"}, {"Devices and Printers", "devices"}, {"Color Management", "color"}}},
            {"color", "Color Management", "preferences-desktop-color", "Color profiles for screens and printers", {"hardware"}, {{"Add a color profile", "color"}}, {{"Color profiles", "kcm_colord"}}, {}, "icc profile calibrate", {{"Display", "display"}}},
            {"mouse", "Mouse", "input-mouse", "Mouse, touchpad and pointers", {"hardware"}, {{"Change mouse settings", "mouse"}, {"Change mouse click settings", "mouse"}, {"Change how the mouse pointer looks", "mouse/1"}, {"Change the speed of the pointer", "mouse/2"}, {"Touchpad settings", "mouse/4"}}, {}, "lin09-properties mouse", "cursor click double wheel scroll touchpad trackpad pointer speed left-handed natural scrolling tap"},
            {"keyboard", "Keyboard", "input-keyboard", "How fast keys repeat, the blinking cursor and Num Lock", {"hardware"}, {{"Change how quickly keys repeat", "keyboard"}, {"Change cursor blink rate", "keyboard"}, {"Check keyboard status", "keyboard/1"}, {"Change keyboards or other input methods", "region/1"}}, {}, "lin09-properties keyboard", "repeat rate delay numlock cursor blink keys"},
            {"pen", "Pen and Touch", "lin09-pen", "Pens, tablets and touch screens", {"hardware"}, {{"Change pen settings", "pen"}, {"Turn touch on or off", "pen/1"}, {"Set what swipes do", "pen/2"}}, {{"Pen and tablet", "kcm_tablet"}, {"Touch screen", "kcm_touchscreen"}, {"Swipes from the edges", "kcm_kwintouchscreen"}}, {}, "stylus wacom tablet touchscreen finger gesture", {{"Mobility Center", "mobility"}, {"Keyboard", "keyboard"}}},
            {"game", "Game Controllers", "input-gaming", "Tests gamepads and joysticks", {"hardware"}, {{"Set up USB game controllers", "game"}}, {{"Game controllers", "kcm_gamecontroller"}}, {}, "joystick gamepad xbox playstation"},
            {"mobility", "Mobility Center", "lin09-mobility", "Brightness, volume, battery and more in one window", {"hardware"}, {{"Adjust commonly used mobility settings", "mobility"}, {"Adjust settings before giving a presentation", "mobility"}}, {}, "lin09-mobilitycenter", "laptop brightness battery rotate presentation"},
            {"drivers", "Device Drivers", "lin09-chip", "Other drivers for graphics cards and Wi-Fi, in several versions", {"hardware"}, {{"Choose another driver for a device", "drivers"}, {"Install the driver of NVIDIA", "drivers"}}, {{"Device Drivers", "own:drivers"}}, {}, "nvidia geforce rtx gtx graphics card video driver nouveau broadcom wifi wireless additional proprietary closed source rpm fusion negativo17 secure boot mok akmod version"},
            {"devicemanager", "Device Manager", "lin09-devicemanager", "All devices of this computer with their drivers", {"hardware", "security"}, {{"View hardware and devices", "devicemanager"}}, {{"Device Manager", "own:devicemanager"}}, {}, "driver hardware pci usb module", {{"System", "system"}, {"System Information", "info"}}},
            // ---- Programs
            {"programs", "Programs and Features", "org.lin09.programs", "Removes programs", {"programs"}, {{"Uninstall a program", "programs"}, {"View installed updates", "update/2"}, {"Turn Lin09 features on or off", "features"}}, {{"Programs and Features", "own:programs"}}, {}, "uninstall remove software application package flatpak", {{"Default Programs", "defaults"}, {"Get Programs", "getprograms"}}},
            {"features", "Lin09 Features", "lin09-features", "Parts of Lin09 that can be turned on and off", {"programs"}, {{"Turn Lin09 features on or off", "features"}}, {{"Lin09 Features", "own:features"}}, {}, "services components enable disable ssh samba wine", {{"Programs and Features", "programs"}}},
            {"windowsprograms", "Windows Programs", "lin09-windowsprograms", "Runs programs that were made for Windows", {"programs"}, {{"Run programs made for Windows", "windowsprograms"}, {"Uninstall a Windows program", "programs"}}, {{"Windows Programs", "own:windowsprograms"}}, {}, "wine exe msi compatibility registry regedit winecfg drive c", {{"Programs and Features", "programs"}, {"Lin09 Features", "features"}}},
            {"getprograms", "Get Programs", "org.lin09.getprograms", "Finds and installs programs", {"programs"}, {{"Find and install programs", "getprograms"}}, {}, "lin09-getprograms", "store install software flathub discover download"},
            {"defaults", "Default Programs", "lin09-defaults", "Which program opens which file", {"programs"}, {{"Set your default programs", "defaults/1"}, {"Make a file type always open in a specific program", "defaults/2"}, {"Change default settings for media or devices", "autoplay"}}, {{"Default Programs", "own:defaults"}, {"Set Default Programs", "own:defaultprograms"}, {"Set Associations", "own:filetypes"}, {"Set Program Associations", "own:defaultsof"}}, {}, "browser mail player open with association extension mime", {{"AutoPlay", "autoplay"}, {"Programs and Features", "programs"}}},
            {"startup", "System Configuration", "lin09-tools", "Programs that start when you sign in, and useful tools", {"programs", "security"}, {{"Choose which programs start with Lin09", "startup"}, {"Open the same programs after a restart", "startup/1"}}, {}, "lin09-properties startup", "autostart startup programs login session restore msconfig"},
            {"gadgets", "Desktop Gadgets", "lin09-gadgets", "Small programs on the desktop: clock, weather and more", {"programs", "appearance"}, {{"Add gadgets to the desktop", "gadgets"}, {"Uninstall a gadget", "gadgets"}, {"Restore desktop gadgets installed with Lin09", "run:lin09-gadgets --restore"}}, {}, "lin09-gadgets", "widgets clock weather calendar currency feeds rss puzzle slide show plasmoid"},
            // ---- User Accounts
            {"users", "User Accounts", "lin09-cat-users", "Your picture, name and password, and other people's accounts", {"users"}, {{"Change your account picture", "users/6"}, {"Add or remove user accounts", "users/1"}, {"Change your password", "users/4"}, {"Change User Account Control settings", "users/10"}},
             {{"Your account", "own:users"}, {"Manage Accounts", "own:accounts"}, {"Change an Account", "own:account"}, {"Create New Account", "own:newaccount"}, {"Change Password", "own:accountpassword"}, {"Remove Password", "own:accountnopassword"}, {"Change Picture", "own:accountpicture"},
              {"Change Account Name", "own:accountname"}, {"Change Account Type", "own:accounttype"}, {"Delete Account", "own:deleteaccount"}, {"User Account Control Settings", "own:accountcontrol"}},
             {}, "password picture avatar administrator family login name uac", {{"Credential Manager", "credentials"}, {"Sign-in Screen", "signin"}}},
            {"credentials", "Credential Manager", "kwalletmanager", "Passwords that programs have saved", {"users"}, {{"Manage saved passwords", "credentials"}, {"Turn the password vault on or off", "credentials/1"}}, {{"Credential Manager", "own:credentials"}, {"Vault Options", "own:credentialsoptions"}}, {}, "wallet kwallet vault passwords keys secrets logon wifi password", {{"User Accounts", "users"}}},
            {"signin", "Sign-in Screen", "lin09-signin", "The screen where you enter your password", {"users"}, {{"Sign in automatically", "signin"}, {"Change the picture behind the sign-in screen", "signin"}}, {{"Sign-in Screen", "own:signin"}}, {}, "login autologin logon greeter", {{"Screen Lock", "lock"}, {"User Accounts", "users"}}},
            // ---- Appearance and Personalization
            {"personalization", "Personalization", "lin09-cat-appearance", "Themes, background, colors and sounds", {"appearance"}, {{"Change the theme", "personalization"}, {"Change desktop background", "background"}, {"Change window glass colors", "windowcolor"}, {"Change sound effects", "sound/2"}, {"Change screen lock", "lock"}}, {{"Personalization", "own:personalization"}}, {}, "theme aero look style picture", {{"Display", "display"}, {"Taskbar and Start Menu", "taskbar"}, {"Ease of Access Center", "access"}}},
            {"windowcolor", "Window Color", "lin09-windowcolor", "The color of the glass", {"appearance"}, {{"Change window glass colors", "windowcolor"}, {"Turn transparent glass on or off", "windowcolor"}}, {{"Window Color", "own:windowcolor"}}, {}, "aero glass transparency color intensity", {{"Personalization", "personalization"}}},
            {"background", "Desktop Background", "lin09-background", "The picture on the desktop", {"appearance"}, {{"Change desktop background", "background"}, {"Show a slide show", "background"}}, {{"Desktop Background", "own:background"}}, {}, "wallpaper picture photo slideshow", {{"Personalization", "personalization"}}},
            {"lock", "Screen Lock", "lin09-lock", "When the screen locks, and how it looks", {"appearance", "security"}, {{"Change screen lock", "lock"}, {"Set when the screen locks", "lock"}}, {}, "lin09-properties lock", "screen saver password sleep idle"},
            {"taskbar", "Taskbar and Start Menu", "lin09-taskbar", "How the taskbar, the Start menu and the clock behave", {"appearance"}, {{"Customize the taskbar", "taskbar"}, {"Customize the Start menu", "taskbar"}, {"Choose which icons appear near the clock", "trayicons"}}, {{"Taskbar and Start Menu", "own:taskbar"}}, {}, "panel tray notification area icons balloon clock start button", {{"Personalization", "personalization"}}},
            {"trayicons", "Notification Area Icons", "lin09-trayicons", "Which icons are beside the clock", {"appearance"}, {{"Select which icons and notifications appear on the taskbar", "trayicons"}, {"Turn system icons on or off", "trayicons/1"}}, {{"Notification Area Icons", "own:trayicons"}, {"System icons", "own:systemicons"}}, {}, "tray hidden show hide volume network battery bluetooth language clock", {{"Taskbar and Start Menu", "taskbar"}}},
            {"notifications", "Notifications", "preferences-desktop-notification-bell", "Messages near the clock", {"appearance"}, {{"Choose which programs show messages", "notifications"}, {"Turn on \"Do not disturb\"", "notifications"}}, {{"Notifications", "own:notifications"}}, {}, "popup balloon do not disturb badge", {{"Notification Area Icons", "trayicons"}}},
            {"fonts", "Fonts", "lin09-fonts", "Installed fonts and the fonts of windows", {"appearance"}, {{"Preview, delete, or show and hide fonts", "fonts"}, {"Change font settings", "fonts/1"}, {"Install a font", "fonts"}}, {{"Fonts", "own:fonts"}, {"Font settings", "own:fontsettings"}, {"Font family", "own:fontfamily"}}, {}, "typeface text size antialiasing cleartype", {{"Personalization", "personalization"}, {"Region and Language", "region"}}},
            {"folders", "Folder Options", "lin09-folderoptions", "How files and folders are shown", {"appearance"}, {{"Specify single- or double-click to open", "folders"}, {"Show hidden files and folders", "folders/1"}, {"Change where your folders are", "run:lin09-properties folders"}, {"Change how much space deleted files can take", "run:lin09-properties recyclebin"}}, {}, "lin09-explorer --options", "explorer hidden files extensions click recycle bin size documents folder location"},
            {"indexing", "Indexing Options", "lin09-search", "How Lin09 finds files", {"security"}, {{"Change how Lin09 searches", "indexing"}}, {}, "lin09-properties indexing", "search baloo find index"},
            {"effects", "Performance Options", "preferences-desktop-effects", "Animations, glass and virtual memory", {"security"}, {{"Adjust the appearance and performance of Lin09", "effects"}, {"Change the size of virtual memory", "effects/1"}}, {}, "lin09-properties performance", "animation blur performance shake visual effects swap paging"},
            {"more", "More Settings", "lin09-features", "Windows and desktops, shortcuts, and all parts of the look", {"appearance"}, {{"Change how windows behave", "kcm:kcm_kwinoptions"}, {"Change Alt+Tab", "kcm:kcm_kwintabbox"}, {"Use several desktops", "kcm:kcm_kwin_virtualdesktops"}, {"Change keyboard shortcuts", "kcm:kcm_keys"}, {"Change icons and window frames", "more"}, {"Choose what programs from Flathub may use", "kcm:kcm_app-permissions"}, {"Add an online account", "kcm:kcm_kaccounts"}},
             {{"More Settings", "own:more"}, {"How windows behave", "kcm_kwinoptions"}, {"Alt+Tab", "kcm_kwintabbox"}, {"Screen edges and snapping", "kcm_kwinscreenedges"}, {"Virtual desktops", "kcm_kwin_virtualdesktops"}, {"Rules for certain windows", "kcm_kwinrules"}, {"Activities", "kcm_activities"}, {"Clicks and tips", "kcm_workspace"},
              {"Effects of windows", "kcm_kwin_effects"}, {"Scripts for windows", "kcm_kwin_scripts"}, {"Whole look", "kcm_lookandfeel"}, {"Colors", "kcm_colors"}, {"Buttons and controls", "kcm_style"}, {"Taskbar and gadgets", "kcm_desktoptheme"}, {"Window frames", "kcm_kwindecoration"}, {"Icons", "kcm_icons"}, {"Start screen", "kcm_splashscreen"},
              {"Quick settings of KDE", "kcm_landingpage"}, {"Keyboard shortcuts", "kcm_keys"}, {"On-screen keyboard", "kcm_virtualkeyboard"}, {"Look of the on-screen keyboard", "kcm_plasmakeyboard"}, {"Actions for devices", "kcm_solid_actions"}, {"Open drives automatically", "kcm_device_automounter"}, {"Audio CDs", "kcm_audiocd"},
              {"Names of songs on CDs", "kcm_cddb"}, {"Cameras", "kcm_kamera"}, {"Thunderbolt devices", "kcm_bolt"}, {"Permissions of programs from Flathub", "kcm_app-permissions"}, {"Older programs (X11)", "kcm_kwinxwayland"}, {"Online accounts", "kcm_kaccounts"}, {"Background services", "kcm_kded"}, {"Debug messages", "kcm_debugsettings"}, {"Drawing of the desktop", "kcm_qtquicksettings"}},
             {}, "snap aero focus titlebar switcher flip virtual desktop rules theme dark mode color scheme icon style splash decoration shortcuts keys google nextcloud flatpak sandbox permissions thunderbolt usb4", {{"Personalization", "personalization"}, {"Performance Options", "effects"}}},
            // ---- Clock, Language, and Region
            {"datetime", "Date and Time", "lin09-datetime", "Sets the clock and the time zone", {"region"}, {{"Set the time and date", "datetime"}, {"Change the time zone", "datetime"}, {"Add clocks for different time zones", "datetime/1"}, {"Synchronize with an Internet time server", "datetime/2"}, {"Add the Clock gadget to the desktop", "gadgets"}}, {}, "lin09-properties datetime", "clock timezone internet time ntp"},
            {"region", "Region and Language", "lin09-cat-region", "Language, keyboards, formats of dates and numbers, spelling", {"region"}, {{"Install or uninstall display languages", "region/1"}, {"Change display language", "region/1"}, {"Change the date, time, or number format", "region"}, {"Change keyboards or other input methods", "region/1"}, {"Check spelling as you type", "region/2"}}, {}, "lin09-properties region", "language locale currency format hungarian translation dictionary keyboard layout spelling"},
            // ---- Ease of Access
            {"access", "Ease of Access Center", "lin09-cat-access", "Makes the computer easier to see, hear and use", {"access"}, {{"Make the computer easier to use", "access"}, {"Optimize visual display", "access/1"}, {"Replace sounds with visual cues", "access/5"}, {"Change how your mouse works", "access/3"}, {"Change how your keyboard works", "access/4"}},
             {{"Ease of Access Center", "own:access"}, {"Make the computer easier to see", "own:accessseeing"}, {"Use the computer without a display", "own:accessblind"}, {"Make the mouse easier to use", "own:accessmouse"}, {"Make the keyboard easier to use", "own:accesskeyboard"},
              {"Use text or visual alternatives for sounds", "own:accesssounds"}, {"Make it easier to focus on tasks", "own:accessfocus"}},
             {}, "accessibility magnifier narrator screen reader contrast sticky keys filter toggle blind deaf", {{"Keyboard", "keyboard"}, {"Mouse", "mouse"}, {"Fonts", "fonts/1"}}},
            {"started", "Getting Started", "org.lin09.welcome", "What is new and first steps", {}, {{"Learn about Lin09", "started"}, {"See where the things of Windows are", "run:lin09-help windows"}}, {{"Getting Started", "own:started"}}, {}, "welcome center tour help introduction new first steps", {}},
        };
        // modules that we don't know, for example from programs that were installed later
        auto known = replaced().keys();
        for (const auto &i : std::as_const(l))
            for (const auto &t : i.tabs)
                known << t.module;
        auto more = std::find_if(l.begin(), l.end(), [](const Item &i) { return i.id == "more"; });
        for (const auto &m : allModules())
            if (!known.contains(m)) {
                more->tabs << Tab{module(m).name(), m};
                more->keywords += " " + module(m).name();
            }
        return l;
    }();
    return list;
}

const Item *item(const QString &id)
{
    for (const auto &i : items())
        if (i.id == id)
            return &i;
    return nullptr;
}
const Category *category(const QString &id)
{
    for (const auto &c : categories())
        if (c.id == id)
            return &c;
    return nullptr;
}
const Item *itemOf(const QString &module, int *tab)
{
    for (const auto &i : items())
        for (int t = 0; t < i.tabs.size(); ++t)
            if (i.tabs[t].module == module) {
                if (tab)
                    *tab = t;
                return &i;
            }
    return nullptr;
}

bool available(const Item &i)
{
    if (!i.run.isEmpty())
        return i.run.startsWith("own:") || !QStandardPaths::findExecutable(i.run.section(' ', 0, 0)).isEmpty();
    for (const auto &t : i.tabs)
        if (t.module.startsWith("own:") || module(t.module).isValid())
            return true;
    return false;
}

QList<Hit> search(const QString &text)
{
    const auto words = text.toLower().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    QList<Hit> hits;
    if (words.isEmpty())
        return hits;
    const auto fits = [](const QString &t, const QString &w) { // the beginning of a word
        int at = -1;
        while ((at = t.indexOf(w, at + 1, Qt::CaseInsensitive)) >= 0)
            if (at == 0 || !t[at - 1].isLetterOrNumber())
                return true;
        return false;
    };
    for (const auto &i : items()) {
        if (!available(i))
            continue;
        QString modules;
        for (const auto &t : i.tabs) {
            const auto m = module(t.module);
            modules += " " + t.text + " " + m.name() + " " + m.description();
            for (const auto &k : m.rawData()["X-KDE-Keywords"].toArray())
                modules += " " + k.toString();
            modules += " " + m.rawData()["X-KDE-Keywords"].toString();
        }
        Hit h{&i, {}, 0};
        bool all = true;
        for (const auto &w : words) {
            int s = fits(i.name, w) ? 10 : fits(i.keywords, w) ? 5 : 0;
            for (const auto &t : i.tasks)
                if (fits(t.text, w))
                    s = qMax(s, 6);
            if (!s && w.size() > 2 && (fits(i.about, w) || fits(modules, w)))
                s = 2;
            all &= s > 0;
            h.score += s;
        }
        if (!all)
            continue;
        for (const auto &t : i.tasks)
            if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return fits(t.text, w); }))
                h.tasks << t;
        // pages whose own name fits
        for (int n = 0; n < i.tabs.size() && h.tasks.size() < 6; ++n) {
            const auto m = module(i.tabs[n].module);
            const auto t = i.tabs[n].text + " " + m.name();
            if (i.tabs.size() > 1 && std::any_of(words.begin(), words.end(), [&](const QString &w) { return fits(t, w); }))
                h.tasks << Task{i.tabs[n].text, i.id + "/" + QString::number(n)};
        }
        if (h.tasks.isEmpty())
            h.tasks = i.tasks;
        hits << h;
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.score > b.score; });
    return hits;
}
}
