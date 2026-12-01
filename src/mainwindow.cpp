#include "mainwindow.h"
#include "controldialog.h"
#include "protocol.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTime>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {

QString colourStyle(int r, int g, int b)
{
    const bool light = (r + g + b) > 420;
    return QStringLiteral(
               "QPushButton{background:qradialgradient(cx:0.5,cy:0.5,radius:0.8,fx:0.5,fy:0.5,"
               "stop:0 rgb(%1,%2,%3),stop:1 rgba(%1,%2,%3,80));"
               "color:%4;border:2px solid palette(mid);border-radius:10px;"
               "font-weight:600;}")
        .arg(r)
        .arg(g)
        .arg(b)
        .arg(light ? QStringLiteral("#111") : QStringLiteral("#fff"));
}

QComboBox* makeCombo(const QStringList& items, QWidget* parent)
{
    auto* c = new QComboBox(parent);
    c->addItems(items);
    return c;
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QDialog(parent)
{
    m_dev = new JK25Device(this);
    m_settingsTimer = new QTimer(this);
    m_settingsTimer->setSingleShot(true);
    m_settingsTimer->setInterval(300);

    buildUi();
    wireSignals();
    refreshPorts();
    updateFromPreset();
    updateFromSettings();

    // The vendor app picks the keyboard up automatically; do the same when a
    // keyboard port is already present (opt out with KUSUITE_NO_AUTOCONNECT=1).
    if (!qEnvironmentVariableIsSet("KUSUITE_NO_AUTOCONNECT") &&
        !AlsaMidi::defaultPortName().isEmpty()) {
        QTimer::singleShot(250, this, [this]() {
            if (!m_dev->isOpen())
                connectDevice();
        });
    }
}

QString MainWindow::testConnection()
{
    const QString preferred = AlsaMidi::defaultPortName();
    MidiPortInfo target;
    for (const MidiPortInfo& p : AlsaMidi::listPorts())
        if (p.display() == preferred)
            target = p;
    if (target.client < 0)
        return QStringLiteral("no keyboard MIDI port found");
    QString error;
    if (!m_dev->open(target, &error))
        return QStringLiteral("open: %1").arg(error);
    if (!m_dev->handshake(&error))
        return QStringLiteral("handshake: %1").arg(error);
    if (!m_dev->readSettings(&m_settings, &error))
        return QStringLiteral("settings: %1").arg(error);
    const int slot = std::clamp(m_settings.presetIndex(), 0, 7);
    if (!m_dev->readPreset(slot, &m_preset, &error))
        return QStringLiteral("preset: %1").arg(error);
    setConnected(true);
    selectSlot(slot, false);
    updateFromSettings();
    updateFromPreset();
    return QStringLiteral("connected: %1 id %2, slot %3, crc 0x%4, tempo %5, padCurve %6")
        .arg(m_dev->info().version)
        .arg(m_dev->info().id)
        .arg(slot + 1)
        .arg(m_preset.at(Preset::CrcOffset), 2, 16, QLatin1Char('0'))
        .arg(m_settings.tempo())
        .arg(m_settings.padCurve() + 1);
}

void MainWindow::showPage(int index)
{
    m_pages->setCurrentIndex(index);
    m_globalTab->setChecked(index == 0);
    m_controlsTab->setChecked(index == 1);
}

void MainWindow::buildUi()
{
    setObjectName(QStringLiteral("KuSuiteWindow"));
    setWindowTitle(QStringLiteral("KuSuite"));
    resize(957, 840);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 14, 18, 14);
    outer->setSpacing(10);

    buildToolbar(outer);

    m_pages = new QStackedWidget(this);
    outer->addWidget(m_pages, 1);
    buildGlobalPage();
    buildControlsPage();

    auto* footer = new QHBoxLayout;
    m_deviceInfo = new QLabel(tr("Not connected"), this);
    footer->addWidget(m_deviceInfo);
    footer->addStretch();
    auto* hint = new QLabel(tr("USB MIDI · no Wine"), this);
    hint->setStyleSheet(QStringLiteral("font-size:12px;"));
    footer->addWidget(hint);
    outer->addLayout(footer);
}

void MainWindow::buildToolbar(QVBoxLayout* outer)
{
    auto* top = new QHBoxLayout;
    auto* title = new QLabel(QStringLiteral("KuSuite"), this);
    title->setStyleSheet(QStringLiteral("font-size:20px;font-weight:700;"));
    top->addWidget(title);
    top->addStretch();

    auto addButton = [this, top](const QString& text, const QString& tip) {
        auto* b = new QPushButton(text, this);
        b->setToolTip(tip);
        top->addWidget(b);
        return b;
    };
    auto* load = addButton(tr("Load Preset"), tr("Load preset file"));
    auto* save = addButton(tr("Save Preset"), tr("Save current preset to a file"));
    auto* slide = addButton(tr("Slide / Pedal"), tr("Mod wheel, pitch bend and pedal mapping"));
    auto* keybed = addButton(tr("Keybed"), tr("Keybed channel, transpose, octave and velocity"));
    auto* calib = addButton(tr("Pad Calibration"), tr("Per-pad threshold values"));
    auto* reset = addButton(tr("Factory Reset"), tr("Revert the device to factory settings"));
    auto* firmware = addButton(tr("Firmware"), tr("Firmware update"));
    auto* video = addButton(tr("Video"), tr("Open the vendor tutorial video"));
    outer->addLayout(top);

    connect(load, &QPushButton::clicked, this, &MainWindow::loadPresetFile);
    connect(save, &QPushButton::clicked, this, &MainWindow::savePresetFile);
    connect(slide, &QPushButton::clicked, this, &MainWindow::editSlide);
    connect(keybed, &QPushButton::clicked, this, &MainWindow::editKeybed);
    connect(calib, &QPushButton::clicked, this, &MainWindow::padCalibration);
    connect(reset, &QPushButton::clicked, this, &MainWindow::factoryReset);
    connect(video, &QPushButton::clicked, this, &MainWindow::openVideo);
    connect(firmware, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(
            this, tr("Firmware upgrade"),
            tr("Firmware flashes over the JieLi USB bootloader and needs the vendor's\n"
               "jl_firmware_upgrade library, which has no Linux build.\n\n"
               "Use the official Windows or Android app for firmware updates.\n"
               "Preset editing works fully here."));
    });

    auto* slotRow = new QHBoxLayout;
    auto* slotsLabel = new QLabel(tr("Preset"), this);
    slotRow->addWidget(slotsLabel);
    for (int i = 0; i < 8; ++i) {
        auto* b = new QPushButton(QString::number(i + 1), this);
        b->setCheckable(true);
        b->setFixedWidth(44);
        m_slotButtons[i] = b;
        slotRow->addWidget(b);
    }
    auto* saveDevice = new QPushButton(tr("Save to device"), this);
    saveDevice->setObjectName(QStringLiteral("primaryButton"));
    slotRow->addWidget(saveDevice);
    auto* readDevice = new QPushButton(tr("Read"), this);
    readDevice->setToolTip(tr("Re-read the selected preset from the device"));
    slotRow->addWidget(readDevice);
    slotRow->addStretch();

    auto* portLabel = new QLabel(tr("MIDI port"), this);
    slotRow->addWidget(portLabel);
    m_port = new QComboBox(this);
    m_port->setMinimumWidth(300);
    slotRow->addWidget(m_port);
    auto* refresh = new QPushButton(tr("↻"), this);
    refresh->setFixedWidth(36);
    slotRow->addWidget(refresh);
    m_connect = new QPushButton(tr("Connect"), this);
    slotRow->addWidget(m_connect);
    m_status = new QLabel(tr("offline"), this);
    m_status->setStyleSheet(QStringLiteral("color:#ff6b6b;font-weight:600;"));
    slotRow->addWidget(m_status);
    outer->addLayout(slotRow);

    connect(refresh, &QPushButton::clicked, this, &MainWindow::refreshPorts);
    connect(m_connect, &QPushButton::clicked, this, &MainWindow::connectDevice);
    connect(saveDevice, &QPushButton::clicked, this, &MainWindow::saveToDevice);
    connect(readDevice, &QPushButton::clicked, this, &MainWindow::readPresetFromDevice);
    for (int i = 0; i < 8; ++i)
        connect(m_slotButtons[i], &QPushButton::clicked, this, [this, i]() { selectSlot(i, true); });

    auto* tabs = new QHBoxLayout;
    m_globalTab = new QPushButton(tr("Global"), this);
    m_controlsTab = new QPushButton(tr("Controls"), this);
    for (auto* b : {m_globalTab, m_controlsTab}) {
        b->setCheckable(true);
        tabs->addWidget(b);
    }
    m_globalTab->setChecked(true);
    tabs->addStretch();
    outer->addLayout(tabs);

    connect(m_globalTab, &QPushButton::clicked, this, [this]() {
        m_globalTab->setChecked(true);
        m_controlsTab->setChecked(false);
        m_pages->setCurrentIndex(0);
    });
    connect(m_controlsTab, &QPushButton::clicked, this, [this]() {
        m_controlsTab->setChecked(true);
        m_globalTab->setChecked(false);
        m_pages->setCurrentIndex(1);
    });
}

void MainWindow::buildGlobalPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);

    auto* setting = new QGroupBox(tr("Setting"), page);
    auto* settingRow = new QHBoxLayout(setting);

    auto* toggles = new QVBoxLayout;
    m_eco = new QCheckBox(tr("ECO Mode"), this);
    m_dark = new QCheckBox(tr("Dark Mode"), this);
    m_daw = new QCheckBox(tr("DAW SYNC (Ext Clock)"), this);
    m_splash = new QCheckBox(tr("Splash Show Battery"), this);
    m_ble = new QCheckBox(tr("BLE MIDI Switch"), this);
    m_lowBatt = new QCheckBox(tr("Low Battery Indicator"), this);
    for (auto* b : {m_eco, m_dark, m_daw, m_splash, m_ble, m_lowBatt})
        toggles->addWidget(b);
    toggles->addStretch();
    settingRow->addLayout(toggles);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(8);
    auto addComboRow = [this, grid](int row, const QString& label, QComboBox* combo) {
        grid->addWidget(new QLabel(label, this), row, 0);
        grid->addWidget(combo, row, 1);
    };
    m_standby = makeCombo(Settings30::standbyOptions(), this);
    addComboRow(0, tr("Auto standby"), m_standby);
    m_padCurve = makeCombo(Settings30::smallNumbers(4), this);
    addComboRow(1, tr("PadCurv"), m_padCurve);
    m_keyCurve = makeCombo(Settings30::smallNumbers(4), this);
    addComboRow(2, tr("KeyCurv"), m_keyCurve);
    m_atDelay = makeCombo(Settings30::smallNumbers(4), this);
    addComboRow(3, tr("After Touch Delay"), m_atDelay);
    m_atMode = makeCombo(Settings30::aftertouchModes(), this);
    addComboRow(4, tr("After Touch Mode"), m_atMode);
    m_fullVel = makeCombo(Settings30::smallNumbers(4), this);
    addComboRow(5, tr("Full Level Velocity"), m_fullVel);
    grid->setColumnStretch(1, 1);
    settingRow->addLayout(grid);

    auto* misc = new QVBoxLayout;
    m_aftertouch = new QCheckBox(tr("After Touch"), this);
    m_fullLevel = new QCheckBox(tr("Full Level"), this);
    misc->addWidget(m_aftertouch);
    misc->addWidget(m_fullLevel);
    misc->addSpacing(6);
    misc->addWidget(new QLabel(tr("Pad Down Color"), this));
    m_padColor = makeCombo(Settings30::padDownColors(), this);
    misc->addWidget(m_padColor);
    misc->addStretch();
    settingRow->addLayout(misc);

    layout->addWidget(setting);

    auto* chord = new QGroupBox(tr("Chord / Scale / ARP"), page);
    auto* cgrid = new QGridLayout(chord);
    cgrid->setHorizontalSpacing(18);
    cgrid->setVerticalSpacing(8);

    auto addChordRow = [this, cgrid](int row, int col, const QString& label, QComboBox* combo) {
        cgrid->addWidget(new QLabel(label, this), row, col);
        cgrid->addWidget(combo, row, col + 1);
    };

    m_arp = new QCheckBox(tr("ARP Latch"), this);
    cgrid->addWidget(m_arp, 0, 0, 1, 2);

    m_chord = makeCombo(Settings30::chordTypes(), this);
    addChordRow(0, 2, tr("Chord Type"), m_chord);
    m_scale = makeCombo(Settings30::scaleTypes(), this);
    addChordRow(1, 2, tr("Scale Type"), m_scale);
    m_division = makeCombo(Settings30::divisions(), this);
    addChordRow(2, 2, tr("Division"), m_division);
    m_gate = makeCombo(Settings30::smallNumbers(8), this);
    addChordRow(3, 2, tr("Gate"), m_gate);

    m_arpMode = makeCombo(Settings30::arpModes(), this);
    addChordRow(0, 4, tr("Arp Mode"), m_arpMode);
    m_arpOct = makeCombo(Settings30::smallNumbers(4), this);
    addChordRow(1, 4, tr("ARP Octave"), m_arpOct);
    static const QStringList roots = {"C",  "C#", "D",  "D#", "E",  "F",
                                      "F#", "G",  "G#", "A",  "A#", "B"};
    m_root = makeCombo(roots, this);
    addChordRow(2, 4, tr("Scale Root"), m_root);
    m_swing = makeCombo(Settings30::swingValues(), this);
    addChordRow(3, 4, tr("Swing"), m_swing);

    m_tempo = new QSpinBox(this);
    m_tempo->setRange(30, 300);
    m_tempo->setSuffix(tr(" BPM"));
    cgrid->addWidget(new QLabel(tr("Tempo"), this), 4, 0);
    cgrid->addWidget(m_tempo, 4, 1);

    layout->addWidget(chord);
    layout->addStretch();

    m_pages->addWidget(page);
}

void MainWindow::buildControlsPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);

    auto* banks = new QHBoxLayout;
    banks->addWidget(new QLabel(tr("KNOB BANK"), this));
    m_knobBank = makeCombo(Settings30::smallNumbers(4), this);
    banks->addWidget(m_knobBank);
    banks->addSpacing(18);
    banks->addWidget(new QLabel(tr("PAD BANK"), this));
    m_padBank = makeCombo(Settings30::smallNumbers(4), this);
    banks->addWidget(m_padBank);
    banks->addSpacing(18);
    banks->addWidget(new QLabel(tr("Key mode"), this));
    m_keyMode = makeCombo({tr("Press"), tr("Long press")}, this);
    banks->addWidget(m_keyMode);
    banks->addStretch();
    layout->addLayout(banks);

    auto* knobs = new QHBoxLayout;
    for (int i = 0; i < 8; ++i) {
        auto* b = new QPushButton(QStringLiteral("K%1").arg(i + 1), this);
        b->setMinimumSize(108, 72);
        b->setStyleSheet(QStringLiteral("font-size:13px;"));
        b->setToolTip(tr("Knob %1 – click to edit").arg(i + 1));
        m_knobs[i] = b;
        knobs->addWidget(b);
    }
    layout->addLayout(knobs);

    auto* keys = new QHBoxLayout;
    keys->addWidget(new QLabel(tr("Keyboard zones"), this));
    for (int i = 0; i < 3; ++i) {
        auto* b = new QPushButton(QStringLiteral("KEY %1").arg(i + 1), this);
        b->setMinimumHeight(52);
        m_keys[i] = b;
        keys->addWidget(b);
    }
    keys->addStretch();
    layout->addLayout(keys);

    auto* pads = new QGridLayout;
    pads->setSpacing(10);
    for (int col = 0; col < 4; ++col)
        pads->setColumnStretch(col, 1);
    static const int order[8] = {5, 6, 7, 8, 1, 2, 3, 4};  // top row PAD5..8, bottom PAD1..4
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 4; ++col) {
            const int number = order[row * 4 + col];
            auto* b = new QPushButton(QStringLiteral("PAD%1").arg(number), this);
            b->setMinimumSize(165, 96);
            b->setStyleSheet(QStringLiteral("font-size:13px;"));
            m_pads[number - 1] = b;
            pads->addWidget(b, row, col);
        }
    }
    layout->addLayout(pads);

    auto* logRow = new QHBoxLayout;
    m_log = new QListWidget(this);
    m_log->setObjectName(QStringLiteral("logView"));
    m_log->setMinimumHeight(140);
    logRow->addWidget(m_log, 1);
    auto* clear = new QPushButton(tr("Clear"), this);
    clear->setFixedWidth(90);
    logRow->addWidget(clear);
    connect(clear, &QPushButton::clicked, m_log, &QListWidget::clear);
    layout->addLayout(logRow);

    m_pages->addWidget(page);

    for (int i = 0; i < 8; ++i) {
        connect(m_knobs[i], &QPushButton::clicked, this, [this, i]() { editKnob(i); });
        connect(m_pads[i], &QPushButton::clicked, this, [this, i]() { editPad(i); });
    }
    for (int i = 0; i < 3; ++i)
        connect(m_keys[i], &QPushButton::clicked, this, [this, i]() { editKey(i); });
}

void MainWindow::wireSignals()
{
    connect(m_settingsTimer, &QTimer::timeout, this, &MainWindow::writeSettingsNow);

    // Every widget writes only its own field into the raw settings block, so
    // bytes we cannot decode yet (pad thresholds, unknown flags) survive a save.
    auto onToggle = [this](QCheckBox* box, int bit) {
        connect(box, &QCheckBox::toggled, this, [this, bit](bool on) {
            if (m_loading)
                return;
            m_settings.setFlag(bit, on);
            scheduleSettingsWrite();
        });
    };
    onToggle(m_eco, 0);
    onToggle(m_dark, 1);
    onToggle(m_daw, 2);
    onToggle(m_fullLevel, 3);
    onToggle(m_aftertouch, 4);
    onToggle(m_ble, 5);
    onToggle(m_splash, 6);
    onToggle(m_lowBatt, 7);

    auto onCombo = [this](QComboBox* box, const std::function<void(int)>& apply) {
        connect(box, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, apply](int index) {
                    if (m_loading)
                        return;
                    apply(index);
                    scheduleSettingsWrite();
                });
    };
    onCombo(m_standby, [this](int v) { m_settings.setStandby(v); });
    onCombo(m_padCurve, [this](int v) { m_settings.setPadCurve(v); });
    onCombo(m_padColor, [this](int v) { m_settings.setPadDownColor(v); });
    onCombo(m_keyCurve, [this](int v) { m_settings.setKeyCurve(v); });
    onCombo(m_atDelay, [this](int v) { m_settings.setAftertouchDelay(v); });
    onCombo(m_atMode, [this](int v) { m_settings.setAftertouchMode(v); });
    onCombo(m_fullVel, [this](int v) { m_settings.setFullVelocity(v); });
    onCombo(m_chord, [this](int v) { m_settings.setChordType(v); });
    onCombo(m_scale, [this](int v) { m_settings.setScaleType(v); });
    onCombo(m_division, [this](int v) { m_settings.setDivision(v); });
    onCombo(m_gate, [this](int v) { m_settings.setGate(v); });
    onCombo(m_arpMode, [this](int v) { m_settings.setArpMode(v); });
    onCombo(m_arpOct, [this](int v) { m_settings.setArpOctave(v); });
    onCombo(m_root, [this](int v) { m_settings.setScaleRoot(v); });
    onCombo(m_swing, [this](int v) { m_settings.setSwing(v + 50); });

    connect(m_arp, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading)
            return;
        m_settings.setArpEnabled(on);
        scheduleSettingsWrite();
    });
    connect(m_tempo, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int bpm) {
        if (m_loading)
            return;
        m_settings.setTempo(bpm);
        scheduleSettingsWrite();
    });

    connect(m_knobBank, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int v) {
                if (m_loading)
                    return;
                m_settings.setKnobBank(v);
                updateFromPreset();
                scheduleSettingsWrite();
            });
    connect(m_padBank, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int v) {
                if (m_loading)
                    return;
                m_settings.setPadBank(v);
                updateFromPreset();
                scheduleSettingsWrite();
            });
    connect(m_keyMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int v) {
        m_keyPage = v;
        updateFromPreset();
    });

    connect(m_dev, &JK25Device::frameSent, this, [this](const QByteArray& frame) {
        if (frame.size() < 24)
            logMsg(tr("→ %1").arg(proto::hexDump(frame)));
    });
    connect(m_dev, &JK25Device::frameReceived, this, [this](const QByteArray& frame) {
        if (frame.size() < 24)
            logMsg(tr("← %1").arg(proto::hexDump(frame)));
    });
    connect(m_dev, &JK25Device::logLine, this, &MainWindow::logMsg);
}

void MainWindow::refreshPorts()
{
    const QString current = m_port->currentText();
    m_port->clear();
    const QList<MidiPortInfo> ports = AlsaMidi::listPorts();
    for (const MidiPortInfo& p : ports)
        m_port->addItem(p.display());
    const QString preferred = AlsaMidi::defaultPortName();
    if (!preferred.isEmpty())
        m_port->setCurrentText(preferred);
    else if (!current.isEmpty())
        m_port->setCurrentText(current);
    logMsg(tr("%1 MIDI ports found").arg(ports.size()));
}

void MainWindow::connectDevice()
{
    if (m_dev->isOpen()) {
        disconnectDevice();
        return;
    }
    const QList<MidiPortInfo> ports = AlsaMidi::listPorts();
    MidiPortInfo target;
    bool found = false;
    for (const MidiPortInfo& p : ports) {
        if (p.display() == m_port->currentText()) {
            target = p;
            found = true;
            break;
        }
    }
    if (!found) {
        QMessageBox::warning(this, tr("Connect"), tr("Select a MIDI port first."));
        return;
    }

    QString error;
    if (!m_dev->open(target, &error)) {
        QMessageBox::critical(this, tr("Connect"), error);
        return;
    }
    if (!m_dev->handshake(&error)) {
        QMessageBox::critical(this, tr("Connect"),
                              tr("The keyboard did not answer.\n%1").arg(error));
        m_dev->close();
        return;
    }
    setConnected(true);

    const bool haveSettings = m_dev->readSettings(&m_settings, &error);
    if (!haveSettings) {
        // Never write a settings block we could not read: unknown bytes would
        // be replaced by zeros. Fall back to reading preset slot 0 read-only.
        logMsg(tr("settings read failed: %1").arg(error));
        if (m_dev->readPreset(0, &m_preset, &error)) {
            m_slot = 0;
            for (int i = 0; i < 8; ++i)
                m_slotButtons[i]->setChecked(i == 0);
            updateFromPreset();
        }
        return;
    }
    updateFromSettings();

    // Select the slot reported by the device and load its preset.
    const int slot = std::clamp(m_settings.presetIndex(), 0, 7);
    selectSlot(slot, true);
}

void MainWindow::disconnectDevice()
{
    m_dev->close();
    setConnected(false);
}

void MainWindow::setConnected(bool on)
{
    m_connect->setText(on ? tr("Disconnect") : tr("Connect"));
    m_status->setText(on ? tr("online") : tr("offline"));
    m_status->setStyleSheet(on ? QStringLiteral("color:#3ddc84;font-weight:600;")
                               : QStringLiteral("color:#ff6b6b;font-weight:600;"));
    m_port->setEnabled(!on);
    const DeviceInfo info = m_dev->info();
    m_deviceInfo->setText(on && info.valid
                              ? tr("%1  ·  id %2  ·  firmware byte %3")
                                    .arg(info.version)
                                    .arg(info.id)
                                    .arg(info.versionByte)
                              : tr("Not connected"));
}

void MainWindow::selectSlot(int slot, bool loadFromDevice)
{
    m_slot = std::clamp(slot, 0, 7);
    for (int i = 0; i < 8; ++i)
        m_slotButtons[i]->setChecked(i == m_slot);

    if (!m_dev->isOpen())
        return;

    m_settings.setPresetIndex(m_slot);
    QString error;
    m_dev->writeSettings(m_settings, &error);

    if (loadFromDevice) {
        if (!m_dev->readPreset(m_slot, &m_preset, &error)) {
            QMessageBox::warning(this, tr("Read preset"),
                                 tr("Could not read preset %1.\n%2").arg(m_slot + 1).arg(error));
            return;
        }
        logMsg(tr("loaded preset %1 from device").arg(m_slot + 1));
        updateFromPreset();
    }
}

void MainWindow::readPresetFromDevice()
{
    if (!m_dev->isOpen())
        return;
    QString error;
    if (!m_dev->readPreset(m_slot, &m_preset, &error)) {
        QMessageBox::warning(this, tr("Read preset"), error);
        return;
    }
    updateFromPreset();
}

void MainWindow::saveToDevice()
{
    if (!m_dev->isOpen()) {
        QMessageBox::warning(this, tr("Save"), tr("Connect the keyboard first."));
        return;
    }
    if (QMessageBox::question(this, tr("Save to device"),
                              tr("Save the current settings and preset to slot %1?\n\n"
                                 "The preset currently stored in that slot will be overwritten.")
                                  .arg(m_slot + 1)) != QMessageBox::Yes)
        return;

    QString error;
    if (!m_dev->writeSettings(m_settings, &error)) {
        QMessageBox::critical(this, tr("Save"), tr("Settings write failed:\n%1").arg(error));
        return;
    }
    m_preset.recomputeCrc();
    if (!m_dev->writePreset(m_slot, m_preset, &error)) {
        QMessageBox::critical(this, tr("Save"), tr("Preset write failed:\n%1").arg(error));
        return;
    }
    logMsg(tr("saved preset %1 to device").arg(m_slot + 1));
    QMessageBox::information(this, tr("Save"), tr("Save successful"));
}

void MainWindow::factoryReset()
{
    if (!m_dev->isOpen()) {
        QMessageBox::warning(this, tr("Factory reset"), tr("Connect the keyboard first."));
        return;
    }
    if (QMessageBox::warning(this, tr("Factory reset"),
                             tr("Restore the device to factory defaults?\n"
                                "All user presets will be erased."),
                             QMessageBox::Yes | QMessageBox::No,
                             QMessageBox::No) != QMessageBox::Yes)
        return;
    QString error;
    if (!m_dev->factoryReset(&error)) {
        QMessageBox::critical(this, tr("Factory reset"),
                              tr("The device refused the reset or did not answer.\n%1").arg(error));
        return;
    }
    logMsg(tr("factory reset done"));
    selectSlot(0, true);
    m_dev->readSettings(&m_settings, &error);
    updateFromSettings();
}

void MainWindow::padCalibration()
{
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("MappingDialog"));
    dlg.setWindowTitle(tr("Pad Calibration"));
    auto* form = new QFormLayout(&dlg);
    QSpinBox* spins[8];
    for (int i = 0; i < 8; ++i) {
        spins[i] = new QSpinBox(&dlg);
        spins[i]->setRange(0, 100);
        spins[i]->setValue(m_settings.threshold(i));
        form->addRow(tr("PAD%1 threshold").arg(i + 1), spins[i]);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
    auto* ok = buttons->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    QObject::connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted)
        return;
    for (int i = 0; i < 8; ++i)
        m_settings.setThreshold(i, spins[i]->value());
    if (m_dev->isOpen()) {
        scheduleSettingsWrite();
        logMsg(tr("pad thresholds sent to device"));
    } else {
        logMsg(tr("pad thresholds updated locally (connect to apply)"));
    }
}

void MainWindow::loadPresetFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Preset File"), QString(),
        tr("Preset (*.jk25);;Raw preset (*.bin);;All files (*)"));
    if (path.isEmpty())
        return;
    QString error;
    const bool ok = path.endsWith(QStringLiteral(".bin"), Qt::CaseInsensitive)
                        ? m_preset.loadBin(path, &error)
                        : m_preset.loadJk25(path, &error);
    if (!ok) {
        QMessageBox::critical(this, tr("Load preset"), error);
        return;
    }
    m_preset.recomputeCrc();
    updateFromPreset();
    logMsg(tr("loaded %1").arg(QFileInfo(path).fileName()));
}

void MainWindow::savePresetFile()
{
    QString path = QFileDialog::getSaveFileName(this, tr("Save Preset File"), QString(),
                                                tr("Preset (*.jk25)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".jk25"), Qt::CaseInsensitive))
        path += QStringLiteral(".jk25");
    m_preset.recomputeCrc();
    QString error;
    if (!m_preset.saveJk25(path, &error)) {
        QMessageBox::critical(this, tr("Save preset"), error);
        return;
    }
    logMsg(tr("saved %1").arg(QFileInfo(path).fileName()));
}

void MainWindow::openVideo()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://youtu.be/xvfPo5qBjKI")));
}

void MainWindow::editKnob(int index)
{
    ControlDialog dlg(ControlDialog::Kind::Knob, &m_preset, m_settings.knobBank(), index, this);
    if (dlg.exec() == QDialog::Accepted)
        updateFromPreset();
}

void MainWindow::editPad(int index)
{
    ControlDialog dlg(ControlDialog::Kind::Pad, &m_preset, m_settings.padBank(), index, this);
    // Live preview: the vendor app pushes 0x51 as soon as a colour is picked.
    connect(&dlg, &ControlDialog::liveColorChanged, this, [this](int bank, int pad) {
        updateFromPreset();
        if (!m_dev->isOpen())
            return;
        QString error;
        if (!m_dev->sendPadColors(bank, pad, m_preset, &error) && !error.isEmpty())
            logMsg(tr("live colour failed: %1").arg(error));
    });
    if (dlg.exec() == QDialog::Accepted)
        updateFromPreset();
}

void MainWindow::editKey(int index)
{
    const auto kind =
        m_keyPage ? ControlDialog::Kind::KeyLong : ControlDialog::Kind::Key;
    ControlDialog dlg(kind, &m_preset, 0, index, this);
    if (dlg.exec() == QDialog::Accepted)
        updateFromPreset();
}

void MainWindow::editSlide()
{
    SlideDialog dlg(&m_preset, this);
    if (dlg.exec() == QDialog::Accepted)
        updateFromPreset();
}

void MainWindow::editKeybed()
{
    KeybedDialog dlg(&m_preset, this);
    if (dlg.exec() == QDialog::Accepted)
        updateFromPreset();
}

void MainWindow::updateFromPreset()
{
    const int knobBank = m_settings.knobBank();
    const int padBank = m_settings.padBank();

    static const char* knobLabels[8] = {"SWING", "TEMPO", "LATCH", "MODE",
                                        "GATE",  "XPOSE", "DIV",   "OCT"};
    for (int i = 0; i < 8; ++i) {
        const uint8_t* d = &m_preset.knob(knobBank, i, 0);
        const int type = d[0] >> 4;
        m_knobs[i]->setText(QStringLiteral("K%1  %2\n%3 %4")
                                .arg(i + 1)
                                .arg(QString::fromLatin1(knobLabels[i]))
                                .arg(type == 0 ? QStringLiteral("CC") : QStringLiteral("T%1").arg(type))
                                .arg(d[1]));
    }

    for (int i = 0; i < 8; ++i) {
        const uint8_t* d = &m_preset.pad(padBank, i, 0);
        const int g = m_preset.padRgb(padBank, i, 0);
        const int r = m_preset.padRgb(padBank, i, 1);
        const int b = m_preset.padRgb(padBank, i, 2);
        m_pads[i]->setText(QStringLiteral("PAD%1\n%2").arg(i + 1).arg(d[1]));
        m_pads[i]->setStyleSheet(colourStyle(r, g, b));
    }

    for (int i = 0; i < 3; ++i) {
        const uint8_t* d = m_keyPage ? &m_preset.keyLong(i, 0) : &m_preset.key(i, 0);
        m_keys[i]->setText(QStringLiteral("KEY %1\nType %2 · %3").arg(i + 1).arg(d[0] >> 4).arg(d[1]));
    }

    m_deviceInfo->setText(
        m_dev->isOpen()
            ? tr("Preset %1  ·  %2  ·  keybed ch %3 · transpose %4 · octave %5")
                  .arg(m_slot + 1)
                  .arg(m_dev->info().version)
                  .arg(m_preset.kbCh())
                  .arg(m_preset.kbXpose())
                  .arg(m_preset.kbOctave())
            : tr("Not connected  ·  editing local preset %1").arg(m_slot + 1));
}

void MainWindow::updateFromSettings()
{
    m_loading = true;

    m_eco->setChecked(m_settings.flag(0));
    m_dark->setChecked(m_settings.flag(1));
    m_daw->setChecked(m_settings.flag(2));
    m_fullLevel->setChecked(m_settings.flag(3));
    m_aftertouch->setChecked(m_settings.flag(4));
    m_ble->setChecked(m_settings.flag(5));
    m_splash->setChecked(m_settings.flag(6));
    m_lowBatt->setChecked(m_settings.flag(7));

    m_standby->setCurrentIndex(std::clamp(m_settings.standby(), 0, 7));
    m_padCurve->setCurrentIndex(std::clamp(m_settings.padCurve(), 0, 3));
    m_padColor->setCurrentIndex(std::clamp(m_settings.padDownColor(), 0, 3));
    m_keyCurve->setCurrentIndex(std::clamp(m_settings.keyCurve(), 0, 3));
    m_atDelay->setCurrentIndex(std::clamp(m_settings.aftertouchDelay(), 0, 3));
    m_atMode->setCurrentIndex(std::clamp(m_settings.aftertouchMode(), 0, 1));
    m_fullVel->setCurrentIndex(std::clamp(m_settings.fullVelocity(), 0, 3));
    m_chord->setCurrentIndex(std::clamp(m_settings.chordType(), 0, 3));

    const int scaleIndex = std::max(0, m_settings.scaleType());
    while (m_scale->count() <= scaleIndex)
        m_scale->addItem(QStringLiteral("Type %1").arg(m_scale->count()));
    m_scale->setCurrentIndex(scaleIndex);

    m_division->setCurrentIndex(std::clamp(m_settings.division(), 0, m_division->count() - 1));
    m_gate->setCurrentIndex(std::clamp(m_settings.gate(), 0, m_gate->count() - 1));
    m_arpMode->setCurrentIndex(std::clamp(m_settings.arpMode(), 0, m_arpMode->count() - 1));
    m_arpOct->setCurrentIndex(std::clamp(m_settings.arpOctave(), 0, 3));
    m_root->setCurrentIndex(std::clamp(m_settings.scaleRoot(), 0, 11));
    m_swing->setCurrentIndex(std::clamp(m_settings.swing() - 50, 0, 25));
    m_arp->setChecked(m_settings.arpEnabled());

    const int tempo = m_settings.tempo();
    m_tempo->setValue(tempo >= 30 && tempo <= 300 ? tempo : 120);

    m_knobBank->setCurrentIndex(std::clamp(m_settings.knobBank(), 0, 3));
    m_padBank->setCurrentIndex(std::clamp(m_settings.padBank(), 0, 3));

    m_loading = false;
}

void MainWindow::scheduleSettingsWrite()
{
    if (m_loading || !m_dev->isOpen())
        return;
    m_settingsTimer->start();
}

void MainWindow::writeSettingsNow()
{
    if (!m_dev->isOpen())
        return;
    QString error;
    if (!m_dev->writeSettings(m_settings, &error) && !error.isEmpty())
        logMsg(tr("settings write failed: %1").arg(error));
    else
        logMsg(tr("settings sent"));
}

void MainWindow::logMsg(const QString& text)
{
    if (!m_log)
        return;
    m_log->addItem(QStringLiteral("%1  %2")
                       .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")), text));
    while (m_log->count() > 400)
        delete m_log->takeItem(0);
    m_log->scrollToBottom();
}
