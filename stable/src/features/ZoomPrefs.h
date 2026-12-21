#pragma once
#include <QHash>
#include <QObject>
#include <QString>

namespace sb {

// Per-domain zoom the user chose by hand (Ctrl +/-/0, Ctrl+wheel, the URL-bar zoom pill),
// kept in <AppData>/zoom_prefs.json. A domain with no entry is "automatic": Auto-Fit may scale it.
class ZoomPrefs : public QObject {
    Q_OBJECT
public:
    static ZoomPrefs* instance();
    bool has(const QString& host) const { return m_map.contains(host); }
    double get(const QString& host, double fallback = 1.0) const { return m_map.value(host, fallback); }
    void set(const QString& host, double factor);
    void clear(const QString& host);
    static double fitFactor(int paneWidth);   // clamp(width / 1280, 0.75, 1.0) below 1180px, else 1.0
    static bool autoFitEnabled();
signals:
    void changed(const QString& host);
private:
    ZoomPrefs();
    void save() const;
    QString m_path;
    QHash<QString, double> m_map;
};

} // namespace sb
