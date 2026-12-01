#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cstdint>

// 30-byte JK-25 global settings block.
// Read with cmd 0x66 (reply arrives with cmd 0x50), written with cmd 0x50.
// Layout recovered from the vendor editor and verified on hardware (tempo and
// pad curve echo back after a write).
class Settings30 {
public:
    static constexpr int Size = 30;

    Settings30() { m_data.fill(0); }

    bool fromBytes(const QByteArray& data);
    QByteArray bytes() const;

    // raw
    uint8_t get(int i) const { return m_data[size_t(i)]; }
    void set(int i, uint8_t v) { m_data[size_t(i)] = v; }

    int tempo() const;             // bytes 0-1, BPM (0 = device default)
    void setTempo(int bpm);
    int padBank() const { return get(2) & 3; }
    int knobBank() const { return get(3) & 3; }
    int presetIndex() const { return get(4) & 7; }
    int padCurve() const { return get(5) & 3; }
    int keyCurve() const { return get(6) & 3; }
    int division() const { return get(7) & 7; }
    int gate() const { return std::max(1, int(get(8))) - 1; }
    int swing() const { return get(9); }
    int aftertouchMode() const { return get(10) & 1; }
    int aftertouchDelay() const { return std::max(5, int(get(11))) - 5; }
    int threshold(int pad) const { return pad >= 0 && pad < 8 ? get(12 + pad) : 0; }
    int fullVelocity() const { return std::max(1, int(get(20))) - 1; }
    int arpMode() const { return get(21) & 7; }
    int arpOctave() const { return get(22) & 3; }
    int scaleType() const { return get(23); }
    int scaleRoot() const { return get(24) % 12; }
    int chordType() const;  // maps stored 0,1,3,5 to UI 0..3
    void setChordType(int uiIndex);

    bool flag(int bit) const { return (get(26) >> bit) & 1; }
    void setFlag(int bit, bool on);
    int padDownColor() const { return get(27) & 7; }
    int standby() const { return (get(27) >> 3) & 7; }
    void setPadDownColor(int v);
    void setStandby(int v);
    bool arpEnabled() const { return get(28) & 1; }
    void setArpEnabled(bool on);

    void setPadBank(int v) { set(2, uint8_t(v & 3)); }
    void setKnobBank(int v) { set(3, uint8_t(v & 3)); }
    void setPresetIndex(int v) { set(4, uint8_t(v & 7)); }
    void setPadCurve(int v) { set(5, uint8_t(v & 3)); }
    void setKeyCurve(int v) { set(6, uint8_t(v & 3)); }
    void setDivision(int v) { set(7, uint8_t(v & 7)); }
    void setGate(int uiIndex) { set(8, uint8_t(uiIndex + 1)); }
    void setSwing(int percent) { set(9, uint8_t(percent)); }
    void setAftertouchMode(int v) { set(10, uint8_t(v & 1)); }
    void setAftertouchDelay(int v) { set(11, uint8_t(v + 5)); }
    void setThreshold(int pad, int v)
    {
        if (pad >= 0 && pad < 8)
            set(12 + pad, uint8_t(v));
    }
    void setFullVelocity(int uiIndex) { set(20, uint8_t(uiIndex + 1)); }
    void setArpMode(int v) { set(21, uint8_t(v & 7)); }
    void setArpOctave(int v) { set(22, uint8_t(v & 3)); }
    void setScaleType(int v) { set(23, uint8_t(v)); }
    void setScaleRoot(int v) { set(24, uint8_t(v % 12)); }

    // Option labels copied from the Windows/Android builds.
    static QStringList chordTypes();
    static QStringList scaleTypes();
    static QStringList divisions();
    static QStringList arpModes();
    static QStringList standbyOptions();
    static QStringList padDownColors();
    static QStringList aftertouchModes();
    static QStringList swingValues();
    static QStringList smallNumbers(int count);

private:
    std::array<uint8_t, Size> m_data;
};
