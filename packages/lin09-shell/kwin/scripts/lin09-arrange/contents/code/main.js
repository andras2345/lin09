// SPDX-License-Identifier: GPL-2.0-or-later
// "Cascade windows", "Show windows stacked" and "Show windows side by side" from the menu of the taskbar.
"use strict";

// the windows that can be seen on this screen, the lowest first
function windows() {
    const here = workspace.activeScreen;
    return workspace.stackingOrder.filter(w => w.normalWindow && !w.minimized && w.output === here && w.moveable
        && (w.onAllDesktops || w.desktops.includes(workspace.currentDesktop)));
}

function put(w, x, y, width, height) {
    if (w.fullScreen)
        return;
    w.setMaximize(false, false);
    if (w.resizeable)
        w.frameGeometry = { x: Math.round(x), y: Math.round(y), width: Math.round(width), height: Math.round(height) };
    else
        w.frameGeometry = { x: Math.round(x), y: Math.round(y), width: w.frameGeometry.width, height: w.frameGeometry.height };
}

function area(l) { return workspace.clientArea(KWin.MaximizeArea, l[0]); }

function cascade() {
    const l = windows();
    if (!l.length)
        return;
    const a = area(l), step = 30, w = a.width * .62, h = a.height * .66;
    const rows = Math.max(1, Math.floor((a.height - h) / step) + 1);
    l.forEach((x, i) => put(x, a.x + (i % rows + Math.floor(i / rows)) * step, a.y + (i % rows) * step, w, h));
}

// @p across: in columns; else in rows. More than three windows get a grid.
function tile(across) {
    const l = windows().reverse(); // the active one comes first
    const n = l.length;
    if (!n)
        return;
    const a = area(l), lanes = Math.max(1, Math.floor(Math.sqrt(n)));
    let i = 0;
    for (let lane = 0; lane < lanes; lane++) {
        const count = Math.floor(n / lanes) + (lane >= lanes - n % lanes ? 1 : 0);
        for (let k = 0; k < count; k++, i++) {
            if (across)
                put(l[i], a.x + k * a.width / count, a.y + lane * a.height / lanes, a.width / count, a.height / lanes);
            else
                put(l[i], a.x + lane * a.width / lanes, a.y + k * a.height / count, a.width / lanes, a.height / count);
        }
    }
}

registerShortcut("lin09-cascade", "Cascade Windows", "", cascade);
registerShortcut("lin09-stacked", "Show Windows Stacked", "", () => tile(false));
registerShortcut("lin09-side", "Show Windows Side by Side", "", () => tile(true));

// The Run window opens above the Start button
workspace.windowAdded.connect(w => {
    if (String(w.resourceClass) !== "org.lin09.explorer" || w.caption !== "Run")
        return;
    const a = workspace.clientArea(KWin.PlacementArea, w), f = w.frameGeometry;
    w.frameGeometry = { x: a.x + 10, y: a.y + a.height - f.height - 10, width: f.width, height: f.height };
});
