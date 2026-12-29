// SPDX-License-Identifier: GPL-2.0-or-later
// Clock gadget with eight dials, a name and any time zone
import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.clock
import org.lin09.aero

PlasmoidItem {
    id: root
    readonly property var cfg: Plasmoid.configuration
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    toolTipMainText: Qt.formatDate(clock.dateTime, Qt.locale(), Locale.LongFormat)
    toolTipSubText: Qt.formatTime(clock.dateTime, Qt.locale(), Locale.ShortFormat) + (cfg.name ? " " + cfg.name : cfg.timeZone ? " " + cfg.timeZone.split("/").pop().replace(/_/g, " ") : "")
    Clock { id: clock; trackSeconds: root.visible && root.cfg.seconds; timeZone: root.cfg.timeZone !== "" ? root.cfg.timeZone : undefined }

    fullRepresentation: ClockFace {
        face: root.cfg.face
        name: root.cfg.name
        seconds: root.cfg.seconds
        time: clock.dateTime
        TapHandler { onDoubleTapped: Shell.command("lin09-controlpanel", ["datetime"]) }
    }
}
