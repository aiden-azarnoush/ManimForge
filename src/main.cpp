// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// Dedicated to my mother, Simin Nematpour, my true love.

#include "ui/MainWindow.h"

#include <QApplication>
#include <QFileInfo>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

namespace {

void applyDarkTheme(QApplication &app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette p;
    const QColor window(0x26, 0x28, 0x2E);
    const QColor base(0x1C, 0x1E, 0x23);
    const QColor text(0xE6, 0xE6, 0xE6);
    const QColor accent(0x4D, 0xA3, 0xFF);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, window);
    p.setColor(QPalette::ToolTipBase, base);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0x33, 0x36, 0x3D));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::black);
    p.setColor(QPalette::Mid, QColor(0x8A, 0x8F, 0x99));
    p.setColor(QPalette::PlaceholderText, QColor(0x80, 0x84, 0x8C));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x70, 0x70, 0x70));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x70, 0x70, 0x70));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x70, 0x70, 0x70));
    app.setPalette(p);
}

}  // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ManimForge"));
    QApplication::setOrganizationName(QStringLiteral("AidenAzarnoush"));
    QApplication::setOrganizationDomain(QStringLiteral("aiden-azarnoush.github.io"));
    QApplication::setApplicationVersion(QStringLiteral(MANIMFORGE_VERSION));
    applyDarkTheme(app);

    MainWindow window;
    window.show();

    const QStringList args = app.arguments();
    QString screenshot;
    double time = 0.0;
    QString selectId;
    for (int i = 1; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("--screenshot") && i + 1 < args.size()) screenshot = args.at(++i);
        else if (a == QLatin1String("--time") && i + 1 < args.size()) time = args.at(++i).toDouble();
        else if (a == QLatin1String("--select") && i + 1 < args.size()) selectId = args.at(++i);
        else if (a == QLatin1String("--example")) window.loadExampleProject();
        else if (QFileInfo::exists(a)) window.openProject(a);
    }

    // Developer option, used for README screenshots: render the window to an image and quit.
    if (!screenshot.isEmpty()) {
        window.setPlayhead(time);
        if (!selectId.isEmpty()) window.selectObject(selectId);
        QTimer::singleShot(1500, &window, [&window, screenshot]() {
            window.grab().save(screenshot);
            QApplication::quit();
        });
    }

    return app.exec();
}
