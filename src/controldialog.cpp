#include "controldialog.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

QStringList typeLabels(ControlDialog::Kind kind)
{
    switch (kind) {
    case ControlDialog::Kind::Pad:
        return {QStringLiteral("Note"), QStringLiteral("CC Toggle"), QStringLiteral("momentary"),
                QStringLiteral("Program"), QStringLiteral("Customize"), QStringLiteral("MCP-"),
                QStringLiteral("MCP (MCU)")};
    case ControlDialog::Kind::Knob:
        return {QStringLiteral("CC"), QStringLiteral("CC AfterTouch"), QStringLiteral("CW"),
                QStringLiteral("MCP (MCU)")};
    default:
        return {QStringLiteral("CC"), QStringLiteral("CC AfterTouch"), QStringLiteral("CW"),
                QStringLiteral("MCP (MCU)")};
    }
}

// Make sure a stored type value stays selectable even when it is outside the
// translated range (the firmware accepts raw ids).
void ensureItem(QComboBox* box, int value)
{
    for (int i = 0; i < box->count(); ++i) {
        bool ok = false;
        if (box->itemData(i).toInt(&ok) == value && ok)
            return;
    }
    box->addItem(QStringLiteral("Type %1").arg(value), value);
}

}  // namespace

ControlDialog::ControlDialog(Kind kind, Preset* preset, int bank, int index, QWidget* parent)
    : QDialog(parent), m_kind(kind), m_preset(preset), m_bank(bank), m_index(index)
{
    setObjectName(QStringLiteral("MappingDialog"));
    setWindowTitle(kind == Kind::Pad    ? QStringLiteral("Pad %1").arg(index + 1)
                   : kind == Kind::Knob ? QStringLiteral("Knob %1").arg(index + 1)
                                        : QStringLiteral("Key %1").arg(index + 1));

    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout;

    m_type = new QComboBox(this);
    const QStringList labels = typeLabels(kind);
    for (int i = 0; i < labels.size(); ++i)
        m_type->addItem(labels.at(i), i);
    form->addRow(tr("Type"), m_type);

    m_channel = new QSpinBox(this);
    m_channel->setRange(0, 15);
    form->addRow(tr("Channel"), m_channel);

    m_data1Label = new QLabel(kind == Kind::Pad ? tr("Note") : tr("CC"), this);
    m_data1 = new QSpinBox(this);
    m_data1->setRange(0, 127);
    form->addRow(m_data1Label, m_data1);

    m_min = new QSpinBox(this);
    m_min->setRange(0, 127);
    form->addRow(tr("Min"), m_min);

    m_max = new QSpinBox(this);
    m_max->setRange(0, 127);
    form->addRow(tr("Max"), m_max);

    m_flags = new QSpinBox(this);
    m_flags->setRange(0, 255);
    m_flags->setToolTip(tr("Raw flags byte (speed / long-press / reserved bits)"));
    form->addRow(tr("Flags"), m_flags);

    layout->addLayout(form);

    if (kind == Kind::Pad) {
        m_color = new QPushButton(tr("Pad colour..."), this);
        connect(m_color, &QPushButton::clicked, this, &ControlDialog::pickColor);
        layout->addWidget(m_color);
        m_colorAll = new QPushButton(tr("Apply colour to all pads"), this);
        m_colorAll->setToolTip(tr("Send this colour to all eight pads of the current bank"));
        m_colorAll->setEnabled(false);
        connect(m_colorAll, &QPushButton::clicked, this, &ControlDialog::applyColorToAllPads);
        layout->addWidget(m_colorAll);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto* ok = buttons->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    connect(ok, &QPushButton::clicked, this, &ControlDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    loadFromPreset();
    updateColorButton();
}

uint8_t* ControlDialog::data()
{
    if (!m_preset)
        return nullptr;
    switch (m_kind) {
    case Kind::Knob:
        return &m_preset->knob(m_bank, m_index, 0);
    case Kind::Pad:
        return &m_preset->pad(m_bank, m_index, 0);
    case Kind::Key:
        return &m_preset->key(m_index, 0);
    case Kind::KeyLong:
        return &m_preset->keyLong(m_index, 0);
    }
    return nullptr;
}

void ControlDialog::loadFromPreset()
{
    uint8_t* d = data();
    if (!d)
        return;
    const int count = m_kind == Kind::Pad ? 4 : 5;
    const int rawType = int(d[0]) >> 4;
    const int channel = int(d[0]) & 0x0f;
    ensureItem(m_type, rawType);
    for (int i = 0; i < m_type->count(); ++i) {
        if (m_type->itemData(i).toInt() == rawType) {
            m_type->setCurrentIndex(i);
            break;
        }
    }
    m_channel->setValue(channel);
    m_data1->setValue(d[1]);
    m_min->setValue(d[2]);
    m_max->setValue(d[3]);
    if (count == 5)
        m_flags->setValue(d[4]);
    else
        m_flags->setEnabled(false);
}

void ControlDialog::accept()
{
    uint8_t* d = data();
    if (!d) {
        QDialog::accept();
        return;
    }
    const int type = m_type->currentData().toInt();
    d[0] = uint8_t(((type & 0x0f) << 4) | (m_channel->value() & 0x0f));
    d[1] = uint8_t(m_data1->value());
    d[2] = uint8_t(m_min->value());
    d[3] = uint8_t(m_max->value());
    if (m_kind != Kind::Pad)
        d[4] = uint8_t(m_flags->value());
    m_preset->recomputeCrc();
    QDialog::accept();
}

void ControlDialog::updateColorButton()
{
    if (!m_color || !m_preset)
        return;
    // Stored order is green, red, blue.
    const int g = m_preset->padRgb(m_bank, m_index, 0);
    const int r = m_preset->padRgb(m_bank, m_index, 1);
    const int b = m_preset->padRgb(m_bank, m_index, 2);
    m_color->setStyleSheet(
        QStringLiteral("background:%1;color:%2;border:1px solid palette(mid);"
                       "border-radius:6px;padding:6px;")
            .arg(QColor(r, g, b).name(),
                 (r + g + b) > 380 ? QStringLiteral("#000") : QStringLiteral("#fff")));
    m_color->setText(QStringLiteral("R%1 G%2 B%3").arg(r).arg(g).arg(b));
}

void ControlDialog::pickColor()
{
    if (!m_preset)
        return;
    const int g = m_preset->padRgb(m_bank, m_index, 0);
    const int r = m_preset->padRgb(m_bank, m_index, 1);
    const int b = m_preset->padRgb(m_bank, m_index, 2);
    const QColor c = QColorDialog::getColor(QColor(r, g, b), this, tr("Pad colour"));
    if (!c.isValid())
        return;
    m_preset->padRgb(m_bank, m_index, 0) = uint8_t(c.green());
    m_preset->padRgb(m_bank, m_index, 1) = uint8_t(c.red());
    m_preset->padRgb(m_bank, m_index, 2) = uint8_t(c.blue());
    updateColorButton();
    if (m_colorAll)
        m_colorAll->setEnabled(true);
    emit liveColorChanged(m_bank, m_index);
}

void ControlDialog::applyColorToAllPads()
{
    if (!m_preset)
        return;
    const uint8_t g = m_preset->padRgb(m_bank, m_index, 0);
    const uint8_t r = m_preset->padRgb(m_bank, m_index, 1);
    const uint8_t b = m_preset->padRgb(m_bank, m_index, 2);
    for (int pad = 0; pad < 8; ++pad) {
        m_preset->padRgb(m_bank, pad, 0) = g;
        m_preset->padRgb(m_bank, pad, 1) = r;
        m_preset->padRgb(m_bank, pad, 2) = b;
    }
    m_preset->recomputeCrc();
    emit liveColorChanged(m_bank, -1);
}

// ---------------------------------------------------------------- KeybedDialog

KeybedDialog::KeybedDialog(Preset* preset, QWidget* parent) : QDialog(parent), m_preset(preset)
{
    setObjectName(QStringLiteral("MappingDialog"));
    setWindowTitle(tr("Keybed Setting"));
    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout;

    auto makeSpin = [this](int lo, int hi) {
        auto* s = new QSpinBox(this);
        s->setRange(lo, hi);
        return s;
    };
    m_channel = makeSpin(0, 15);
    m_xpose = makeSpin(-12, 12);
    m_octave = makeSpin(-3, 3);
    m_velMin = makeSpin(0, 127);
    m_velMax = makeSpin(0, 127);

    form->addRow(tr("Channel"), m_channel);
    form->addRow(tr("Transpose"), m_xpose);
    form->addRow(tr("Octave"), m_octave);
    form->addRow(tr("Min-Vel"), m_velMin);
    form->addRow(tr("Max-Vel"), m_velMax);
    layout->addLayout(form);

    if (m_preset) {
        m_channel->setValue(m_preset->kbCh());
        m_xpose->setValue(m_preset->kbXpose());
        m_octave->setValue(m_preset->kbOctave());
        m_velMin->setValue(m_preset->kbVelMin());
        m_velMax->setValue(m_preset->kbVelMax());
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto* ok = buttons->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    connect(ok, &QPushButton::clicked, this, &KeybedDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void KeybedDialog::accept()
{
    if (m_preset) {
        m_preset->setKbSettings(m_channel->value(), m_xpose->value(), m_octave->value(),
                                m_velMin->value(), m_velMax->value());
        m_preset->recomputeCrc();
    }
    QDialog::accept();
}

// ---------------------------------------------------------------- SlideDialog

SlideDialog::SlideDialog(Preset* preset, QWidget* parent) : QDialog(parent), m_preset(preset)
{
    setObjectName(QStringLiteral("MappingDialog"));
    setWindowTitle(tr("Slide / Pedal Setting"));
    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout;

    static const char* names[10] = {"ModCh",     "ModCC",    "ModMin",      "ModMax",
                                    "PitchBendCh", "PedalType", "PedalCh", "PedalCC",
                                    "PedalMin",  "PedalMax"};
    for (int i = 0; i < 10; ++i) {
        m_fields[i] = new QSpinBox(this);
        m_fields[i]->setRange(i == 5 ? 0 : 0, 127);
        if (preset)
            m_fields[i]->setValue(preset->config(i));
        form->addRow(QString::fromLatin1(names[i]), m_fields[i]);
    }
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto* ok = buttons->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    connect(ok, &QPushButton::clicked, this, &SlideDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void SlideDialog::accept()
{
    if (m_preset) {
        for (int i = 0; i < 10; ++i)
            m_preset->config(i) = uint8_t(m_fields[i]->value());
        m_preset->recomputeCrc();
    }
    QDialog::accept();
}
