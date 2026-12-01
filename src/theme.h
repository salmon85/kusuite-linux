#pragma once

class QApplication;

// Applies Qt's Fusion style with the standard dark palette and loads the small
// project stylesheet. Called once before any window is created.
void applyDarkTheme(QApplication& app);
