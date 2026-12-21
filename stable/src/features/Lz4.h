#pragma once
#include <QByteArray>

namespace sb::lz4 {

// Safe raw-LZ4-block decompressor (no external dependency). Bounds-checked:
// returns an empty array on any malformed input rather than over-reading.
QByteArray decompressRaw(const QByteArray& src, int expectedSize);

// Mozilla's "mozLz4" container used by recovery.jsonlz4 and friends:
//   magic "mozLz40\0" (8 bytes) + uint32 LE uncompressed size + raw LZ4 block.
QByteArray decompressMozLz4(const QByteArray& file);

} // namespace sb::lz4
