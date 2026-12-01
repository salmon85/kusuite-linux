#pragma once

#include "preset.h"

#include <QDialog>

class QComboBox;
class QSpinBox;
class QPushButton;
class QLabel;

// Editor for one knob / pad / key mapping.
class ControlDialog : public QDialog {
    Q_OBJECT
public:
    enum class Kind { Knob, Pad, Key, KeyLong };

    ControlDialog(Kind kind, Preset* preset, int bank, int index, QWidget* parent = nullptr);

signals:
    // Emitted while the colour picker is open so the device LED follows live.
    // index -1 means "all pads in the bank".
    void liveColorChanged(int bank, int index);

protected:
    void accept() override;

private:
    void loadFromPreset();
    uint8_t* data();
    void updateColorButton();
    void pickColor();
    void applyColorToAllPads();

    Kind m_kind;
    Preset* m_preset;
    int m_bank;
    int m_index;

    QComboBox* m_type = nullptr;
    QSpinBox* m_channel = nullptr;
    QSpinBox* m_data1 = nullptr;
    QSpinBox* m_min = nullptr;
    QSpinBox* m_max = nullptr;
    QSpinBox* m_flags = nullptr;
    QLabel* m_data1Label = nullptr;
    QPushButton* m_color = nullptr;
    QPushButton* m_colorAll = nullptr;
};

// Keybed global settings (channel, transpose, octave, velocity limits).
class KeybedDialog : public QDialog {
    Q_OBJECT
public:
    KeybedDialog(Preset* preset, QWidget* parent = nullptr);

protected:
    void accept() override;

private:
    Preset* m_preset;
    QSpinBox* m_channel;
    QSpinBox* m_xpose;
    QSpinBox* m_octave;
    QSpinBox* m_velMin;
    QSpinBox* m_velMax;
};

// Mod wheel / pitch bend / pedal configuration (preset bytes 0..9).
class SlideDialog : public QDialog {
    Q_OBJECT
public:
    SlideDialog(Preset* preset, QWidget* parent = nullptr);

protected:
    void accept() override;

private:
    Preset* m_preset;
    QSpinBox* m_fields[10] = {};
};
