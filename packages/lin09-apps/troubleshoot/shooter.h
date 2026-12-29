// SPDX-License-Identifier: GPL-2.0-or-later
// The troubleshooter's window: it looks for problems, repairs them, looks again, and says what it has done
#pragma once
#include "checks.h"
#include "list.h"
#include "wizard.h"

class Shooter : public Lin09::Wizard
{
    Q_OBJECT
public:
    explicit Shooter(const Troubleshooter &t);
    explicit Shooter(const Report &r); ///< shows an earlier report

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void welcome();
    void look(int i);                      ///< runs this check, and then the next ones
    void next(int i);                      ///< the first check after @p i
    void repair(int i, bool goOn);         ///< repairs what this check has found; @p goOn then looks for more
    void ask(int i, std::function<void(bool)> then);
    void resolve(int i);                   ///< repairs what is left, from this one on
    void result();
    void details(std::function<void()> back);
    /// Runs @p w for at most @p seconds. A late answer does not count.
    void work(const Work &w, int seconds, std::function<void(const QString &answer, bool late)> then);
    void bar(qreal part);                  ///< how far the work that runs now is
    void findings(QVBoxLayout *v, bool all);
    int problems() const;

    Troubleshooter m_t;
    QList<Check> m_checks;
    Report m_report;           ///< one finding for each check
    bool m_automatic = true, m_running = false, m_changed = false;
    int m_step = 0, m_steps = 1; ///< of the bar
    qreal m_part = 0;
    int m_turn = 0;            ///< number of the work that runs now
    QPointer<QObject> m_context; ///< ends the work that runs now
};
