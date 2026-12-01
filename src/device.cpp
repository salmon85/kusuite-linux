#include "device.h"
#include "protocol.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QMetaObject>
#include <QTimer>
#include <algorithm>
#include <cstdio>

JK25Device::JK25Device(QObject* parent) : QObject(parent)
{
    connect(&m_io, &AlsaMidi::sysexReceived, this,
            [this](const QByteArray& frame) { emit frameReceived(frame); });
}

bool JK25Device::open(const MidiPortInfo& port, QString* error)
{
    if (!m_io.open(port, error))
        return false;
    m_info = DeviceInfo{};
    return true;
}

void JK25Device::close()
{
    m_io.close();
    m_info = DeviceInfo{};
}

void JK25Device::wait(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void JK25Device::sendFrame(uint8_t cmd, const QByteArray& payload, QString* error)
{
    const QByteArray frame = proto::buildFrame(cmd, payload);
    if (qEnvironmentVariableIsSet("KUSUITE_TRACE"))
        fprintf(stderr, "[trace] tx cmd=%02X len=%lld wire=%s\n", cmd, (long long)payload.size(),
                proto::hexDump(frame).toLocal8Bit().constData());
    emit frameSent(frame);
    m_io.sendSysex(frame, error);
}

QByteArray JK25Device::request(uint8_t cmd, const QByteArray& payload, int replyCmd,
                               int timeoutMs, bool* ok, QString* error)
{
    QByteArray result;
    bool done = false;

    QMetaObject::Connection conn = connect(
        &m_io, &AlsaMidi::sysexReceived, this, [&](const QByteArray& raw) {
            const proto::Frame f = proto::parseFrame(raw);
            if (qEnvironmentVariableIsSet("KUSUITE_TRACE"))
                fprintf(stderr, "[trace] rx wire=%lld cmd=%02X ok=%d err=%s\n", (long long)raw.size(),
                        f.cmdFlag, int(f.ok), f.error.toLocal8Bit().constData());
            if (!f.ok)
                return;
            if (f.cmdFlag == replyCmd) {
                result = f.payload;
                done = true;
            }
        });

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(&m_io, &AlsaMidi::sysexReceived, &loop, [&loop, &done]() {
        if (done)
            loop.quit();
    });

    QString sendError;
    sendFrame(cmd, payload, &sendError);
    if (!sendError.isEmpty()) {
        disconnect(conn);
        if (ok)
            *ok = false;
        if (error)
            *error = sendError;
        return {};
    }

    timer.start(timeoutMs);
    if (!done)
        loop.exec();
    disconnect(conn);

    if (!done) {
        if (ok)
            *ok = false;
        if (error)
            *error = QStringLiteral("no reply from device for command 0x%1")
                         .arg(cmd, 2, 16, QLatin1Char('0'));
        return {};
    }
    if (ok)
        *ok = true;
    return result;
}

bool JK25Device::handshake(QString* error)
{
    bool ok = false;
    // 0x12 with payload 01 tells the firmware an editor is attached.
    sendFrame(proto::cmd::Connect, QByteArray(1, char(0x01)), error);
    wait(120);

    const QByteArray payload =
        request(proto::cmd::Info, QByteArray(), proto::cmd::Info, 1500, &ok, error);
    if (!ok)
        return false;

    DeviceInfo info;
    if (payload.size() >= 1)
        info.id = quint8(payload.at(0));
    if (payload.size() >= 2) {
        QByteArray ver = payload.mid(1, 16);
        const int nul = ver.indexOf('\0');
        if (nul >= 0)
            ver.truncate(nul);
        info.version = QString::fromLatin1(ver);
    }
    if (payload.size() >= 18)
        info.versionByte = quint8(payload.at(17));
    info.valid = true;
    m_info = info;
    emit logLine(QStringLiteral("device %1 (id %2), firmware %3")
                     .arg(info.version)
                     .arg(info.id)
                     .arg(info.versionByte));
    return true;
}

bool JK25Device::readPreset(int slot, Preset* preset, QString* error)
{
    if (slot < 0 || slot > 7) {
        if (error)
            *error = QStringLiteral("slot must be 0..7");
        return false;
    }
    bool ok = false;
    const QByteArray payload =
        request(proto::cmd::ReadPreset, QByteArray(1, char(slot)), proto::cmd::ReadPreset, 3000,
                &ok, error);
    if (!ok)
        return false;
    if (payload.size() < Preset::Size + 1) {
        if (error)
            *error = QStringLiteral("short preset reply (%1 bytes)").arg(payload.size());
        return false;
    }
    if (quint8(payload.at(0)) != slot) {
        if (error)
            *error = QStringLiteral("device returned slot %1, asked for %2")
                         .arg(quint8(payload.at(0)))
                         .arg(slot);
        return false;
    }
    return preset->setBytes(payload.mid(1, Preset::Size));
}

bool JK25Device::readSettings(Settings30* settings, QString* error)
{
    bool ok = false;
    // The firmware answers the 0x66 query with a 0x50 settings block.
    const QByteArray payload = request(proto::cmd::GetSettings, QByteArray(),
                                       proto::cmd::WriteSettings, 2000, &ok, error);
    if (!ok)
        return false;
    if (!settings->fromBytes(payload)) {
        if (error)
            *error = QStringLiteral("short settings reply (%1 bytes)").arg(payload.size());
        return false;
    }
    return true;
}

bool JK25Device::writeSettings(const Settings30& settings, QString* error)
{
    // Settings writes are not acknowledged; give the firmware time to apply.
    sendFrame(proto::cmd::WriteSettings, settings.bytes(), error);
    wait(150);
    return error ? error->isEmpty() : true;
}

bool JK25Device::writePreset(int slot, const Preset& preset, QString* error)
{
    Preset out = preset;
    out.recomputeCrc();

    // The device program the currently selected preset slot, so select it first
    // through the settings block (verified on hardware: index byte 4 = slot).
    Settings30 settings;
    if (!readSettings(&settings, error))
        return false;
    const int previous = settings.presetIndex();
    settings.setPresetIndex(slot);
    if (!writeSettings(settings, error))
        return false;

    sendFrame(proto::cmd::WritePreset, out.bytes(), error);
    if (error && !error->isEmpty())
        return false;
    wait(350);

    bool ok = false;
    const QByteArray reply =
        request(proto::cmd::Commit, QByteArray(), proto::cmd::Commit, 2500, &ok, error);
    if (!ok)
        return false;
    const bool saved = !reply.isEmpty() && quint8(reply.at(0)) != 0;
    emit logLine(saved ? QStringLiteral("preset %1 saved").arg(slot + 1)
                       : QStringLiteral("device refused to save preset %1").arg(slot + 1));
    (void)previous;  // the selection stays on the saved slot, like the vendor app
    return saved;
}

bool JK25Device::sendPadColors(int bank, int padIndex, const Preset& preset, QString* error)
{
    QByteArray payload;
    payload.append(char(padIndex < 0 ? 0xff : (padIndex & 0x7f)));
    for (int pad = 0; pad < 8; ++pad)
        for (int c = 0; c < 3; ++c)
            payload.append(char(preset.padRgb(std::clamp(bank, 0, 3), pad, c)));
    sendFrame(proto::cmd::PadRgb, payload, error);
    return error ? error->isEmpty() : true;
}

bool JK25Device::factoryReset(QString* error)
{
    bool ok = false;
    const QByteArray reply =
        request(proto::cmd::FactoryReset, QByteArray(), proto::cmd::FactoryReset, 4000, &ok, error);
    if (!ok)
        return false;
    return !reply.isEmpty() && quint8(reply.at(0)) != 0;
}
