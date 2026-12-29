// SPDX-License-Identifier: GPL-2.0-or-later
// lin09-troubleshoot NAME: looks for problems of one kind and repairs them. lin09-troubleshoot --report FILE shows an earlier
// report. Without a name it opens the list of all troubleshooters in the Control Panel.
#include "shooter.h"
#include "app.h"

using namespace Lin09;

int main(int argc, char **argv)
{
    App app(argc, argv, {"troubleshoot", "Troubleshooting", "Finds and repairs common computer problems"});
    const auto args = app.arguments().mid(1);
    if (args.value(0) == "--report") {
        if (const auto r = Report::load(args.value(1)); r.when.isValid()) {
            (new Shooter(r))->show(); // it is deleted when it is closed
            return app.exec();
        }
    } else if (const auto *t = troubleshooter(args.value(0))) {
        (new Shooter(*t))->show();
        return app.exec();
    }
    run("lin09-controlpanel", {"troubleshooting"});
    return 0;
}
