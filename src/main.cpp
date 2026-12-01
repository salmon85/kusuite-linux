#include "alsamidi.h"
#include "device.h"
#include "mainwindow.h"
#include "preset.h"
#include "protocol.h"
#include "settings.h"
#include "theme.h"

#include <QApplication>
#include <QFile>
#include <QRgb>
#include <QTextStream>

#include <cstdio>

namespace {

int usage()
{
    QTextStream out(stdout);
    out << "KuSuite — JAMJUM USB-MIDI keyboard editor\n\n"
           "  kusuite                       start the editor GUI\n"
           "  kusuite --list                list ALSA MIDI ports\n"
           "  kusuite --info [--port P]     query device id / firmware\n"
           "  kusuite --dump SLOT FILE      read preset slot 0..7 to FILE (.bin)\n"
           "  kusuite --restore SLOT FILE   write FILE to slot 0..7 and commit\n"
           "  kusuite --settings [--port P] print the 30-byte settings block\n"
           "  kusuite --write-settings HEX   write 30 hex bytes back verbatim\n"
           "  kusuite --live-color PAD RRGGBB  push one pad colour without saving\n"
           "  kusuite --xml FILE.jk25       print the preset XML\n"
           "  kusuite --convert IN OUT      convert .jk25 <-> raw .bin\n"
           "  kusuite --selftest [--port P] read-only check of info/settings/preset\n";
    return 0;
}

MidiPortInfo resolvePort(const QString& wanted)
{
    const QList<MidiPortInfo> ports = AlsaMidi::listPorts();
    if (!wanted.isEmpty()) {
        for (const MidiPortInfo& p : ports)
            if (p.display() == wanted || p.portName == wanted || p.clientName == wanted)
                return p;
        return {};
    }
    const QString preferred = AlsaMidi::defaultPortName();
    for (const MidiPortInfo& p : ports)
        if (p.display() == preferred)
            return p;
    return {};
}

int cli(int argc, char** argv)
{
    QTextStream out(stdout);
    QTextStream err(stderr);
    QString portArg;
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--port") && i + 1 < argc)
            portArg = QString::fromLocal8Bit(argv[++i]);
    }

    const QString command = QString::fromLocal8Bit(argv[1]);

    if (command == QStringLiteral("--help") || command == QStringLiteral("-h"))
        return usage();

    if (command == QStringLiteral("--list")) {
        for (const MidiPortInfo& p : AlsaMidi::listPorts())
            out << p.display() << "\n";
        return 0;
    }

    if (command == QStringLiteral("--xml") || command == QStringLiteral("--convert")) {
        if (argc < 3)
            return usage();
        Preset preset;
        QString error;
        const QString in = QString::fromLocal8Bit(argv[2]);
        const bool ok = in.endsWith(QStringLiteral(".bin"), Qt::CaseInsensitive)
                            ? preset.loadBin(in, &error)
                            : preset.loadJk25(in, &error);
        if (!ok) {
            err << "load failed: " << error << "\n";
            return 1;
        }
        if (command == QStringLiteral("--xml")) {
            out << preset.toXml();
            return 0;
        }
        if (argc < 4)
            return usage();
        const QString dest = QString::fromLocal8Bit(argv[3]);
        if (dest.endsWith(QStringLiteral(".bin"), Qt::CaseInsensitive))
            preset.saveBin(dest, &error);
        else
            preset.saveJk25(dest, &error);
        if (!error.isEmpty()) {
            err << error << "\n";
            return 1;
        }
        out << "wrote " << dest << "\n";
        return 0;
    }

    // Everything below needs a device.
    const MidiPortInfo port = resolvePort(portArg);
    if (port.client < 0) {
        err << "no matching MIDI port (use --list)\n";
        return 1;
    }
    JK25Device device;
    QString error;
    if (!device.open(port, &error)) {
        err << error << "\n";
        return 1;
    }
    if (!device.handshake(&error)) {
        err << error << "\n";
        return 1;
    }
    const DeviceInfo info = device.info();

    if (command == QStringLiteral("--info")) {
        out << "device: " << info.version << " (id " << info.id << ", version byte "
            << info.versionByte << ")\n";
        return 0;
    }

    if (command == QStringLiteral("--settings")) {
        Settings30 settings;
        if (!device.readSettings(&settings, &error)) {
            err << error << "\n";
            return 1;
        }
        out << proto::hexDump(settings.bytes()) << "\n"
            << "tempo=" << settings.tempo() << " padBank=" << settings.padBank() + 1
            << " knobBank=" << settings.knobBank() + 1 << " preset=" << settings.presetIndex() + 1
            << " padCurve=" << settings.padCurve() + 1 << " keyCurve=" << settings.keyCurve() + 1
            << " division=" << settings.division() << " gate=" << settings.gate() + 1
            << " swing=" << settings.swing() << "\n";
        return 0;
    }

    if (command == QStringLiteral("--live-color")) {
        if (argc < 4)
            return usage();
        bool okPad = false, okColour = false;
        const int pad = QString::fromLocal8Bit(argv[2]).toInt(&okPad);
        const QString hex = QString::fromLocal8Bit(argv[3]);
        const QRgb rgb = hex.length() == 6 ? QRgb(hex.toUInt(&okColour, 16)) : 0;
        if (!okPad || pad < 0 || pad > 7 || !okColour) {
            err << "usage: --live-color PAD RRGGBB\n";
            return 1;
        }
        Settings30 settings;
        Preset preset;
        if (!device.readSettings(&settings, &error) ||
            !device.readPreset(settings.presetIndex(), &preset, &error)) {
            err << error << "\n";
            return 1;
        }
        const int bank = settings.padBank();
        preset.padRgb(bank, pad, 0) = uint8_t(qGreen(rgb));
        preset.padRgb(bank, pad, 1) = uint8_t(qRed(rgb));
        preset.padRgb(bank, pad, 2) = uint8_t(qBlue(rgb));
        if (!device.sendPadColors(bank, pad, preset, &error)) {
            err << error << "\n";
            return 1;
        }
        out << "live colour sent to pad " << pad + 1 << " bank " << bank + 1
            << " (not stored; Save to device persists it)\n";
        return 0;
    }

    if (command == QStringLiteral("--write-settings")) {
        if (argc < 3)
            return usage();
        Settings30 settings;
        if (!settings.fromBytes(QByteArray::fromHex(QByteArray(argv[2])))) {
            err << "expected 30 hex bytes\n";
            return 1;
        }
        if (!device.writeSettings(settings, &error)) {
            err << error << "\n";
            return 1;
        }
        out << "settings written\n";
        return 0;
    }

    if (command == QStringLiteral("--dump")) {
        if (argc < 4)
            return usage();
        const int slot = QString::fromLocal8Bit(argv[2]).toInt();
        Preset preset;
        if (!device.readPreset(slot, &preset, &error)) {
            err << error << "\n";
            return 1;
        }
        const QString dest = QString::fromLocal8Bit(argv[3]);
        if (!preset.saveBin(dest, &error)) {
            err << error << "\n";
            return 1;
        }
        out << "slot " << slot << " -> " << dest << " (crc "
            << QStringLiteral("0x%1").arg(preset.at(Preset::CrcOffset), 2, 16, QLatin1Char('0'))
            << ")\n";
        return 0;
    }

    if (command == QStringLiteral("--restore")) {
        if (argc < 4)
            return usage();
        const int slot = QString::fromLocal8Bit(argv[2]).toInt();
        Preset preset;
        if (!preset.loadBin(QString::fromLocal8Bit(argv[3]), &error)) {
            err << error << "\n";
            return 1;
        }
        if (!device.writePreset(slot, preset, &error)) {
            err << error << "\n";
            return 1;
        }
        out << "slot " << slot << " written and committed\n";
        return 0;
    }

    if (command == QStringLiteral("--selftest")) {
        Settings30 settings;
        Preset preset;
        if (!device.readSettings(&settings, &error)) {
            err << "settings: " << error << "\n";
            return 1;
        }
        if (!device.readPreset(settings.presetIndex(), &preset, &error)) {
            err << "preset: " << error << "\n";
            return 1;
        }
        out << "info ok: " << info.version << " id " << info.id << "\n"
            << "settings ok: " << settings.bytes().size() << " bytes\n"
            << "preset ok: slot " << settings.presetIndex() + 1 << ", crc "
            << QStringLiteral("0x%1").arg(preset.at(Preset::CrcOffset), 2, 16, QLatin1Char('0'))
            << "\n";
        return 0;
    }

    return usage();
}

}  // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("KuSuite"));
    QApplication::setApplicationVersion(QStringLiteral("1.0"));
    applyDarkTheme(app);

    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--smoke")) {
        MainWindow window;
        QTextStream(stdout) << window.testConnection() << "\n";
        return 0;
    }

    if (argc > 1 && QString::fromLocal8Bit(argv[1]) == QStringLiteral("--screenshot")) {
        qputenv("KUSUITE_NO_AUTOCONNECT", "1");
        MainWindow window;
        window.show();
        QApplication::processEvents();
        if (argc > 3 && QString::fromLocal8Bit(argv[3]) == QStringLiteral("live")) {
            const QString report = window.testConnection();
            QTextStream(stdout) << report << "\n";
            QApplication::processEvents();
        }
        if (argc > 4 && QString::fromLocal8Bit(argv[4]) == QStringLiteral("controls"))
            window.showPage(1);
        const QString path = argc > 2 ? QString::fromLocal8Bit(argv[2])
                                      : QStringLiteral("/tmp/kusuite.png");
        QApplication::processEvents();
        const bool ok = window.grab().save(path);
        QTextStream(stdout) << (ok ? "wrote " : "failed to write ") << path << "\n";
        return ok ? 0 : 1;
    }

    if (argc > 1)
        return cli(argc, argv);

    MainWindow window;
    window.show();
    return app.exec();
}
