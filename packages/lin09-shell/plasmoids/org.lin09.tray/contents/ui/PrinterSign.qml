// SPDX-License-Identifier: GPL-2.0-or-later
// A printer, for as long as it prints
import QtQuick
import org.kde.plasma.printmanager as Print
import org.lin09.aero

Sign {
    key: "lin09.printer"
    name: "Printer"
    present: jobs.activeCount > 0
    urgent: present
    icon: "printer"
    tip: jobs.activeCount === 1 ? "1 document is waiting for the printer" : jobs.activeCount + " documents are waiting for the printer"

    Print.JobSortFilterModel { id: jobs; sourceModel: Print.JobModel { jobFilter: Print.JobModel.WhichActive } }
    Repeater { id: list; model: jobs; Item { required property string jobPrinter } }
    function click(cell) { choose("queue"); }
    function entries() { return [{ text: "See what's printing", key: "queue", bold: true }, { text: "Open Devices and Printers", key: "devices" }]; }
    function choose(key) {
        if (key === "queue")
            Shell.command("plasma-print-queue", [list.itemAt(0)?.jobPrinter ?? ""].filter(Boolean));
        else if (key)
            Shell.command("lin09-controlpanel", [key]);
    }
}
