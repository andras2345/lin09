# SPDX-License-Identifier: GPL-2.0-or-later
"""Which drawing stands for which icon name. "folder: drawing: names" """
NAMES = """
places  folder              folder inode-directory folder-yellow folder-grey folder-blue folder-black folder-brown folder-cyan folder-green folder-magenta folder-orange folder-red folder-violet folder-new-parent folder-development folder-text folder-build folder-script folder-print folder-templates folder-temp
places  folder-open         folder-open folder-drag-accept
places  folder-documents    folder-documents folder-document folder-txt
places  folder-pictures     folder-pictures folder-image folder-images
places  folder-music        folder-music folder-sound
places  folder-videos       folder-videos folder-video
places  folder-download     folder-download folder-downloads
places  folder-remote       folder-remote folder-network folder-cloud folder-html folder-bookmark-remote
places  folder-favorites    folder-favorites folder-bookmark folder-bookmarks folder-important
places  folder-recent       folder-recent document-open-recent folder-temporary
places  folder-public       folder-publicshare folder-public folder-shared
places  folder-games        folder-games
places  folder-zip          folder-tar
places  library             folder-library
places  user-home           user-home folder-home folder_home go-home-large
places  user-desktop        user-desktop desktop
places  user-trash          user-trash trash-empty
places  user-trash-full     user-trash-full
places  network             lin09-network network-workgroup folder-network-workgroup network network-server folder-remote-smb applications-internet
places  bookmarks           bookmarks favorites
places  leaves              start-here-lin09 distributor-logo-lin09 start-here start-here-kde start-here-kde-plasma distributor-logo lin09-logo lin09-logo-icon fedora-logo-icon kde plasma plasmashell
devices computer            computer video-television
devices laptop              computer-laptop laptop
devices tablet              tablet computer-tablet
devices drive               drive-harddisk drive-harddisk-ieee1394 drive-harddisk-usb drive-harddisk-solidstate
devices drive-system        drive-harddisk-root drive-harddisk-system
devices drive-plain         drive-removable-media drive-removable-media-usb drive-multidisk
devices usb-stick           drive-removable-media-usb-pendrive media-flash
devices sd-card             media-flash-sd-mmc media-flash-memory-stick media-flash-smart-media
devices disc                media-optical media-optical-data media-optical-dvd media-optical-audio media-optical-recordable media-optical-blu-ray media-optical-video media-optical-mixed-cd
devices drive-optical       drive-optical drive-optical-recordable
devices scanner             scanner
devices printer             printer printer-laser printer-network preferences-devices-printer
devices keyboard            input-keyboard preferences-desktop-keyboard
devices mouse               input-mouse preferences-desktop-mouse input-touchpad preferences-desktop-touchpad
devices camera              camera-photo camera
devices webcam              camera-web camera-video
devices headphones          audio-headphones audio-headset
devices speaker             org.lin09.mixer audio-card preferences-desktop-sound multimedia-volume-control
devices mic                 audio-input-microphone audio-input-line
devices phone               phone smartphone multimedia-player
devices display             video-display monitor preferences-desktop-display video-display-large
devices battery             battery-large
devices battery-full        lin09-battery
devices battery-plug        lin09-battery-plugged
devices battery-worn        lin09-battery-worn
devices speaker-box         lin09-speakers audio-speakers
actions look-again          lin09-look-again
devices pointer-speed       lin09-pointer-speed
devices mouse-wheel         lin09-wheel
devices display-dim         lin09-dim
mimetypes file-types        lin09-filetypes
devices gamepad             input-gaming preferences-desktop-gaming
devices router              network-router network-modem network-card
apps    app-explorer        org.lin09.explorer system-file-manager org.kde.dolphin file-manager
apps    app-mediaplayer     org.lin09.mediaplayer multimedia-video-player
apps    app-notepad         org.lin09.notepad accessories-text-editor
apps    app-wordpad         org.lin09.wordpad
apps    app-paint           org.lin09.paint kolourpaint org.kde.kolourpaint
apps    app-calculator      org.lin09.calculator accessories-calculator
apps    app-stickynotes     org.lin09.stickynotes knotes
apps    app-snippingtool    org.lin09.snippingtool accessories-screenshot spectacle org.kde.spectacle
apps    app-controlpanel    org.lin09.controlpanel
apps    app-commandprompt   org.lin09.commandprompt utilities-terminal org.kde.konsole konsole
apps    app-photoviewer     org.lin09.photoviewer
apps    app-taskmanager     org.lin09.taskmanager utilities-system-monitor org.kde.plasma-systemmonitor ksysguard
apps    app-resourcemonitor org.lin09.resourcemonitor
apps    app-mobilitycenter  org.lin09.mobilitycenter
apps    app-solitaire       org.lin09.solitaire
apps    app-freecell        org.lin09.freecell
apps    app-spider          org.lin09.spidersolitaire
apps    app-minesweeper     org.lin09.minesweeper
apps    app-programs        org.lin09.programs system-software-install system-installer applications-other package-manager
apps    app-remotedesktop   org.lin09.remotedesktop krfb krdc preferences-system-network-remote org.kde.krfb
apps    app-soundrecorder   org.lin09.soundrecorder
apps    app-charmap         org.lin09.charmap accessories-character-map character-set
apps    app-magnifier       org.lin09.magnifier
apps    app-store           plasmadiscover org.kde.discover muondiscover
apps    app-getprograms     org.lin09.getprograms
apps    app-cleanup         org.lin09.cleanup
apps    gad-calendar        lin09-gadget-calendar
apps    gad-clock           lin09-gadget-clock
apps    gad-cpumeter        lin09-gadget-cpumeter
apps    gad-currency        lin09-gadget-currency
apps    gad-feeds           lin09-gadget-feeds
apps    gad-puzzle          lin09-gadget-puzzle
apps    gad-slideshow       lin09-gadget-slideshow
apps    gad-weather         lin09-gadget-weather
apps    app-update          system-software-update lin09-update system-upgrade
apps    app-settings        systemsettings preferences-system org.kde.systemsettings preferences-desktop
apps    app-help            org.lin09.help help-browser system-help khelpcenter org.kde.khelpcenter help-about
apps    help-browse         lin09-help-browse help-contents
apps    help-people         lin09-help-people
apps    app-started         org.lin09.welcome
apps    started-new         lin09-started-new
apps    started-transfer    lin09-started-transfer
apps    started-windows     lin09-started-windows
apps    started-text        lin09-started-text
apps    app-setup           org.lin09.setup lin09-setup
apps    setup-nextto        lin09-setup-nextto
apps    setup-custom        lin09-setup-custom
apps    setup-new           lin09-setup-new
apps    setup-extend        lin09-setup-extend
apps    setup-refresh       lin09-setup-refresh
apps    setup-done          lin09-setup-done
apps    setup-repair        lin09-setup-repair
apps    net-work            lin09-network-work
apps    net-public          lin09-network-public
apps    app-welcome         org.lin09.about lin09-about
apps    app-mixer           lin09-mixer kmix
apps    app-screenkeyboard  lin09-screenkeyboard input-keyboard-virtual preferences-desktop-virtualkeyboard
apps    cp-devicemanager    lin09-devicemanager hwinfo org.kde.kinfocenter
apps    disk-chart          org.lin09.disks filelight org.kde.filelight org.kde.partitionmanager partitionmanager
apps    event-log           org.lin09.events org.kde.kjournaldbrowser utilities-log-viewer
apps    scanner             org.lin09.scan org.kde.skanpage
apps    menu-edit           kmenuedit org.kde.kmenuedit
apps    bug                 tools-report-bug org.kde.drkonqi.coredump.gui
apps    cp-safe             kwalletmanager org.kde.kwalletmanager5 kwalletmanager5 kwallet
apps    cp-info             lin09-systeminfo
apps    cp-firewall         preferences-security-firewall
apps    clock               preferences-system-time clock kclock
apps    file-archive        ark org.kde.ark
apps    file-mail           internet-mail
categories app-programs     applications-all package-x-generic-large
categories gamepad          applications-games
categories app-calculator   applications-accessories applications-utilities
categories app-mediaplayer  applications-multimedia
categories app-paint        applications-graphics
categories file-document    applications-office
categories app-settings     applications-system lin09-service
categories file-script      applications-development
categories cp-security      lin09-cat-security preferences-system-security preferences-security
categories cp-network       lin09-cat-network
categories cp-netcenter     lin09-netcenter preferences-system-network-sharing
categories cp-connections   lin09-connections lin09-vpn preferences-system-network-connection network-connect-large
categories cp-system        lin09-system
categories cp-hardware      lin09-cat-hardware preferences-devices-other
categories cp-programs      lin09-cat-programs preferences-desktop-applications
categories cp-users         lin09-cat-users system-users preferences-system-users preferences-desktop-user
categories cp-appearance    lin09-cat-appearance preferences-desktop-theme preferences-desktop-theme-global preferences-desktop-wallpaper preferences-desktop-personalization
categories cp-region        lin09-cat-region preferences-desktop-locale
categories cp-access        lin09-cat-access preferences-desktop-accessibility
categories cp-power         preferences-system-power-management system-power lin09-power
categories cp-devices       lin09-devices
categories cp-backup        lin09-backup kup preferences-system-backup
categories cp-tools         lin09-tools
categories cp-defaults      lin09-defaults preferences-desktop-default-applications
categories cp-folderoptions lin09-folderoptions
categories cp-taskbar       lin09-taskbar
categories cp-tray          lin09-trayicons
categories cp-systemsounds  lin09-systemsounds
categories cp-search        preferences-desktop-search system-search lin09-search baloo
places  folder-search       folder-saved-search folder-search folder-activities
categories cp-recovery      lin09-recovery
categories cp-troubleshoot  lin09-troubleshoot
categories cp-pen           preferences-desktop-tablet input-tablet input-touchscreen lin09-pen
categories cp-bluetooth     preferences-system-bluetooth-large bluetooth-large lin09-bluetooth
categories cp-wifi          lin09-wifi
categories cp-fonts         preferences-desktop-font fonts lin09-fonts org.lin09.fontviewer
categories cp-datetime      lin09-datetime
categories cp-action        lin09-actioncenter
categories cp-autoplay      lin09-autoplay preferences-desktop-removable-media
categories cp-features      lin09-features
categories cp-windowsprograms lin09-windowsprograms
categories cp-permissions   lin09-permissions preferences-desktop-applications-permissions
categories cp-gadgets       lin09-gadgets preferences-desktop-plasma
categories cp-signin        lin09-signin preferences-system-login
categories cp-windowcolor   lin09-windowcolor preferences-desktop-color-window
categories cp-background    lin09-background
categories mob-brightness   lin09-brightness
categories mob-rotate       lin09-rotate-screen
categories mob-second       lin09-second-screen
categories mob-projector    lin09-projector
categories app-mobilitycenter lin09-mobility
categories cp-startup       system-run lin09-startup preferences-system-startup
categories cp-windows       preferences-system-windows preferences-system-windows-actions preferences-system-windows-behavior preferences-desktop-virtual
categories cp-effects       preferences-desktop-effects preferences-desktop-animations
categories cp-other         preferences-other
categories cp-accounts      preferences-online-accounts applications-internet-accounts
categories cp-bell          preferences-desktop-notification-bell preferences-desktop-notification
categories cp-thunderbolt   preferences-desktop-thunderbolt
categories house            lin09-network-home
categories internet         lin09-internet
categories cp-internet      preferences-system-network
categories lan              lin09-lan
categories narrator         lin09-narrator orca
categories chip             lin09-chip cpu
categories sensor           lin09-sensor
categories history          lin09-history
categories cp-color         preferences-desktop-color
mimetypes file              unknown application-octet-stream none text-x-generic-template
mimetypes file-text         text-x-generic text-plain text-x-log text-x-readme text-x-changelog text-markdown text-csv application-x-zerosize
mimetypes file-document     x-office-document application-rtf text-rtf application-msword application-vnd.oasis.opendocument.text application-vnd.openxmlformats-officedocument.wordprocessingml.document application-vnd.openxmlformats-officedocument.wordprocessingml.template application-vnd.oasis.opendocument.text-template
mimetypes file-sheet        x-office-spreadsheet application-vnd.ms-excel application-vnd.oasis.opendocument.spreadsheet application-vnd.openxmlformats-officedocument.spreadsheetml.sheet
mimetypes file-slides       x-office-presentation application-vnd.ms-powerpoint application-vnd.oasis.opendocument.presentation application-vnd.openxmlformats-officedocument.presentationml.presentation
mimetypes file-pdf          application-pdf application-postscript application-epub+zip
mimetypes file-image        image-x-generic image-png image-jpeg image-gif image-bmp image-tiff image-webp image-svg+xml image-svg+xml-compressed image-x-icon image-heif image-avif image-jxl image-x-xcf image-x-krita application-x-krita x-office-drawing
actions media-artist        view-media-artist
actions media-album         view-media-album view-media-album-cover
actions media-genre         view-media-genre
actions media-list          view-media-playlist media-playlist-append
actions media-list-auto     media-playlist-automatic
mimetypes file-audio        audio-x-generic audio-mpeg audio-flac audio-ogg audio-x-wav audio-mp4 audio-x-vorbis+ogg audio-x-opus+ogg audio-aac audio-x-flac+ogg audio-midi audio-x-ms-wma
mimetypes file-video        video-x-generic video-mp4 video-x-matroska video-webm video-mpeg video-quicktime video-x-msvideo video-x-flv video-ogg video-x-ms-wmv video-x-theora+ogg
mimetypes file-archive      application-x-archive application-zip application-x-compressed-tar application-x-tar application-x-7z-compressed application-vnd.rar application-x-rar application-gzip application-x-xz-compressed-tar application-x-bzip-compressed-tar application-x-zstd-compressed-tar application-x-lzma-compressed-tar application-x-bzip application-x-xz application-zstd package-x-generic-archive application-x-gzip application-x-lzma
mimetypes file-html         text-html application-xhtml+xml text-uri-list application-x-mswinurl
mimetypes file-script       text-x-script application-x-shellscript text-x-python text-x-c++src text-x-csrc text-x-chdr text-x-c++hdr text-x-java text-css application-javascript text-javascript application-json text-x-cmake text-x-makefile text-x-qml application-x-perl application-x-php text-xml application-xml text-rust text-x-lua application-x-ruby text-x-patch
mimetypes file-config       text-x-ini application-x-config text-x-systemd-unit application-x-theme
mimetypes file-font         font-x-generic font-ttf font-otf application-x-font-ttf application-x-font-otf application-x-font-type1 font-woff
mimetypes file-disc         application-x-cd-image application-vnd.efi.iso application-x-raw-disk-image application-x-iso9660-appimage application-x-qemu-disk
mimetypes file-package      package-x-generic application-x-rpm application-x-deb application-x-source-rpm application-vnd.flatpak application-vnd.flatpak.ref application-vnd.android.package-archive package
mimetypes file-msi          application-x-msi application-vnd.ms-msi
mimetypes file-exe          application-x-executable lin09-process application-x-ms-dos-executable application-x-msdownload application-x-desktop application-x-sharedlib application-vnd.appimage application-vnd.microsoft.portable-executable application-x-executable-script
mimetypes file-mail         message-rfc822 application-mbox message
mimetypes file-contact      text-vcard text-directory x-office-contact x-office-address-book
mimetypes file-calendar     text-calendar x-office-calendar view-calendar office-calendar
mimetypes file-lib          application-x-sharedlibrary-la application-x-object application-x-java-archive
status  info                dialog-information data-information lin09-event-verbose
status  question            dialog-question data-question
status  warning             dialog-warning data-warning important
status  event-error         lin09-event-error
status  error               dialog-error data-error emblem-error
status  ok                  dialog-positive data-success dialog-ok-large emblem-default dialog-ok
status  shield-ok           security-high
status  shield-warn         security-medium
status  shield-bad          security-low
status  shield              lin09-shield dialog-authentication
status  shield-ask          lin09-shield-question
status  key                 dialog-password preferences-desktop-user-password password-show-large
status  lock                object-locked-large lin09-lock preferences-desktop-screensaver
actions power               system-shutdown
actions restart             system-reboot
actions sleep               system-suspend system-suspend-hibernate
actions logoff              system-log-out
actions lock                system-lock-screen
actions users               system-switch-user
actions plus                lin09-add
status  user                user-identity avatar-default im-user preferences-desktop-user-large
actions act-paste           edit-paste
actions act-copy            edit-copy
actions act-cut             edit-cut
actions act-select          select-rectangular edit-select-all
actions act-lasso           edit-select-lasso
actions act-crop            transform-crop
actions act-resize          transform-scale lin09-resize
actions act-rotate          object-rotate-right
actions act-rotate-left     object-rotate-left
actions act-flip-h          object-flip-horizontal
actions act-flip-v          object-flip-vertical
actions act-bucket          fill-color color-fill
actions act-eraser          draw-eraser
actions act-picker          color-picker
actions act-text            draw-text insert-text
actions act-pencil          draw-freehand document-edit edit-rename
actions act-zoom            page-zoom zoom
actions act-zoom-in         zoom-in
actions act-zoom-out        zoom-out
actions act-zoom-one        zoom-original
actions act-save            document-save
actions act-saveas          document-save-as
actions act-undo            edit-undo
actions act-redo            edit-redo
actions act-delete          edit-delete
actions act-find            lin09-find
actions act-search          edit-find edit-find-symbolic search search-symbolic system-search-symbolic
actions act-replace         edit-find-replace
actions act-picture         insert-image
actions act-new             document-new
actions act-open            document-open document-open-folder
actions act-fullscreen      view-fullscreen
actions act-date            lin09-insert-date
actions act-properties      document-properties
actions printer             document-print
actions file-mail           document-send mail-send mail-message-new
"""
