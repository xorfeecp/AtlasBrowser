#include "features/Lz4.h"

namespace sb::lz4 {

// Decode one LZ4 raw block. Mirrors LZ4_decompress_safe: every read and write
// is bounds-checked against the input and the output capacity.
QByteArray decompressRaw(const QByteArray& src, int expectedSize) {
    if (expectedSize <= 0 || expectedSize > (1 << 30)) return {};
    QByteArray out(expectedSize, Qt::Uninitialized);
    const auto* in = reinterpret_cast<const unsigned char*>(src.constData());
    const int inSize = int(src.size());
    auto* dst = reinterpret_cast<unsigned char*>(out.data());

    int ip = 0, op = 0;
    while (ip < inSize) {
        const unsigned token = in[ip++];

        // Literal run
        int litLen = int(token >> 4);
        if (litLen == 15) {
            unsigned b;
            do {
                if (ip >= inSize) return {};
                b = in[ip++];
                litLen += int(b);
            } while (b == 255);
        }
        if (litLen < 0 || ip + litLen > inSize || op + litLen > expectedSize) return {};
        for (int i = 0; i < litLen; ++i) dst[op++] = in[ip++];
        if (ip >= inSize) break; // last sequence is literals only

        // Match
        if (ip + 2 > inSize) return {};
        int offset = int(in[ip]) | (int(in[ip + 1]) << 8);
        ip += 2;
        if (offset == 0 || offset > op) return {};

        int matchLen = int(token & 0x0F);
        if (matchLen == 15) {
            unsigned b;
            do {
                if (ip >= inSize) return {};
                b = in[ip++];
                matchLen += int(b);
            } while (b == 255);
        }
        matchLen += 4; // minmatch
        if (op + matchLen > expectedSize) return {};
        int match = op - offset;
        for (int i = 0; i < matchLen; ++i) dst[op++] = dst[match++]; // may overlap, byte-wise
    }
    out.resize(op);
    return out;
}

QByteArray decompressMozLz4(const QByteArray& file) {
    static const char kMagic[8] = {'m', 'o', 'z', 'L', 'z', '4', '0', '\0'};
    if (file.size() < 12 || memcmp(file.constData(), kMagic, 8) != 0) return {};
    const auto* p = reinterpret_cast<const unsigned char*>(file.constData()) + 8;
    const quint32 size = quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
    return decompressRaw(file.mid(12), int(size));
}

} // namespace sb::lz4
