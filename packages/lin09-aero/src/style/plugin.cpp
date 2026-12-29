// SPDX-License-Identifier: GPL-2.0-or-later
#include "style.h"
#include <QStylePlugin>

class Lin09StylePlugin : public QStylePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QStyleFactoryInterface_iid FILE "lin09.json")
public:
    QStyle *create(const QString &key) override { return key.compare(QLatin1String("lin09"), Qt::CaseInsensitive) == 0 ? new AeroStyle : nullptr; }
};
#include "plugin.moc"
