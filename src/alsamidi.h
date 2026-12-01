#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

#include <alsa/asoundlib.h>

class QSocketNotifier;

struct MidiPortInfo {
    int client = -1;
    int port = -1;
    QString clientName;
    QString portName;

    QString display() const
    {
        return QStringLiteral("%1:%2  %3 / %4").arg(client).arg(port).arg(clientName, portName);
    }
};

// Duplex ALSA-sequencer MIDI port used to talk SysEx to the keyboard.
class AlsaMidi : public QObject {
    Q_OBJECT
public:
    explicit AlsaMidi(QObject* parent = nullptr);
    ~AlsaMidi() override;

    static QList<MidiPortInfo> listPorts();
    static QString defaultPortName();

    bool open(const MidiPortInfo& device, QString* error);
    void close();
    bool isOpen() const { return m_seq != nullptr; }

    bool sendSysex(const QByteArray& data, QString* error);

signals:
    void sysexReceived(const QByteArray& data);
    void errorOccurred(const QString& message);

private slots:
    void onActivity();

private:
    snd_seq_t* m_seq = nullptr;
    int m_port = -1;
    QSocketNotifier* m_notifier = nullptr;
    QByteArray m_rx;
};
