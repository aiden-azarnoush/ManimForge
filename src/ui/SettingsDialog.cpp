// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "ui/SettingsDialog.h"

#include "render/RenderRunner.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle(tr("Settings"));
    setMinimumWidth(520);

    m_command = new QLineEdit(manimCommand(), this);
    m_command->setPlaceholderText(QStringLiteral("manim"));

    auto *testButton = new QPushButton(tr("Test"), this);
    connect(testButton, &QPushButton::clicked, this, &SettingsDialog::test);

    auto *row = new QHBoxLayout;
    row->addWidget(m_command, 1);
    row->addWidget(testButton);

    auto *help = new QLabel(
        tr("How ManimForge starts Manim. Usually just <b>manim</b>. If Manim lives in a "
           "virtual environment, give the full path, for example "
           "<code>/Users/you/venv/bin/manim</code> or <code>python3 -m manim</code>."),
        this);
    help->setWordWrap(true);
    help->setTextFormat(Qt::RichText);

    m_result = new QLabel(this);
    m_result->setWordWrap(true);

    auto *form = new QFormLayout;
    form->addRow(tr("Manim command"), row);
    form->addRow(QString(), help);
    form->addRow(QString(), m_result);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        setManimCommand(m_command->text().trimmed());
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addStretch(1);
    layout->addWidget(buttons);
}

QString SettingsDialog::manimCommand() {
    return QSettings().value(QStringLiteral("manimCommand"), QStringLiteral("manim")).toString();
}

void SettingsDialog::setManimCommand(const QString &cmd) {
    QSettings().setValue(QStringLiteral("manimCommand"), cmd.isEmpty() ? QStringLiteral("manim") : cmd);
}

void SettingsDialog::test() {
    m_result->setText(tr("Checking…"));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    bool ok = false;
    const QString answer = RenderRunner::checkManim(m_command->text(), &ok);
    QApplication::restoreOverrideCursor();
    m_result->setText(ok ? QStringLiteral("<span style='color:#83C167'>✔ %1</span>").arg(answer.toHtmlEscaped())
                         : QStringLiteral("<span style='color:#FC6255'>✘ %1</span>").arg(answer.toHtmlEscaped()));
}
