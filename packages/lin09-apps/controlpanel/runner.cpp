// SPDX-License-Identifier: GPL-2.0-or-later
// The Start menu's search finds the pages of the Control Panel and what can be done on them
#include "catalog.h"
#include <KIO/CommandLauncherJob>
#include <KRunner/AbstractRunner>
#include <KRunner/QueryMatch>
#include <KRunner/RunnerContext>
#include <QSet>

class SettingsRunner : public KRunner::AbstractRunner
{
    Q_OBJECT
public:
    SettingsRunner(QObject *parent, const KPluginMetaData &data)
        : AbstractRunner(parent, data)
    {
        setMinLetterCount(2);
    }
    void match(KRunner::RunnerContext &context) override
    {
        const auto words = context.query();
        QList<KRunner::QueryMatch> matches;
        QSet<QString> texts;
        const auto add = [&](const QString &text, const QString &about, const QString &icon, const QString &target, qreal relevance) {
            if (texts.contains(text))
                return;
            texts << text;
            KRunner::QueryMatch m(this);
            m.setText(text);
            m.setSubtext(about);
            m.setIconName(icon);
            m.setData(target);
            m.setId(target + " " + text);
            m.setMatchCategory("Control Panel");
            m.setCategoryRelevance(KRunner::QueryMatch::CategoryRelevance::Moderate);
            m.setRelevance(relevance);
            matches << m;
        };
        const auto hits = Catalog::search(words);
        const double best = hits.isEmpty() ? 1 : qMax(1, hits[0].score);
        for (const auto &h : hits) {
            if (!context.isValid())
                return;
            const double r = .4 + .5 * h.score / best;
            // the page itself when the words are in its name, otherwise what fits on it
            const bool named = h.item->name.contains(words, Qt::CaseInsensitive);
            if (named)
                add(h.item->name, h.item->about, h.item->icon, h.item->run.isEmpty() || h.item->run.startsWith("own:") ? h.item->id : "run:" + h.item->run, r + .1);
            for (int i = 0; i < h.tasks.size() && i < (named ? 2 : 3); ++i)
                add(h.tasks[i].text, h.item->name, h.item->icon, h.tasks[i].target, r - .02 * i);
        }
        context.addMatches(matches);
    }
    void run(const KRunner::RunnerContext &, const KRunner::QueryMatch &match) override
    {
        const auto target = match.data().toString();
        auto words = target.startsWith("run:") ? target.mid(4).split(' ', Qt::SkipEmptyParts) : QStringList{"lin09-controlpanel", target};
        const auto program = words.takeFirst();
        (new KIO::CommandLauncherJob(program, words))->start();
    }
};

K_PLUGIN_CLASS_WITH_JSON(SettingsRunner, "runner.json")
#include "runner.moc"
