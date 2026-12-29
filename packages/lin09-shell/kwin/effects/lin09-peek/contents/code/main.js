// SPDX-License-Identifier: GPL-2.0-or-later
// Aero Peek at the desktop. The taskbar's last strip calls the two shortcuts below through D-Bus.
"use strict";

let ghosts = [];

function start() {
    end();
    for (const window of effects.stackingOrder) {
        if ((window.normalWindow || window.dialog) && window.visible && !window.minimized && !window.deleted) {
            window.setData(Effect.WindowForceBlurRole, false);
            ghosts.push({ window: window, id: set({
                window: window, duration: animationTime(200), curve: QEasingCurve.OutQuad,
                animations: [{ type: Effect.Opacity, to: 0.10 }]
            }) });
        }
    }
}

function end() {
    for (const g of ghosts) {
        if (!g.window || g.window.deleted) continue;
        cancel(g.id);
        animate({ window: g.window, duration: animationTime(200), curve: QEasingCurve.OutQuad, animations: [{ type: Effect.Opacity, from: 0.10, to: 1 }] });
        g.window.setData(Effect.WindowForceBlurRole, null);
    }
    ghosts = [];
}

registerShortcut("Lin09 Peek Start", "Peek at Desktop: Start", "", start);
registerShortcut("Lin09 Peek End", "Peek at Desktop: End", "", end);
