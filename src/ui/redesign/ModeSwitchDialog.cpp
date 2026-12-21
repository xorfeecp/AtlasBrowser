#include "ui/redesign/ModeSwitchDialog.h"
#include "perf/AdaptivePerformance.h"
#include <QButtonGroup>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace sb {

ModeSwitchDialog::ModeSwitchDialog(Edition target, QWidget* parent)
    : RdDialog(parent, tr("Switch to %1?").arg(EditionPolicy::displayName(target)),
               tr("Atlas needs to restart to apply the new mode. Your tabs, Spaces and split view come back after the restart."),
               int(Theme::Swap)) {
    setCardWidth(500);
    m_preserve = new OptionCard(this);
    m_preserve->setRadioStyle(true);
    m_preserve->setTitle(tr("Preserve configurations"));
    m_preserve->setSubtitle(tr("Keep your current customisations and advanced settings. Settings the new mode doesn't use are "
                               "switched off and come back when you switch back."));
    m_preserve->setMinimumHeight(84);
    m_reset = new OptionCard(this);
    m_reset->setRadioStyle(true);
    m_reset->setTitle(tr("Reset incompatible configurations"));
    m_reset->setSubtitle(tr("Reset only the settings %1 doesn't support. Bookmarks, history, profiles, Spaces and open tabs "
                            "are never deleted.").arg(EditionPolicy::displayName(target)));
    m_reset->setMinimumHeight(84);
    auto* group = new QButtonGroup(this);
    group->setExclusive(true);
    group->addButton(m_preserve);
    group->addButton(m_reset);
    m_preserve->setChecked(true);
    content()->addWidget(m_preserve);
    content()->addWidget(m_reset);

    const auto hw = AdaptivePerformance::instance()->hardware();
    const QString hint = EditionPolicy::recommendationReason(hw.totalRamMb, hw.cores, target);
    if (!hint.isEmpty()) {
        auto* note = ui::caption(hint, this);
        note->setStyleSheet(QString("color:%1;").arg(Theme::instance()->palette().warning.name()));
        content()->addWidget(note);
    }

    auto* cancel = addButton(tr("Cancel"), 2);
    auto* later = addButton(tr("Later"), 0);
    auto* now = addButton(tr("Restart now"), 1);
    later->setToolTip(tr("Switch the next time Atlas starts"));
    connect(cancel, &QPushButton::clicked, this, [this] { m_outcome = Cancelled; reject(); });
    connect(later, &QPushButton::clicked, this, [this] { m_outcome = Later; accept(); });
    connect(now, &QPushButton::clicked, this, [this] { m_outcome = RestartNow; accept(); });
}

EditionManager::SwitchPolicy ModeSwitchDialog::policy() const {
    return m_reset->isChecked() ? EditionManager::SwitchPolicy::ResetIncompatible : EditionManager::SwitchPolicy::Preserve;
}

ModeSwitchDialog::Outcome ModeSwitchDialog::ask(Edition target, QWidget* parent) {
    if (target == EditionManager::instance()->edition()) {
        EditionManager::instance()->cancelPendingSwitch();
        return Cancelled;
    }
    ModeSwitchDialog d(target, parent);
    d.exec();
    if (d.outcome() != Cancelled) EditionManager::instance()->requestSwitch(target, d.policy());
    return d.outcome();
}

} // namespace sb
