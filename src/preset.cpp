#include "preset.h"

#include <QFile>
#include <QHash>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QtEndian>
#include <zlib.h>

#include <algorithm>

Preset::Preset() { m_data.fill(0); }

QByteArray Preset::bytes() const
{
    return QByteArray(reinterpret_cast<const char*>(m_data.data()), Size);
}

bool Preset::setBytes(const QByteArray& data)
{
    if (data.size() != Size)
        return false;
    std::copy(data.begin(), data.end(), m_data.begin());
    return true;
}

void Preset::setKbSettings(int ch, int xpose, int octave, int velMin, int velMax)
{
    at(KbChOffset) = uint8_t(ch);
    at(XposeOffset) = uint8_t(int8_t(xpose));
    at(OctaveOffset) = uint8_t(int8_t(octave));
    at(VelMinOffset) = uint8_t(int8_t(velMin));
    at(VelMaxOffset) = uint8_t(int8_t(velMax));
}

uint8_t Preset::computedCrc() const
{
    quint32 sum = 0;
    for (int i = 0; i < CrcOffset; ++i)
        sum += m_data[size_t(i)];
    return uint8_t(~sum & 0xff);
}

QString Preset::toXml() const
{
    QString out;
    QXmlStreamWriter w(&out);
    w.setAutoFormatting(true);
    // QXmlStreamWriter omits encoding="UTF-8" when writing to a QString; the
    // vendor files carry it, so emit the exact declaration ourselves.
    w.writeStartElement(QStringLiteral("Preset"));

    w.writeStartElement(QStringLiteral("ConfigData"));
    static const char* configNames[10] = {"ModCh",     "ModCC",    "ModMin",      "ModMax",
                                          "PitchBendCh", "PedalType", "PedalCh", "PedalCC",
                                          "PedalMin",  "PedalMax"};
    for (int i = 0; i < 10; ++i)
        w.writeTextElement(QString::fromLatin1(configNames[i]),
                           QString::number(m_data[size_t(ConfigOffset + i)]));

    // The vendor writer never closes ConfigData before the nested sections, so
    // everything below (and CRC) lives inside it. Reproduced for compatibility.
    w.writeStartElement(QStringLiteral("KnobData"));
    for (int g = 0; g < 4; ++g) {
        w.writeStartElement(QStringLiteral("Group%1").arg(g));
        for (int k = 0; k < 8; ++k) {
            w.writeStartElement(QStringLiteral("Knob%1").arg(k));
            for (int c = 0; c < 5; ++c)
                w.writeTextElement(QStringLiteral("Data%1").arg(c),
                                   QString::number(knob(g, k, c)));
            w.writeEndElement();
        }
        w.writeEndElement();
    }
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("PadData"));
    for (int g = 0; g < 4; ++g) {
        w.writeStartElement(QStringLiteral("Group%1").arg(g));
        for (int p = 0; p < 8; ++p) {
            w.writeStartElement(QStringLiteral("Pad%1").arg(p));
            for (int c = 0; c < 4; ++c)
                w.writeTextElement(QStringLiteral("Data%1").arg(c),
                                   QString::number(pad(g, p, c)));
            w.writeEndElement();
        }
        w.writeEndElement();
    }
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("PadRGB"));
    for (int g = 0; g < 4; ++g) {
        w.writeStartElement(QStringLiteral("Group%1").arg(g));
        for (int p = 0; p < 8; ++p) {
            w.writeStartElement(QStringLiteral("Pad%1").arg(p));
            for (int c = 0; c < 3; ++c)
                w.writeTextElement(QStringLiteral("Color%1").arg(c),
                                   QString::number(padRgb(g, p, c)));
            w.writeEndElement();
        }
        w.writeEndElement();
    }
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("KeyData"));
    for (int k = 0; k < 3; ++k) {
        w.writeStartElement(QStringLiteral("Key%1").arg(k));
        for (int c = 0; c < 5; ++c)
            w.writeTextElement(QStringLiteral("Data%1").arg(c),
                               QString::number(key(k, c)));
        w.writeEndElement();
    }
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("KeyLongData"));
    for (int k = 0; k < 3; ++k) {
        w.writeStartElement(QStringLiteral("Key%1").arg(k));
        for (int c = 0; c < 5; ++c)
            w.writeTextElement(QStringLiteral("Data%1").arg(c),
                               QString::number(keyLong(k, c)));
        w.writeEndElement();
    }
    w.writeEndElement();

    w.writeStartElement(QStringLiteral("SysexPool"));
    const QByteArray pool(reinterpret_cast<const char*>(m_data.data() + SysexOffset), 300);
    w.writeTextElement(QStringLiteral("Data"), QString::fromLatin1(pool.toBase64()));
    w.writeEndElement();

    w.writeTextElement(QStringLiteral("KBCh"), QString::number(kbCh()));
    w.writeTextElement(QStringLiteral("KBXPose"), QString::number(kbXpose()));
    w.writeTextElement(QStringLiteral("KBOctave"), QString::number(kbOctave()));
    w.writeTextElement(QStringLiteral("KBVelMin"), QString::number(kbVelMin()));
    w.writeTextElement(QStringLiteral("KBVelMax"), QString::number(kbVelMax()));

    w.writeStartElement(QStringLiteral("KBMCP"));
    for (int k = 0; k < 25; ++k)
        w.writeTextElement(QStringLiteral("Key%1").arg(k), QString::number(kbmcp(k)));
    w.writeEndElement();

    w.writeTextElement(QStringLiteral("CRC"), QString::number(at(CrcOffset)));
    w.writeEndElement();  // ConfigData
    w.writeEndElement();  // Preset
    out.prepend(QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"));
    out.append(QLatin1Char('\n'));
    return out;
}

bool Preset::fromXml(const QString& xml, QString* error)
{
    QXmlStreamReader r(xml);
    QHash<QString, QString> leaves;
    QStringList stack;

    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            stack.append(r.name().toString());
        } else if (r.isCharacters() && !r.isWhitespace()) {
            QString path = stack.join(QLatin1Char('/'));
            path.replace(QStringLiteral("/ConfigData/"), QStringLiteral("/"));
            leaves.insert(path, r.text().toString());
        } else if (r.isEndElement()) {
            if (!stack.isEmpty())
                stack.removeLast();
        }
    }
    if (r.hasError()) {
        if (error)
            *error = QStringLiteral("XML error at line %1: %2")
                         .arg(r.lineNumber())
                         .arg(r.errorString());
        return false;
    }

    auto num = [&leaves](const QString& path, int fallback = 0) {
        const auto it = leaves.constFind(path);
        if (it == leaves.constEnd())
            return fallback;
        bool ok = false;
        const int v = it.value().toInt(&ok);
        return ok ? v : fallback;
    };
    auto byte = [&num](const QString& path, int fallback = 0) {
        return uint8_t(std::clamp(num(path, fallback), 0, 255));
    };

    static const char* configNames[10] = {"ModCh",     "ModCC",    "ModMin",      "ModMax",
                                          "PitchBendCh", "PedalType", "PedalCh", "PedalCC",
                                          "PedalMin",  "PedalMax"};
    for (int i = 0; i < 10; ++i)
        m_data[size_t(ConfigOffset + i)] =
            byte(QStringLiteral("Preset/%1").arg(QString::fromLatin1(configNames[i])));

    for (int g = 0; g < 4; ++g)
        for (int k = 0; k < 8; ++k)
            for (int c = 0; c < 5; ++c)
                knob(g, k, c) = byte(QStringLiteral("Preset/KnobData/Group%1/Knob%2/Data%3")
                                         .arg(g)
                                         .arg(k)
                                         .arg(c));

    for (int g = 0; g < 4; ++g)
        for (int p = 0; p < 8; ++p)
            for (int c = 0; c < 4; ++c)
                pad(g, p, c) = byte(QStringLiteral("Preset/PadData/Group%1/Pad%2/Data%3")
                                        .arg(g)
                                        .arg(p)
                                        .arg(c));

    for (int g = 0; g < 4; ++g)
        for (int p = 0; p < 8; ++p)
            for (int c = 0; c < 3; ++c)
                padRgb(g, p, c) = byte(QStringLiteral("Preset/PadRGB/Group%1/Pad%2/Color%3")
                                           .arg(g)
                                           .arg(p)
                                           .arg(c));

    for (int k = 0; k < 3; ++k)
        for (int c = 0; c < 5; ++c) {
            key(k, c) = byte(QStringLiteral("Preset/KeyData/Key%1/Data%2").arg(k).arg(c));
            keyLong(k, c) =
                byte(QStringLiteral("Preset/KeyLongData/Key%1/Data%2").arg(k).arg(c));
        }

    const auto sysexIt = leaves.constFind(QStringLiteral("Preset/SysexPool/Data"));
    if (sysexIt != leaves.constEnd()) {
        const QByteArray pool = QByteArray::fromBase64(sysexIt.value().toLatin1());
        for (int i = 0; i < 300 && i < pool.size(); ++i)
            sysex(i) = uint8_t(pool.at(i));
    }

    at(KbChOffset) = byte(QStringLiteral("Preset/KBCh"));
    at(XposeOffset) = uint8_t(int8_t(std::clamp(num(QStringLiteral("Preset/KBXPose")), -128, 127)));
    at(OctaveOffset) = uint8_t(int8_t(std::clamp(num(QStringLiteral("Preset/KBOctave")), -128, 127)));
    at(VelMinOffset) = uint8_t(int8_t(std::clamp(num(QStringLiteral("Preset/KBVelMin")), -128, 127)));
    at(VelMaxOffset) = uint8_t(int8_t(std::clamp(num(QStringLiteral("Preset/KBVelMax")), -128, 127)));

    for (int k = 0; k < 25; ++k)
        kbmcp(k) = byte(QStringLiteral("Preset/KBMCP/Key%1").arg(k));

    at(CrcOffset) = byte(QStringLiteral("Preset/CRC"));
    return true;
}

static bool zlibCompress(const QByteArray& in, QByteArray* out)
{
    uLongf bound = compressBound(uLong(in.size()));
    out->resize(int(bound));
    const int rc = compress2(reinterpret_cast<Bytef*>(out->data()), &bound,
                             reinterpret_cast<const Bytef*>(in.constData()), uLong(in.size()), 9);
    if (rc != Z_OK)
        return false;
    out->resize(int(bound));
    return true;
}

static bool zlibDecompress(const QByteArray& in, quint32 expected, QByteArray* out)
{
    out->resize(int(expected));
    uLongf len = uLong(expected);
    const int rc = uncompress(reinterpret_cast<Bytef*>(out->data()), &len,
                              reinterpret_cast<const Bytef*>(in.constData()), uLong(in.size()));
    if (rc != Z_OK)
        return false;
    out->resize(int(len));
    return true;
}

bool Preset::saveJk25(const QString& path, QString* error) const
{
    const QString xml = toXml();
    QByteArray compressed;
    if (!zlibCompress(xml.toUtf8(), &compressed)) {
        if (error)
            *error = QStringLiteral("zlib compression failed");
        return false;
    }
    QByteArray file("JK-25");
    const quint32 len = quint32(xml.toUtf8().size());
    char be[4] = {char(len >> 24), char(len >> 16), char(len >> 8), char(len)};
    file.append(be, 4);
    file.append(compressed);

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return f.write(file) == file.size();
}

bool Preset::loadJk25(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    const QByteArray file = f.readAll();
    if (file.size() < 10 || !file.startsWith("JK-25")) {
        if (error)
            *error = QStringLiteral("not a JK-25 preset file");
        return false;
    }
    // Magic "JK-25" (5 bytes), then big-endian u32 length of the XML, then zlib.
    const quint32 len = (quint32(quint8(file.at(5))) << 24) | (quint32(quint8(file.at(6))) << 16) |
                        (quint32(quint8(file.at(7))) << 8) | quint32(quint8(file.at(8)));
    QByteArray xml;
    if (!zlibDecompress(file.mid(9), len, &xml)) {
        if (error)
            *error = QStringLiteral("corrupt preset payload");
        return false;
    }
    return fromXml(QString::fromUtf8(xml), error);
}

bool Preset::saveBin(const QString& path, QString* error) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    const QByteArray b = bytes();
    return f.write(b) == b.size();
}

bool Preset::loadBin(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    const QByteArray b = f.readAll();
    if (b.size() != Size) {
        if (error)
            *error = QStringLiteral("expected %1 bytes, file has %2").arg(Size).arg(b.size());
        return false;
    }
    return setBytes(b);
}
