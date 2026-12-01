#include "alsamidi.h"

#include <QSocketNotifier>
#include <cstdio>

#include <cerrno>

AlsaMidi::AlsaMidi(QObject* parent) : QObject(parent) {}

AlsaMidi::~AlsaMidi() { close(); }

QList<MidiPortInfo> AlsaMidi::listPorts()
{
    QList<MidiPortInfo> out;
    snd_seq_t* seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, 0) < 0)
        return out;

    snd_seq_client_info_t* cinfo;
    snd_seq_port_info_t* pinfo;
    snd_seq_client_info_alloca(&cinfo);
    snd_seq_port_info_alloca(&pinfo);

    snd_seq_client_info_set_client(cinfo, -1);
    while (snd_seq_query_next_client(seq, cinfo) >= 0) {
        const int client = snd_seq_client_info_get_client(cinfo);
        if (client == 0)
            continue;
        snd_seq_port_info_set_client(pinfo, client);
        snd_seq_port_info_set_port(pinfo, -1);
        while (snd_seq_query_next_port(seq, pinfo) >= 0) {
            const unsigned caps = snd_seq_port_info_get_capability(pinfo);
            const unsigned type = snd_seq_port_info_get_type(pinfo);
            const bool canReceive = (caps & SND_SEQ_PORT_CAP_WRITE) &&
                                    (caps & SND_SEQ_PORT_CAP_SUBS_WRITE);
            const bool canSend = (caps & SND_SEQ_PORT_CAP_READ) &&
                                 (caps & SND_SEQ_PORT_CAP_SUBS_READ);
            if (!canReceive || !canSend)
                continue;
            if (!(type & SND_SEQ_PORT_TYPE_MIDI_GENERIC))
                continue;
            MidiPortInfo info;
            info.client = client;
            info.port = snd_seq_port_info_get_port(pinfo);
            info.clientName = QString::fromLocal8Bit(snd_seq_client_info_get_name(cinfo));
            info.portName = QString::fromLocal8Bit(snd_seq_port_info_get_name(pinfo));
            out.append(info);
        }
    }
    snd_seq_close(seq);
    return out;
}

QString AlsaMidi::defaultPortName()
{
    const QList<MidiPortInfo> ports = listPorts();
    // The JK-25 exposes three MIDI ports; the editor protocol lives on "MIDI 3".
    int bestScore = -1;
    QString best;
    for (const MidiPortInfo& p : ports) {
        int score = 0;
        if (p.clientName.contains(QStringLiteral("JK-25"), Qt::CaseInsensitive) ||
            p.clientName.contains(QStringLiteral("JK25"), Qt::CaseInsensitive) ||
            p.clientName.contains(QStringLiteral("MK25"), Qt::CaseInsensitive))
            score += 100;
        if (p.portName.contains(QStringLiteral("MIDI 3")) ||
            p.portName.contains(QStringLiteral("MIDI-03")) ||
            p.portName.contains(QStringLiteral("MIDI3")))
            score += 50;
        if (p.portName.endsWith(QStringLiteral("3")))
            score += 10;
        if (p.client == 14)
            score -= 50;  // Midi Through
        if (score > bestScore) {
            bestScore = score;
            best = p.display();
        }
    }
    return bestScore > 0 ? best : QString();
}

bool AlsaMidi::open(const MidiPortInfo& device, QString* error)
{
    close();

    if (snd_seq_open(&m_seq, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) {
        if (error)
            *error = QStringLiteral("cannot open ALSA sequencer: %1").arg(snd_strerror(errno));
        m_seq = nullptr;
        return false;
    }
    snd_seq_set_client_name(m_seq, "KuSuite");

    m_port = snd_seq_create_simple_port(
        m_seq, "KuSuite",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_READ |
            SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (m_port < 0) {
        if (error)
            *error = QStringLiteral("cannot create ALSA port: %1").arg(snd_strerror(errno));
        close();
        return false;
    }

    // Subscribe both directions: we play into the device and listen to it.
    if (snd_seq_connect_to(m_seq, m_port, device.client, device.port) < 0) {
        if (error)
            *error = QStringLiteral("cannot connect to %1:%2: %3")
                         .arg(device.client)
                         .arg(device.port)
                         .arg(snd_strerror(errno));
        close();
        return false;
    }
    if (snd_seq_connect_from(m_seq, m_port, device.client, device.port) < 0) {
        if (error)
            *error = QStringLiteral("cannot subscribe to %1:%2: %3")
                         .arg(device.client)
                         .arg(device.port)
                         .arg(snd_strerror(errno));
        close();
        return false;
    }

    snd_seq_nonblock(m_seq, 1);

    struct pollfd pfds[8];
    const int n = snd_seq_poll_descriptors(m_seq, pfds, 8, POLLIN);
    if (n <= 0) {
        if (error)
            *error = QStringLiteral("ALSA sequencer has no poll descriptor");
        close();
        return false;
    }
    m_notifier = new QSocketNotifier(pfds[0].fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &AlsaMidi::onActivity);
    return true;
}

void AlsaMidi::close()
{
    if (m_notifier) {
        m_notifier->setEnabled(false);
        m_notifier->deleteLater();
        m_notifier = nullptr;
    }
    if (m_seq) {
        snd_seq_close(m_seq);
        m_seq = nullptr;
    }
    m_port = -1;
    m_rx.clear();
}

bool AlsaMidi::sendSysex(const QByteArray& data, QString* error)
{
    if (!m_seq) {
        if (error)
            *error = QStringLiteral("MIDI port is not open");
        return false;
    }
    snd_seq_event_t ev;
    snd_seq_ev_clear(&ev);
    snd_seq_ev_set_source(&ev, m_port);
    snd_seq_ev_set_subs(&ev);
    snd_seq_ev_set_direct(&ev);
    snd_seq_ev_set_sysex(&ev, unsigned(data.size()), const_cast<char*>(data.constData()));
    const int rc = snd_seq_event_output_direct(m_seq, &ev);
    if (rc < 0) {
        if (error)
            *error = QStringLiteral("ALSA send failed: %1").arg(snd_strerror(rc));
        return false;
    }
    return true;
}

void AlsaMidi::onActivity()
{
    if (!m_seq)
        return;
    snd_seq_event_t* ev = nullptr;
    while (snd_seq_event_input(m_seq, &ev) >= 0) {
        if (!ev)
            continue;
        if (ev->type == SND_SEQ_EVENT_SYSEX) {
            const char* p = static_cast<const char*>(ev->data.ext.ptr);
            const unsigned len = ev->data.ext.len;
            if (!p || len == 0)
                continue;
            if (qEnvironmentVariableIsSet("KUSUITE_TRACE"))
                fprintf(stderr, "[trace] event sysex len=%u first=%02X last=%02X\n", len,
                        quint8(p[0]), quint8(p[len - 1]));
            m_rx.append(p, int(len));
            // A frame is complete when it ends with 0xF7 and starts with 0xF0.
            while (!m_rx.isEmpty()) {
                const int start = m_rx.indexOf(char(0xf0));
                if (start < 0) {
                    m_rx.clear();
                    break;
                }
                if (start > 0)
                    m_rx.remove(0, start);
                const int end = m_rx.indexOf(char(0xf7), 1);
                if (end < 0)
                    break;
                const QByteArray frame = m_rx.left(end + 1);
                m_rx.remove(0, end + 1);
                emit sysexReceived(frame);
            }
        }
    }
}
