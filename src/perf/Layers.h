#pragma once
#include <QByteArray>
#include <QtGlobal>

namespace sb {

// Speed tests only: ATLAS_OFF=scripts,adblock,... switches one of Atlas's own layers off so its cost can be measured
// against the same run with it on. Unset (as for everyone), every layer is on.
inline bool perfOff(const char* layer) {
    static const QByteArray off = "," + qgetenv("ATLAS_OFF") + ",";
    return off.contains("," + QByteArray(layer) + ",");
}

} // namespace sb
