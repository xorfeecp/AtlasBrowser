#include "features/ZoomPrefs.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

#include "storage/Database.h"

namespace sb {

ZoomPrefs* ZoomPrefs::instance() {
    static ZoomPrefs* z = new ZoomPrefs;
    return z;
}

ZoomPrefs::ZoomPrefs() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    m_path = dir + "/zoom_prefs.json";
    QFile f(m_path);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        for (auto it = o.begin(); it != o.end(); ++it)
            if (it.value().isDouble()) m_map.insert(it.key(), std::clamp(it.value().toDouble(), 0.25, 5.0));
    } else {
        // One-time migration from the old site_zoom table (only hand-set, non-100% values lived there).
        auto q = Database::exec("SELECT host, zoom FROM site_zoom");
        while (q.next()) m_map.insert(q.value(0).toString(), q.value(1).toDouble());
        save();
    }
}

void ZoomPrefs::save() const {
    QJsonObject o;
    for (auto it = m_map.begin(); it != m_map.end(); ++it) o.insert(it.key(), std::round(it.value() * 1000) / 1000);
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    f.commit();
}

void ZoomPrefs::set(const QString& host, double factor) {
    if (host.isEmpty()) return;
    factor = std::clamp(factor, 0.25, 5.0);
    if (m_map.contains(host) && std::abs(m_map.value(host) - factor) < 0.001) return;
    m_map.insert(host, factor);
    save();
    emit changed(host);
}

void ZoomPrefs::clear(const QString& host) {
    if (!m_map.remove(host)) return;
    save();
    emit changed(host);
}

double ZoomPrefs::fitFactor(int paneWidth) {
    if (paneWidth <= 0 || paneWidth >= 1180) return 1.0;
    return std::clamp(std::round(paneWidth / 1280.0 * 100.0) / 100.0, 0.75, 1.0);
}

bool ZoomPrefs::autoFitEnabled() { return Database::setting("zoom.autoFit", true).toBool(); }

} // namespace sb
