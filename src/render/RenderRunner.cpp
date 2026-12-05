// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "render/RenderRunner.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {

// GUI apps (especially on macOS) start with a minimal PATH, so add the places
// where pip, Homebrew and pipx usually put the manim command.
QProcessEnvironment renderEnvironment() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString home = QDir::homePath();
#ifdef Q_OS_WIN
    const QChar sep = ';';
    QStringList extra;
#else
    const QChar sep = ':';
    QStringList extra = {QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin"),
                         home + QStringLiteral("/.local/bin")};
#endif
    QString path = env.value(QStringLiteral("PATH"));
    for (const QString &p : extra)
        if (!path.split(sep).contains(p)) path += sep + p;
    env.insert(QStringLiteral("PATH"), path);
    env.insert(QStringLiteral("COLUMNS"), QStringLiteral("400"));   // keep Manim's log lines unwrapped
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    return env;
}

QString stripAnsi(QString s) {
    static const QRegularExpression ansi(QStringLiteral("\x1B\\[[0-9;?]*[A-Za-z]"));
    return s.remove(ansi);
}

}  // namespace

RenderRunner::RenderRunner(QObject *parent) : QObject(parent) {
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::readyReadStandardOutput, this,
            [this]() { handleOutput(m_process.readAllStandardOutput()); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            emit logLine(QStringLiteral("Could not start Manim. Check the Manim command in Settings "
                                        "(for example \"manim\" or \"python3 -m manim\")."));
            emit finished(false, QString());
        }
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
                if (!m_partial.isEmpty()) {
                    emit logLine(m_partial);
                    m_partial.clear();
                }
                const bool ok = !m_cancelled && status == QProcess::NormalExit && code == 0;
                QString video;
                if (ok) {
                    video = QFileInfo::exists(m_reportedPath) ? m_reportedPath : findNewestVideo();
                }
                if (m_cancelled) emit logLine(QStringLiteral("Render cancelled."));
                emit progress(ok ? 100 : -1);
                emit finished(ok, video);
            });
}

QString RenderRunner::qualityFlag(Quality q) {
    switch (q) {
    case Quality::Low: return QStringLiteral("-ql");
    case Quality::Medium: return QStringLiteral("-qm");
    case Quality::High: return QStringLiteral("-qh");
    case Quality::UltraHD: return QStringLiteral("-qk");
    }
    return QStringLiteral("-qm");
}

QString RenderRunner::qualityLabel(Quality q) {
    switch (q) {
    case Quality::Low: return QStringLiteral("Low (480p, 15 fps)");
    case Quality::Medium: return QStringLiteral("Medium (720p, 30 fps)");
    case Quality::High: return QStringLiteral("High (1080p, 60 fps)");
    case Quality::UltraHD: return QStringLiteral("4K (2160p, 60 fps)");
    }
    return {};
}

bool RenderRunner::isRunning() const { return m_process.state() != QProcess::NotRunning; }

void RenderRunner::start(const QString &manimCommand, const QString &scriptPath, const QString &sceneName,
                         const QString &mediaDir, Quality quality) {
    if (isRunning()) return;
    m_cancelled = false;
    m_partial.clear();
    m_reportedPath.clear();
    m_mediaDir = mediaDir;
    m_startedAt = QDateTime::currentDateTime().addSecs(-1);

    QStringList parts = QProcess::splitCommand(manimCommand.trimmed().isEmpty() ? QStringLiteral("manim")
                                                                                 : manimCommand);
    const QString program = parts.takeFirst();
    QStringList args = parts;
    args << QStringLiteral("render") << qualityFlag(quality) << QStringLiteral("--media_dir") << mediaDir
         << scriptPath << sceneName;

    QDir().mkpath(mediaDir);
    m_process.setProcessEnvironment(renderEnvironment());
    m_process.setWorkingDirectory(QFileInfo(scriptPath).absolutePath());
    emit logLine(QStringLiteral("$ %1 %2").arg(program, args.join(' ')));
    emit progress(0);
    m_process.start(program, args);
}

void RenderRunner::cancel() {
    if (!isRunning()) return;
    m_cancelled = true;
    m_process.kill();
}

void RenderRunner::handleOutput(const QByteArray &data) {
    // Manim's progress bar redraws itself with carriage returns.
    QString text = m_partial + stripAnsi(QString::fromUtf8(data));
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\r\n]")));
    m_partial = lines.last();

    static const QRegularExpression percent(QStringLiteral("(\\d{1,3})%\\|"));
    static const QRegularExpression ready(QStringLiteral("File ready at\\s+'([^']+)'"));

    for (int i = 0; i < lines.size() - 1; ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.isEmpty()) continue;
        const auto pm = percent.match(line);
        if (pm.hasMatch()) {
            emit progress(pm.captured(1).toInt());
            continue;   // don't flood the log with progress bar redraws
        }
        const auto rm = ready.match(line);
        if (rm.hasMatch()) m_reportedPath = rm.captured(1);
        emit logLine(line);
    }
    const auto pm = percent.match(m_partial);
    if (pm.hasMatch()) emit progress(pm.captured(1).toInt());
}

QString RenderRunner::findNewestVideo() const {
    QString best;
    QDateTime bestTime;
    QDirIterator it(m_mediaDir + QStringLiteral("/videos"), {QStringLiteral("*.mp4"), QStringLiteral("*.mov")},
                    QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (path.contains(QStringLiteral("partial_movie_files"))) continue;
        const QDateTime t = QFileInfo(path).lastModified();
        if (t >= m_startedAt && (best.isEmpty() || t > bestTime)) {
            best = path;
            bestTime = t;
        }
    }
    return best;
}

QString RenderRunner::checkManim(const QString &manimCommand, bool *ok) {
    QStringList parts = QProcess::splitCommand(manimCommand.trimmed().isEmpty() ? QStringLiteral("manim")
                                                                                 : manimCommand);
    QProcess p;
    p.setProcessEnvironment(renderEnvironment());
    p.setProcessChannelMode(QProcess::MergedChannels);
    const QString program = parts.takeFirst();
    p.start(program, parts << QStringLiteral("--version"));
    if (!p.waitForStarted(5000)) {
        *ok = false;
        return QStringLiteral("Could not start \"%1\".").arg(program);
    }
    if (!p.waitForFinished(60000)) {
        p.kill();
        *ok = false;
        return QStringLiteral("Manim did not answer in time.");
    }
    const QString out = stripAnsi(QString::fromUtf8(p.readAll()));
    for (const QString &line : out.split('\n')) {
        if (line.contains(QStringLiteral("Manim"), Qt::CaseInsensitive) && line.contains(QRegularExpression("\\d+\\.\\d+"))) {
            *ok = p.exitCode() == 0;
            return line.trimmed();
        }
    }
    *ok = p.exitCode() == 0;
    return out.trimmed().isEmpty() ? QStringLiteral("No output.") : out.trimmed().split('\n').first();
}
