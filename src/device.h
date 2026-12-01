#pragma once

#include "alsamidi.h"
#include "preset.h"
#include "settings.h"

#include <QObject>
#include <QString>

struct DeviceInfo {
    int id = 0;
    QString version;
    int versionByte = 0;
    bool valid = false;
};

// Request/response session with a JK-25 over USB MIDI.
class JK25Device : public QObject {
    Q_OBJECT
public:
    explicit JK25Device(QObject* parent = nullptr);

    bool open(const MidiPortInfo& port, QString* error);
    void close();
    bool isOpen() const { return m_io.isOpen(); }

    bool handshake(QString* error);  // cmd 0x12 + device info
    DeviceInfo info() const { return m_info; }

    bool readPreset(int slot, Preset* preset, QString* error);
    bool writePreset(int slot, const Preset& preset, QString* error);
    bool readSettings(Settings30* settings, QString* error);
    bool writeSettings(const Settings30& settings, QString* error);
    bool factoryReset(QString* error);

    // Live (not persisted) pad colour push. padIndex 0..7, or -1 for all pads
    // in the bank. Payload is [index] + 24 bytes of the bank's stored G,R,B.
    bool sendPadColors(int bank, int padIndex, const Preset& preset, QString* error);

signals:
    void frameSent(const QByteArray& frame);
    void frameReceived(const QByteArray& frame);
    void logLine(const QString& text);

private:
    QByteArray request(uint8_t cmd, const QByteArray& payload, int replyCmd, int timeoutMs,
                       bool* ok, QString* error);
    void wait(int ms);
    void sendFrame(uint8_t cmd, const QByteArray& payload, QString* error);

    AlsaMidi m_io;
    DeviceInfo m_info;
};
