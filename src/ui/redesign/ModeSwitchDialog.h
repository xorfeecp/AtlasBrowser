#pragma once
#include "app/Edition.h"
#include "ui/design/Components.h"

namespace sb {

// "Switch to Atlas Premium?": explains the restart, offers Preserve / Reset incompatible configurations, and
// Restart now / Later / Cancel. Nothing is applied until the user confirms; Later applies it at the next start.
class ModeSwitchDialog : public RdDialog {
    Q_OBJECT
public:
    enum Outcome { Cancelled, RestartNow, Later };
    ModeSwitchDialog(Edition target, QWidget* parent);
    Outcome outcome() const { return m_outcome; }
    EditionManager::SwitchPolicy policy() const;
    // Runs the dialog; on Restart now / Later it records the switch with EditionManager. Returns the outcome.
    static Outcome ask(Edition target, QWidget* parent);
private:
    OptionCard* m_preserve;
    OptionCard* m_reset;
    Outcome m_outcome = Cancelled;
};

} // namespace sb
