// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#pragma once

#include <QDialog>

class QLineEdit;
class QLabel;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);

    static QString manimCommand();
    static void setManimCommand(const QString &cmd);

private:
    void test();

    QLineEdit *m_command = nullptr;
    QLabel *m_result = nullptr;
};
