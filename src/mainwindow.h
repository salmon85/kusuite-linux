#pragma once

#include "device.h"
#include "preset.h"
#include "settings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTimer;
class QVBoxLayout;

class MainWindow : public QDialog {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    void showPage(int index);
    QString testConnection();

private:
    void buildUi();
    void buildToolbar(QVBoxLayout* outer);
    void buildGlobalPage();
    void buildControlsPage();
    void wireSignals();

    void refreshPorts();
    void connectDevice();
    void disconnectDevice();
    void setConnected(bool on);

    void selectSlot(int slot, bool loadFromDevice);
    void readPresetFromDevice();
    void saveToDevice();
    void factoryReset();
    void padCalibration();
    void loadPresetFile();
    void savePresetFile();
    void openVideo();

    void editKnob(int index);
    void editPad(int index);
    void editKey(int index);
    void editSlide();
    void editKeybed();

    void updateFromPreset();
    void updateFromSettings();
    void scheduleSettingsWrite();
    void writeSettingsNow();

    void logMsg(const QString& text);

    JK25Device* m_dev = nullptr;
    Preset m_preset;
    Settings30 m_settings;
    bool m_loading = false;
    int m_slot = 0;
    int m_keyPage = 0;  // 0 = short press (KeyData), 1 = long press (KeyLongData)

    QComboBox* m_port = nullptr;
    QPushButton* m_connect = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_deviceInfo = nullptr;
    QPushButton* m_slotButtons[8] = {};
    QPushButton* m_globalTab = nullptr;
    QPushButton* m_controlsTab = nullptr;
    QStackedWidget* m_pages = nullptr;

    // Global page
    QCheckBox* m_eco = nullptr;
    QCheckBox* m_dark = nullptr;
    QCheckBox* m_daw = nullptr;
    QCheckBox* m_splash = nullptr;
    QCheckBox* m_ble = nullptr;
    QCheckBox* m_lowBatt = nullptr;
    QCheckBox* m_aftertouch = nullptr;
    QCheckBox* m_fullLevel = nullptr;
    QCheckBox* m_arp = nullptr;
    QComboBox* m_standby = nullptr;
    QComboBox* m_padCurve = nullptr;
    QComboBox* m_padColor = nullptr;
    QComboBox* m_keyCurve = nullptr;
    QComboBox* m_atDelay = nullptr;
    QComboBox* m_atMode = nullptr;
    QComboBox* m_fullVel = nullptr;
    QComboBox* m_chord = nullptr;
    QComboBox* m_scale = nullptr;
    QComboBox* m_division = nullptr;
    QComboBox* m_gate = nullptr;
    QComboBox* m_arpMode = nullptr;
    QComboBox* m_arpOct = nullptr;
    QComboBox* m_root = nullptr;
    QComboBox* m_swing = nullptr;
    QSpinBox* m_tempo = nullptr;

    // Controls page
    QComboBox* m_knobBank = nullptr;
    QComboBox* m_padBank = nullptr;
    QComboBox* m_keyMode = nullptr;
    QPushButton* m_knobs[8] = {};
    QPushButton* m_pads[8] = {};
    QPushButton* m_keys[3] = {};
    QListWidget* m_log = nullptr;
    QTimer* m_settingsTimer = nullptr;
};
