// SPDX-License-Identifier: GPL-2.0-or-later
// A program can neither place its own windows nor keep them in front, and it does not know how much room the taskbar
// leaves. So this does it. A sticky note has the title "Sticky Note 12" while it opens.
"use strict";

function call(method, ...args) {
    callDBus("org.lin09.stickynotes", "/Notes", "org.lin09.Notes", method, ...args);
}
/// When one of Lin09's windows changes its own size, for example with "Show details", its upper left corner stays where it
/// is, and it does not grow behind the taskbar or off the screen. KWin alone would keep the middle of the window in its place.
function keepCorner(window, old) {
    const g = window.frameGeometry;
    if (window.move || window.resize || window.maximizeMode || window.fullScreen || window.tile || (g.width === old.width && g.height === old.height))
        return;
    const area = workspace.clientArea(KWin.WorkArea, window), bottom = area.y + area.height, right = area.x + area.width;
    const middle = r => [r.x + r.width / 2, r.y + r.height / 2], [x, y] = middle(g), [oldX, oldY] = middle(old);
    let to = {x: g.x, y: g.y};
    if (Math.abs(x - oldX) <= 1 && Math.abs(y - oldY) <= 1 && old.width > 0 && old.height < area.height) // it was not maximized
        to = {x: old.x, y: old.y};
    if (to.y + g.height > bottom && old.y + old.height <= bottom + 1)
        to.y = Math.max(area.y, bottom - g.height);
    if (to.x + g.width > right && old.x + old.width <= right + 1)
        to.x = Math.max(area.x, right - g.width);
    if (to.x !== g.x || to.y !== g.y)
        window.frameGeometry = {x: to.x, y: to.y, width: g.width, height: g.height};
}

/// No window opens behind the taskbar, and none is larger than the room above it
function fit(window) {
    if (!(window.normalWindow || window.dialog) || !window.moveable || window.move || window.resize || window.maximizeMode || window.fullScreen || window.tile)
        return;
    const g = window.frameGeometry, area = workspace.clientArea(KWin.PlacementArea, window);
    const width = window.resizeable ? Math.min(g.width, area.width) : g.width, height = window.resizeable ? Math.min(g.height, area.height) : g.height;
    const x = Math.max(area.x, Math.min(g.x, area.x + area.width - width)), y = Math.max(area.y, Math.min(g.y, area.y + area.height - height));
    if (x !== g.x || y !== g.y || width !== g.width || height !== g.height)
        window.frameGeometry = {x: x, y: y, width: width, height: height};
}
/// Aero Snap for the height: with its upper edge pulled to the top of the screen, or the lower one to the bottom, a window
/// takes the whole height. When it is made smaller again it gets the height back that it had.
function watchHeight(window) {
    let before = null;
    window.interactiveMoveResizeStarted.connect(() => {
        const g = window.frameGeometry;
        before = window.resize ? {x: g.x, y: g.y, width: g.width, height: g.height} : null;
    });
    window.interactiveMoveResizeFinished.connect(() => {
        if (!before || !window.maximizable || window.maximizeMode)
            return;
        const g = window.frameGeometry, area = workspace.clientArea(KWin.WorkArea, window), y = workspace.cursorPos.y;
        const up = g.y < before.y && y <= area.y + 1, down = g.y + g.height > before.y + before.height && y >= area.y + area.height - 2;
        if (up || down)
            window.setMaximize(true, false, {x: g.x, y: before.y, width: g.width, height: before.height});
        before = null;
    });
}
/// The passwords of network folders are asked for by a program of its own (kiod6), and KWin doesn't know which window waits for
/// the answer. So the question stays in front of all windows, and keeps the keyboard when the waiting window opens after it.
let question = null, asked = 0;
function keepInFront(window) {
    if (window.resourceClass === "org.kde.kiod6" && (window.normalWindow || window.dialog)) {
        window.keepAbove = true;
        question = window;
        asked = Date.now();
    } else if (question && window.normalWindow && Date.now() - asked < 5000)
        workspace.activeWindow = question;
}
workspace.windowRemoved.connect(window => {
    if (window === question)
        question = null;
});
// after signing in, the first windows can be there before the taskbar
const later = new QTimer();
later.interval = 400;
later.singleShot = true;
later.timeout.connect(() => workspace.windowList().forEach(fit));

workspace.windowAdded.connect(window => {
    if (window.dock)
        later.start();
    else
        fit(window);
    if (window.normalWindow)
        watchHeight(window);
    keepInFront(window);
    if (window.resourceClass.startsWith("org.lin09.") && (window.normalWindow || window.dialog))
        window.frameGeometryChanged.connect(old => keepCorner(window, old));
    if (window.resourceClass === "org.lin09.magnifier" && window.caption === "Magnifier") {
        // near the pointer, where it can be seen when only a part of the screen can
        const p = workspace.cursorPos, g = window.frameGeometry, area = workspace.clientArea(KWin.WorkArea, window);
        window.keepAbove = true;
        window.frameGeometry = {
            x: Math.max(area.x, Math.min(Math.round(p.x - g.width / 2), area.x + area.width - g.width)),
            y: Math.max(area.y, Math.min(Math.round(p.y - g.height - 40), area.y + area.height - g.height)),
            width: g.width, height: g.height
        };
        // the magnifying glass that it turns into has no frame
        window.clientGeometryChanged.connect(() => { window.noBorder = window.clientGeometry.width < 100; });
    }
    if (window.resourceClass !== "org.lin09.stickynotes" || !window.caption.startsWith("Sticky Note "))
        return;
    const id = window.caption;
    call("place", id, (known, x, y) => {
        if (!known)
            return;
        // only where a screen is
        const on = workspace.screens.some(s => x + 60 > s.geometry.x && x + 60 < s.geometry.x + s.geometry.width && y + 20 > s.geometry.y && y + 20 < s.geometry.y + s.geometry.height);
        if (on)
            window.frameGeometry = {x: x, y: y, width: window.frameGeometry.width, height: window.frameGeometry.height};
    });
    const tell = () => call("moved", id, Math.round(window.frameGeometry.x), Math.round(window.frameGeometry.y));
    window.interactiveMoveResizeFinished.connect(tell);
});

// ---- the Windows key with the arrows, M and Home
const usual = w => w && w.normalWindow && !w.skipTaskbar && w.minimizable;
let together = []; ///< what M or Home minimized

registerShortcut("Lin09 Window Up", "Maximize Window", "Meta+Up", () => {
    const w = workspace.activeWindow;
    if (w && w.maximizable)
        w.setMaximize(true, true);
});
registerShortcut("Lin09 Window Height", "Give Window the Whole Height", "Meta+Shift+Up", () => {
    const w = workspace.activeWindow;
    if (w && w.maximizable && !w.maximizeMode)
        w.setMaximize(true, false);
});
registerShortcut("Lin09 Window Height Back", "Give Window its Height Back", "Meta+Shift+Down", () => {
    const w = workspace.activeWindow;
    if (w && w.maximizeMode)
        w.setMaximize(false, false);
});
registerShortcut("Lin09 Window Down", "Restore or Minimize Window", "Meta+Down", () => {
    const w = workspace.activeWindow;
    if (!w || !w.normalWindow)
        return;
    if (w.maximizeMode)
        w.setMaximize(false, false);
    else if (w.tile)
        w.tile = null;
    else if (w.minimizable)
        w.minimized = true;
});
registerShortcut("Lin09 Minimize All", "Minimize All Windows", "Meta+M", () => {
    const now = workspace.stackingOrder.filter(w => usual(w) && !w.minimized && w.desktops.length < 2 && (!w.desktops.length || w.desktops.includes(workspace.currentDesktop)));
    if (now.length)
        together = now;
    now.forEach(w => { w.minimized = true; });
});
function bringBack() {
    together = together.filter(w => w && !w.deleted);
    together.forEach(w => { w.minimized = false; });
}
registerShortcut("Lin09 Undo Minimize All", "Undo Minimize All Windows", "Meta+Shift+M", () => {
    bringBack();
    if (together.length)
        workspace.activeWindow = together[together.length - 1]; // the one that was in front
    together = [];
});
registerShortcut("Lin09 Minimize Others", "Minimize All Windows Except the Active One", "Meta+Home", () => {
    const active = workspace.activeWindow;
    if (!usual(active))
        return;
    const open = workspace.stackingOrder.filter(w => usual(w) && w !== active && !w.minimized);
    if (open.length) {
        together = open;
        open.forEach(w => { w.minimized = true; });
    } else {
        bringBack();
        workspace.activeWindow = active;
    }
});
workspace.windowRemoved.connect(w => { together = together.filter(x => x !== w); });
