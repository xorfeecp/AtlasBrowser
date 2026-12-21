#pragma once
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace sb {

// Private by default: Atlas collects nothing and sends nothing unless the user opts in (Settings > Privacy).
//   * Crash reports: a crash always writes a small local record (<data>\crashes\*.json: time, version, edition,
//     exception code and module offset; never URLs, page content or history) plus a minidump next to it.
//     With "Offer to send crash reports" on, the next start asks whether to share the record, which opens a
//     pre-filled GitHub issue the user reviews and submits themselves. Atlas runs no telemetry server.
//   * Performance diagnostics: with consent, adds anonymous timing and memory figures to that record.
// Premium's Diagnostics panel shows the same data live and can export it as JSON.
namespace Diagnostics {
void installCrashHandler(const QString& version, const QString& commit);
void setContext(const QString& key, const QString& value);       // e.g. "edition" (no personal data)
bool crashReportsAllowed();
void setCrashReportsAllowed(bool on);
bool perfDiagnosticsAllowed();
void setPerfDiagnosticsAllowed(bool on);
QStringList pendingCrashRecords();                               // newest first
QJsonObject readRecord(const QString& path);
void dismissRecord(const QString& path);
QString issueUrlFor(const QJsonObject& record);                  // GitHub "new issue" link with the record
QJsonObject environmentSnapshot();                               // OS, RAM, cores, WebView2 version, edition
}

} // namespace sb
