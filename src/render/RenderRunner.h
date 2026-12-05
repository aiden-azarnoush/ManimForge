// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// Runs Manim as a separate process to render the exported script, streams its
// log, reports progress, and finds the finished video file.

#pragma once

#include <QDateTime>
#include <QObject>
#include <QProcess>
#include <QString>

class RenderRunner : public QObject {
    Q_OBJECT
public:
    enum class Quality { Low, Medium, High, UltraHD };

    explicit RenderRunner(QObject *parent = nullptr);

    // `manimCommand` is how to start Manim, e.g. "manim" or "/path/to/python -m manim".
    void start(const QString &manimCommand, const QString &scriptPath, const QString &sceneName,
               const QString &mediaDir, Quality quality);
    void cancel();
    bool isRunning() const;

    static QString qualityFlag(Quality q);
    static QString qualityLabel(Quality q);

    // Runs "<command> --version" and returns its first line, or an error message.
    static QString checkManim(const QString &manimCommand, bool *ok);

signals:
    void logLine(const QString &line);
    void progress(int percent);                       // -1 = unknown
    void finished(bool ok, const QString &videoPath);

private:
    void handleOutput(const QByteArray &data);
    QString findNewestVideo() const;

    QProcess m_process;
    QString m_mediaDir;
    QString m_reportedPath;
    QDateTime m_startedAt;
    QString m_partial;
    bool m_cancelled = false;
};
