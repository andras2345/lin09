// SPDX-License-Identifier: GPL-2.0-or-later
// The sign that a program puts beside the clock. What it does is told to the program, as KDE's system tray does.
import QtQuick
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.lin09.aero

Cell {
    id: sign
    required property var model
    required property int index
    property var source                 // the model that the row is in
    readonly property bool program: model.itemType === "StatusNotifier"
    readonly property string about: program ? model.ToolTipTitle || model.Title || "" : model.name ?? ""

    readonly property var picture: {
        if (!program)
            return model.icon ?? "";
        if (model.status === PlasmaCore.Types.NeedsAttentionStatus && (model.AttentionIcon || model.AttentionIconName))
            return model.AttentionIcon || model.AttentionIconName;
        return model.Icon || model.IconName || "";
    }
    icon: dark ? Shell.onLight(picture, ink) : picture
    tip: about
    detail: program ? model.ToolTipSubTitle ?? "" : model.message ?? ""

    function row() {
        let at = source.index(index, 0);
        while (at.model.hasOwnProperty("mapToSource") && at.valid)
            at = at.model.mapToSource(at);
        return at;
    }
    onPicked: {
        const at = Plasmoid.popupPosition(sign, width / 2, height / 2);
        if (!program)
            row().model.openBackgroundApp(row());
        else if (model.ItemIsMenu)
            Plasmoid.openContextMenu(model.DataEngineSource, at, sign);
        else
            Plasmoid.activate(model.DataEngineSource, at, sign);
    }
    onMenuAt: (x, y) => {
        if (program)
            Plasmoid.openContextMenu(model.DataEngineSource, Plasmoid.popupPosition(sign, x, y), sign);
        else
            Shell.menu(sign, x, y, [{ text: "Quit " + about, key: "quit" }], key => { if (key) row().model.stopBackgroundApp(row()); });
    }
    onMiddle: if (program) Plasmoid.secondaryActivate(model.DataEngineSource, Plasmoid.popupPosition(sign, width / 2, height / 2))
    onWheel: steps => { if (program) Plasmoid.scroll(model.DataEngineSource, steps * 120, "vertical"); }
}
