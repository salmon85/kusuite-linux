#pragma once

#include <QByteArray>
#include <QString>
#include <cstdint>

namespace proto {

// JK-25 SysEx framing (recovered from KuSuite 5.4 and verified on hardware):
//   F0 <8->7 bit packed body> F7
//   body = 78 59 <cmd> <len:24 LE> <payload...> <chk>
//   chk  = ~sum(payload) & 0xff
constexpr uint8_t kMagic0 = 0x78;
constexpr uint8_t kMagic1 = 0x59;

namespace cmd {
constexpr uint8_t Info          = 0x11;  // query device info
constexpr uint8_t Connect       = 0x12;  // connect type (payload {1})
constexpr uint8_t GetSettings   = 0x66;  // request settings, reply arrives as cmd 0x50
constexpr uint8_t WriteSettings = 0x50;  // 30-byte settings block
constexpr uint8_t ReadPreset    = 0x67;  // payload {slot}, reply {slot}+755 bytes
constexpr uint8_t WritePreset   = 0x58;  // 755-byte preset, NOT acknowledged
constexpr uint8_t Commit        = 0x68;  // flush to flash, reply payload 01 = ok
constexpr uint8_t FactoryReset  = 0x70;  // reply payload non-zero = ok
constexpr uint8_t PadRgb        = 0x51;  // live pad colours: [pad] + 8 x [G,R,B]
constexpr uint8_t SlideKeybed   = 0x22;  // 30-byte slide/pedal + keybed block
constexpr uint8_t Keybed        = 0x21;
}  // namespace cmd

struct Frame {
    bool ok = false;
    uint8_t cmdFlag = 0;
    QByteArray payload;
    QString error;
};

QByteArray pack8to7(const QByteArray& in);
QByteArray unpack7to8(const QByteArray& in);

QByteArray buildFrame(uint8_t cmdFlag, const QByteArray& payload);
Frame parseFrame(const QByteArray& sysex);

QString hexDump(const QByteArray& data);

}  // namespace proto
