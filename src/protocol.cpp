#include "protocol.h"

namespace proto {

QByteArray pack8to7(const QByteArray& in)
{
    QByteArray out;
    out.reserve(in.size() * 8 / 7 + 2);
    quint32 acc = 0;
    int bits = 0;
    for (unsigned char b : in) {
        acc |= quint32(b) << bits;
        bits += 8;
        while (bits >= 7) {
            out.append(char(acc & 0x7f));
            acc >>= 7;
            bits -= 7;
        }
    }
    if (bits > 0)
        out.append(char(acc & 0x7f));
    return out;
}

QByteArray unpack7to8(const QByteArray& in)
{
    QByteArray out;
    out.reserve(in.size() * 7 / 8 + 2);
    quint32 acc = 0;
    int bits = 0;
    for (unsigned char b : in) {
        acc |= quint32(b & 0x7f) << bits;
        bits += 7;
        while (bits >= 8) {
            out.append(char(acc & 0xff));
            acc >>= 8;
            bits -= 8;
        }
    }
    return out;
}

QByteArray buildFrame(uint8_t cmdFlag, const QByteArray& payload)
{
    QByteArray body;
    body.append(char(kMagic0));
    body.append(char(kMagic1));
    body.append(char(cmdFlag));
    const quint32 len = quint32(payload.size());
    body.append(char(len & 0xff));
    body.append(char((len >> 8) & 0xff));
    body.append(char((len >> 16) & 0xff));
    body.append(payload);
    quint32 sum = 0;
    for (unsigned char b : payload)
        sum += b;
    body.append(char((~sum) & 0xff));

    QByteArray wire;
    wire.append(char(0xf0));
    wire.append(pack8to7(body));
    wire.append(char(0xf7));
    return wire;
}

Frame parseFrame(const QByteArray& sysex)
{
    Frame f;
    QByteArray wire = sysex;
    if (!wire.isEmpty() && quint8(wire.at(0)) == 0xf0)
        wire.remove(0, 1);
    if (!wire.isEmpty() && quint8(wire.at(wire.size() - 1)) == 0xf7)
        wire.chop(1);

    const QByteArray body = unpack7to8(wire);
    if (body.size() < 7 || quint8(body.at(0)) != kMagic0 || quint8(body.at(1)) != kMagic1) {
        f.error = QStringLiteral("not a KuSuite frame");
        return f;
    }
    f.cmdFlag = quint8(body.at(2));
    const quint32 len = quint8(body.at(3)) | (quint32(quint8(body.at(4))) << 8) |
                        (quint32(quint8(body.at(5))) << 16);
    if (quint32(body.size()) < 7 + len) {
        f.error = QStringLiteral("short frame: header says %1 payload bytes, got %2")
                      .arg(len)
                      .arg(body.size() - 7);
        return f;
    }
    f.payload = body.mid(6, int(len));
    const quint8 chk = quint8(body.at(6 + int(len)));
    quint32 sum = 0;
    for (unsigned char b : f.payload)
        sum += b;
    quint32 sumSkipIndex = 0;
    for (int i = 1; i < f.payload.size(); ++i)
        sumSkipIndex += quint8(f.payload.at(i));
    // 0x67 replies are <slot index> + 755 preset bytes and the firmware checksums
    // only the preset bytes (verified on hardware: slot != 0 fails the plain rule).
    const quint8 wantFull = quint8(~sum & 0xff);
    const quint8 wantSkip = quint8(~sumSkipIndex & 0xff);
    if (chk != wantFull && !(f.cmdFlag == cmd::ReadPreset && chk == wantSkip)) {
        f.error = QStringLiteral("checksum mismatch: got %1 want %2")
                      .arg(chk, 2, 16, QLatin1Char('0'))
                      .arg(wantFull, 2, 16, QLatin1Char('0'));
        return f;
    }
    f.ok = true;
    return f;
}

QString hexDump(const QByteArray& data)
{
    QString s;
    for (int i = 0; i < data.size(); ++i) {
        if (i)
            s += QLatin1Char(' ');
        s += QString("%1").arg(quint8(data.at(i)), 2, 16, QLatin1Char('0')).toUpper();
    }
    return s;
}

}  // namespace proto
