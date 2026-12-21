#pragma once
#include <QUrl>

namespace sb {

// Removes tracking parameters from a URL.
//  - navigation (forCopy = false): utm_*, fbclid, gclid, dclid, msclkid, mc_eid, mc_cid, igshid, _hsenc, _hsmi
//  - Copy Clean Link (forCopy = true): the same plus "si" (YouTube / Spotify share ids) and ref_src / ref_url
// Returns the URL unchanged (same object) when there was nothing to strip.
QUrl stripTrackers(const QUrl& url, bool forCopy = false);
bool hasTrackers(const QUrl& url, bool forCopy = false);

} // namespace sb
