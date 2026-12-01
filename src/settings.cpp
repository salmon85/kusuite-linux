#include "settings.h"

#include <algorithm>

bool Settings30::fromBytes(const QByteArray& data)
{
    if (data.size() < Size)
        return false;
    std::copy(data.begin(), data.begin() + Size, m_data.begin());
    return true;
}

QByteArray Settings30::bytes() const
{
    return QByteArray(reinterpret_cast<const char*>(m_data.data()), Size);
}

int Settings30::tempo() const
{
    return int(m_data[0]) | (int(m_data[1]) << 8);
}

void Settings30::setTempo(int bpm)
{
    bpm = std::clamp(bpm, 0, 0xffff);
    m_data[0] = uint8_t(bpm & 0xff);
    m_data[1] = uint8_t((bpm >> 8) & 0xff);
}

int Settings30::chordType() const
{
    switch (get(25)) {
    case 0:
        return 0;
    case 1:
        return 1;
    case 3:
        return 2;
    case 5:
        return 3;
    default:
        return 0;
    }
}

void Settings30::setChordType(int uiIndex)
{
    static const uint8_t map[4] = {0, 1, 3, 5};
    set(25, map[std::clamp(uiIndex, 0, 3)]);
}

void Settings30::setFlag(int bit, bool on)
{
    if (bit < 0 || bit > 7)
        return;
    uint8_t v = get(26);
    if (on)
        v |= uint8_t(1u << bit);
    else
        v &= uint8_t(~(1u << bit));
    set(26, v);
}

void Settings30::setPadDownColor(int v)
{
    uint8_t b = get(27) & 0xf8;
    set(27, uint8_t(b | (v & 7)));
}

void Settings30::setStandby(int v)
{
    uint8_t b = get(27) & 0xc7;
    set(27, uint8_t(b | ((v & 7) << 3)));
}

void Settings30::setArpEnabled(bool on)
{
    set(28, uint8_t((get(28) & 0xfe) | (on ? 1 : 0)));
}

QStringList Settings30::chordTypes()
{
    return {QStringLiteral("Triad"), QStringLiteral("7th"), QStringLiteral("9th"),
            QStringLiteral("Random")};
}

QStringList Settings30::scaleTypes()
{
    // The Android build only translates Major/Minor; the combo is populated from
    // the firmware list, so expose the translated pair plus the raw remainder.
    return {QStringLiteral("Major"), QStringLiteral("Minor")};
}

QStringList Settings30::divisions()
{
    return {QStringLiteral("1/4"),   QStringLiteral("1/4T"),  QStringLiteral("1/8"),
            QStringLiteral("1/8T"),  QStringLiteral("1/16"),  QStringLiteral("1/16T"),
            QStringLiteral("1/32"),  QStringLiteral("1/32T")};
}

QStringList Settings30::arpModes()
{
    return {QStringLiteral("Up"),   QStringLiteral("Down"), QStringLiteral("Incl"),
            QStringLiteral("Excl"), QStringLiteral("Random"), QStringLiteral("Order"),
            QStringLiteral("Repeat")};
}

QStringList Settings30::standbyOptions()
{
    return {QStringLiteral("Never"),  QStringLiteral("5 min"),  QStringLiteral("15 min"),
            QStringLiteral("30 min"), QStringLiteral("1 hour"), QStringLiteral("2 hour"),
            QStringLiteral("3 hour"), QStringLiteral("4 hour")};
}

QStringList Settings30::padDownColors()
{
    return {QStringLiteral("White"), QStringLiteral("Black"), QStringLiteral("Reverse pad color"),
            QStringLiteral("Same as pad color")};
}

QStringList Settings30::aftertouchModes()
{
    return {QStringLiteral("An (Aftertouch)"), QStringLiteral("Dn (CH Pressure)")};
}

QStringList Settings30::swingValues()
{
    QStringList out;
    for (int i = 50; i <= 75; ++i)
        out << (i == 50 ? QStringLiteral("50% OFF") : QStringLiteral("%1%").arg(i));
    return out;
}

QStringList Settings30::smallNumbers(int count)
{
    QStringList out;
    for (int i = 0; i < count; ++i)
        out << QString::number(i + 1);
    return out;
}
