#pragma once

#include <QByteArray>
#include <QString>
#include <array>
#include <cstdint>

// 755-byte JK-25 preset exactly as stored on the device and sent with cmd 0x58.
//
//   0   10  config: ModCh ModCC ModMin ModMax PitchBendCh PedalType PedalCh PedalCC
//                   PedalMin PedalMax
//   10  160 KnobData[4][8][5]   (group, knob, data)
//   170 128 PadData[4][8][4]
//   298 96  PadRGB[4][8][3]     (stored green, red, blue)
//   394 15  KeyData[3][5]
//   409 15  KeyLongData[3][5]
//   424 300 SysEx pool
//   724 1   KBCh
//   725 1   KBXPose   (signed)
//   726 1   KBOctave  (signed)
//   727 1   KBVelMin  (signed)
//   728 1   KBVelMax  (signed)
//   729 25  KBMCP[25]
//   754 1   CRC = ~sum(bytes 0..753) & 0xff
class Preset {
public:
    static constexpr int Size = 755;
    static constexpr int ConfigOffset = 0;
    static constexpr int KnobOffset = 10;
    static constexpr int PadOffset = 170;
    static constexpr int RgbOffset = 298;
    static constexpr int KeyOffset = 394;
    static constexpr int KeyLongOffset = 409;
    static constexpr int SysexOffset = 424;
    static constexpr int KbChOffset = 724;
    static constexpr int XposeOffset = 725;
    static constexpr int OctaveOffset = 726;
    static constexpr int VelMinOffset = 727;
    static constexpr int VelMaxOffset = 728;
    static constexpr int KbmcpOffset = 729;
    static constexpr int CrcOffset = 754;

    Preset();

    std::array<uint8_t, Size>& raw() { return m_data; }
    const std::array<uint8_t, Size>& raw() const { return m_data; }
    QByteArray bytes() const;
    bool setBytes(const QByteArray& data);

    uint8_t& at(int offset) { return m_data[size_t(offset)]; }
    uint8_t at(int offset) const { return m_data[size_t(offset)]; }

    uint8_t& config(int i) { return m_data[size_t(ConfigOffset + i)]; }
    uint8_t& knob(int group, int knob, int column)
    {
        return m_data[size_t(KnobOffset + (group * 8 + knob) * 5 + column)];
    }
    uint8_t knob(int group, int knob, int column) const
    {
        return m_data[size_t(KnobOffset + (group * 8 + knob) * 5 + column)];
    }
    uint8_t& pad(int group, int pad, int column)
    {
        return m_data[size_t(PadOffset + (group * 8 + pad) * 4 + column)];
    }
    uint8_t pad(int group, int pad, int column) const
    {
        return m_data[size_t(PadOffset + (group * 8 + pad) * 4 + column)];
    }
    uint8_t& padRgb(int group, int pad, int column)
    {
        return m_data[size_t(RgbOffset + (group * 8 + pad) * 3 + column)];
    }
    uint8_t padRgb(int group, int pad, int column) const
    {
        return m_data[size_t(RgbOffset + (group * 8 + pad) * 3 + column)];
    }
    uint8_t& key(int key, int column) { return m_data[size_t(KeyOffset + key * 5 + column)]; }
    uint8_t key(int key, int column) const
    {
        return m_data[size_t(KeyOffset + key * 5 + column)];
    }
    uint8_t& keyLong(int key, int column)
    {
        return m_data[size_t(KeyLongOffset + key * 5 + column)];
    }
    uint8_t keyLong(int key, int column) const
    {
        return m_data[size_t(KeyLongOffset + key * 5 + column)];
    }
    uint8_t& kbmcp(int key) { return m_data[size_t(KbmcpOffset + key)]; }
    uint8_t kbmcp(int key) const { return m_data[size_t(KbmcpOffset + key)]; }
    uint8_t& sysex(int i) { return m_data[size_t(SysexOffset + i)]; }
    uint8_t sysex(int i) const { return m_data[size_t(SysexOffset + i)]; }

    int kbCh() const { return at(KbChOffset); }
    int kbXpose() const { return int8_t(at(XposeOffset)); }
    int kbOctave() const { return int8_t(at(OctaveOffset)); }
    int kbVelMin() const { return int8_t(at(VelMinOffset)); }
    int kbVelMax() const { return int8_t(at(VelMaxOffset)); }
    void setKbSettings(int ch, int xpose, int octave, int velMin, int velMax);

    uint8_t computedCrc() const;
    void recomputeCrc() { at(CrcOffset) = computedCrc(); }

    QString toXml() const;
    bool fromXml(const QString& xml, QString* error);

    bool saveJk25(const QString& path, QString* error) const;
    bool loadJk25(const QString& path, QString* error);
    bool saveBin(const QString& path, QString* error) const;
    bool loadBin(const QString& path, QString* error);

private:
    std::array<uint8_t, Size> m_data;
};
