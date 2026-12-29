// SPDX-License-Identifier: GPL-2.0-or-later
// Aero Shake: shaking a window by its title bar minimizes all the others, shaking it again brings them back.
"use strict";

let shaken = []; // windows that went away with the last shake

function shake(window) {
    const others = workspace.windowList().filter(w => w !== window && w.normalWindow && w.minimizable && !w.skipTaskbar && w.output === window.output
        && (w.onAllDesktops || w.desktops.includes(workspace.currentDesktop)));
    if (others.some(w => !w.minimized)) {
        shaken = others.filter(w => !w.minimized);
        shaken.forEach(w => { w.minimized = true; });
    } else {
        shaken.forEach(w => { if (w && !w.deleted) w.minimized = false; });
        shaken = [];
        workspace.activeWindow = window;
    }
}

function watch(window) {
    if (!window.normalWindow && !window.dialog)
        return;
    let turns = [], last = 0, direction = 0, from = 0;
    window.interactiveMoveResizeStarted.connect(() => {
        turns = [];
        direction = 0;
        last = from = workspace.cursorPos.x;
    });
    window.interactiveMoveResizeStepped.connect(() => {
        if (!window.move)
            return;
        const x = workspace.cursorPos.x, d = Math.sign(x - last);
        if (d && d !== direction) {
            // a turn counts when the window moved a bit before it
            if (direction && Math.abs(last - from) > 45) {
                const now = Date.now();
                turns = turns.filter(t => now - t < 900);
                turns.push(now);
                if (turns.length >= 4) {
                    turns = [];
                    shake(window);
                }
            }
            from = last;
            direction = d;
        }
        last = x;
    });
}

workspace.windowAdded.connect(watch);
workspace.windowList().forEach(watch);
