// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "ui/MainWindow.h"

#include "codegen/ManimGenerator.h"
#include "model/Evaluator.h"
#include "ui/CanvasView.h"
#include "ui/InspectorPanel.h"
#include "ui/SettingsDialog.h"
#include "ui/TimelineWidget.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QUrl>
#include <algorithm>

namespace {
constexpr int kMaxUndo = 200;
constexpr double kPreviewFps = 30.0;
const char *kFileFilter = "ManimForge project (*.mforge)";

// Simple, high-contrast transport icons that read well on the dark theme.
QIcon transportIcon(const QString &kind, const QColor &color = QColor()) {
    QPixmap pm(40, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(color.isValid() ? color : QApplication::palette().color(QPalette::WindowText));
    if (kind == QLatin1String("play")) {
        p.drawPolygon(QPolygonF({QPointF(12, 8), QPointF(32, 20), QPointF(12, 32)}));
    } else if (kind == QLatin1String("pause")) {
        p.drawRoundedRect(QRectF(11, 9, 6, 22), 1.5, 1.5);
        p.drawRoundedRect(QRectF(23, 9, 6, 22), 1.5, 1.5);
    } else if (kind == QLatin1String("start")) {
        p.drawRoundedRect(QRectF(9, 9, 4, 22), 1, 1);
        p.drawPolygon(QPolygonF({QPointF(31, 9), QPointF(14, 20), QPointF(31, 31)}));
    } else if (kind == QLatin1String("end")) {
        p.drawRoundedRect(QRectF(27, 9, 4, 22), 1, 1);
        p.drawPolygon(QPolygonF({QPointF(9, 9), QPointF(26, 20), QPointF(9, 31)}));
    } else if (kind == QLatin1String("prev")) {
        p.drawRoundedRect(QRectF(11, 12, 3, 16), 1, 1);
        p.drawPolygon(QPolygonF({QPointF(29, 12), QPointF(16, 20), QPointF(29, 28)}));
    } else if (kind == QLatin1String("next")) {
        p.drawRoundedRect(QRectF(26, 12, 3, 16), 1, 1);
        p.drawPolygon(QPolygonF({QPointF(11, 12), QPointF(24, 20), QPointF(11, 28)}));
    } else if (kind == QLatin1String("loop")) {
        QPen pen(p.brush().color(), 3.2, Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(9, 10, 22, 20), 30 * 16, 300 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(pen.color());
        p.drawPolygon(QPolygonF({QPointF(25, 6), QPointF(33, 13), QPointF(24, 16)}));
    } else if (kind == QLatin1String("audio")) {
        p.drawEllipse(QRectF(9, 24, 10, 8));
        p.drawRect(QRectF(16.5, 8, 2.5, 20));
        p.drawPolygon(QPolygonF({QPointF(16.5, 8), QPointF(30, 5), QPointF(30, 11), QPointF(19, 13)}));
    } else if (kind == QLatin1String("render")) {
        p.setBrush(QColor("#FF5252"));
        p.drawEllipse(QRectF(9, 9, 22, 22));
    }
    return QIcon(pm);
}
}  // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setAcceptDrops(true);
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);

    m_canvas = new CanvasView(&m_project, this);
    setCentralWidget(m_canvas);

    createDocks();
    createActions();
    createToolbar();

    // Canvas
    connect(m_canvas, &CanvasView::objectClicked, this, [this](const QString &id) {
        // Keep a clip selected if it belongs to the clicked object (so dragging edits its target).
        const AnimClip *c = m_project.clip(m_selClip);
        if (!id.isEmpty() && c && c->objectId == id) return;
        select(id);
    });
    connect(m_canvas, &CanvasView::editStarted, this, &MainWindow::beginEdit);
    connect(m_canvas, &CanvasView::edited, this, &MainWindow::onEdited);

    // Timeline
    connect(m_timeline, &TimelineWidget::timeChanged, this, [this](double t) {
        setTime(t);
        if (m_playing) {
            m_playStartTime = t;
            m_playClock.restart();
            m_audio.play(t);
        }
    });
    connect(m_timeline, &TimelineWidget::objectSelected, this, [this](const QString &id) { select(id); });
    connect(m_timeline, &TimelineWidget::clipSelected, this, [this](const QString &id) {
        const AnimClip *c = m_project.clip(id);
        select(c ? c->objectId : QString(), id);
    });
    connect(m_timeline, &TimelineWidget::audioSelected, this,
            [this](const QString &id) { select(QString(), QString(), id); });
    connect(m_timeline, &TimelineWidget::editStarted, this, &MainWindow::beginEdit);
    connect(m_timeline, &TimelineWidget::edited, this, &MainWindow::onEdited);
    connect(m_timeline, &TimelineWidget::requestAddClip, this, &MainWindow::addClip);
    connect(m_timeline, &TimelineWidget::requestDeleteClip, this, &MainWindow::deleteClip);
    connect(m_timeline, &TimelineWidget::requestDuplicateClip, this, [this](const QString &id) {
        select(m_project.clip(id) ? m_project.clip(id)->objectId : QString(), id);
        duplicateSelection();
    });
    connect(m_timeline, &TimelineWidget::requestDeleteObject, this, &MainWindow::deleteObject);
    connect(m_timeline, &TimelineWidget::requestDeleteAudio, this, &MainWindow::deleteAudio);
    connect(m_timeline, &TimelineWidget::requestAddAudioFiles, this, &MainWindow::addAudioFiles);
    connect(m_timeline, &TimelineWidget::requestAddAudioDialog, this, &MainWindow::addAudioDialog);

    // Inspector
    connect(m_inspector, &InspectorPanel::editStarted, this, &MainWindow::beginEdit);
    connect(m_inspector, &InspectorPanel::edited, this, &MainWindow::onEdited);
    connect(m_inspector, &InspectorPanel::requestAddClip, this,
            [this](const QString &objectId, AnimType type) { addClip(objectId, m_time, type); });
    connect(m_inspector, &InspectorPanel::requestDeleteClip, this, &MainWindow::deleteClip);
    connect(m_inspector, &InspectorPanel::requestDeleteObject, this, &MainWindow::deleteObject);
    connect(m_inspector, &InspectorPanel::requestDeleteAudio, this, &MainWindow::deleteAudio);
    connect(m_inspector, &InspectorPanel::requestReplaceAudio, this, &MainWindow::replaceAudio);

    // Audio and render
    connect(&m_audio, &AudioEngine::waveformReady, this, &MainWindow::onWaveformReady);
    connect(&m_render, &RenderRunner::logLine, this, [this](const QString &line) { m_log->appendPlainText(line); });
    connect(&m_render, &RenderRunner::progress, this, [this](int p) {
        m_progress->setRange(0, p < 0 ? 0 : 100);
        if (p >= 0) m_progress->setValue(p);
    });
    connect(&m_render, &RenderRunner::finished, this, &MainWindow::onRenderFinished);

    m_playTimer.setInterval(static_cast<int>(1000.0 / 60.0));
    connect(&m_playTimer, &QTimer::timeout, this, &MainWindow::onPlayTick);

    // Status bar
    m_progress = new QProgressBar(this);
    m_progress->setMaximumWidth(220);
    m_progress->setVisible(false);
    m_cancelRender = new QPushButton(tr("Cancel render"), this);
    m_cancelRender->setVisible(false);
    connect(m_cancelRender, &QPushButton::clicked, &m_render, &RenderRunner::cancel);
    statusBar()->addPermanentWidget(m_progress);
    statusBar()->addPermanentWidget(m_cancelRender);
    statusBar()->showMessage(tr("Ready. Add an object from the toolbar, then add animations on the timeline."));

    m_lastEditTimer.start();
    resize(1400, 900);
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
    restoreState(settings.value(QStringLiteral("windowState")).toByteArray());
    m_logDock->hide();

    refreshAll();
    select(QString());
    updateTitle();
}

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------

void MainWindow::createDocks() {
    m_timeline = new TimelineWidget(&m_project, &m_audio, this);
    auto *timelineDock = new QDockWidget(tr("Timeline"), this);
    timelineDock->setObjectName(QStringLiteral("TimelineDock"));
    auto *timelinePanel = new QWidget(this);
    m_timelineLayout = new QVBoxLayout(timelinePanel);
    m_timelineLayout->setContentsMargins(0, 0, 0, 0);
    m_timelineLayout->setSpacing(0);
    m_timelineLayout->addWidget(m_timeline, 1);
    timelineDock->setWidget(timelinePanel);
    timelineDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::BottomDockWidgetArea, timelineDock);

    m_inspector = new InspectorPanel(&m_project, this);
    auto *inspectorDock = new QDockWidget(tr("Inspector"), this);
    inspectorDock->setObjectName(QStringLiteral("InspectorDock"));
    inspectorDock->setWidget(m_inspector);
    inspectorDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock);

    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_log->setMaximumBlockCount(5000);
    m_logDock = new QDockWidget(tr("Render log"), this);
    m_logDock->setObjectName(QStringLiteral("LogDock"));
    m_logDock->setWidget(m_log);
    addDockWidget(Qt::BottomDockWidgetArea, m_logDock);
    tabifyDockWidget(timelineDock, m_logDock);
    timelineDock->raise();

    resizeDocks({timelineDock}, {300}, Qt::Vertical);
    resizeDocks({inspectorDock}, {320}, Qt::Horizontal);
}

QIcon MainWindow::objectIcon(ObjType type) const {
    QPixmap pm(48, 48);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    if (type == ObjType::Text || type == ObjType::MathTex) {
        QFont f(type == ObjType::MathTex ? QStringLiteral("Times New Roman") : QStringLiteral("Helvetica"));
        f.setPixelSize(34);
        f.setItalic(type == ObjType::MathTex);
        f.setBold(type == ObjType::Text);
        p.setFont(f);
        p.setPen(QColor(type == ObjType::MathTex ? "#FFFF00" : "#FFFFFF"));
        p.drawText(pm.rect(), Qt::AlignCenter, type == ObjType::MathTex ? QStringLiteral("∑") : QStringLiteral("T"));
        return QIcon(pm);
    }
    SceneObject obj = makeDefaultObject(type, QStringLiteral("icon"));
    obj.strokeWidth = 7;
    ObjState st;
    st.strokeColor = obj.strokeColor;
    st.fillColor = obj.fillColor;
    double ppu = 14.0;
    switch (type) {
    case ObjType::Rectangle: ppu = 11.0; break;
    case ObjType::Dot: ppu = 120.0; break;
    case ObjType::Line:
    case ObjType::Arrow: ppu = 11.0; st.rotation = 35; break;
    case ObjType::Axes: ppu = 4.5; obj.strokeWidth = 10; break;
    default: break;
    }
    if (type == ObjType::Dot) obj.width = 0.18;
    CanvasView::paintObject(p, obj, st, QPointF(24, 24), ppu);
    return QIcon(pm);
}

void MainWindow::createActions() {
    // File
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"), QKeySequence::New, this, &MainWindow::newProject);
    file->addAction(tr("&Open…"), QKeySequence::Open, this, &MainWindow::openDialog);
    file->addAction(tr("Open &Example"), this, &MainWindow::loadExample);
    file->addSeparator();
    file->addAction(tr("&Save"), QKeySequence::Save, this, &MainWindow::save);
    file->addAction(tr("Save &As…"), QKeySequence::SaveAs, this, &MainWindow::saveAs);
    file->addSeparator();
    file->addAction(tr("&Export Manim Script…"), QKeySequence(Qt::CTRL | Qt::Key_E), this, &MainWindow::exportScript);
    m_actRender = file->addAction(tr("&Render Video"), QKeySequence(Qt::CTRL | Qt::Key_R), this, &MainWindow::render);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    // Edit
    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    m_actUndo = edit->addAction(tr("&Undo"), QKeySequence::Undo, this, &MainWindow::undo);
    m_actRedo = edit->addAction(tr("&Redo"), QKeySequence::Redo, this, &MainWindow::redo);
    m_actUndo->setToolTip(tr("Undo"));
    m_actRedo->setToolTip(tr("Redo"));
    edit->addSeparator();
    QAction *del = edit->addAction(tr("&Delete"), this, &MainWindow::deleteSelection);
    del->setShortcuts({QKeySequence::Delete, QKeySequence(Qt::Key_Backspace)});
    edit->addAction(tr("D&uplicate"), QKeySequence(Qt::CTRL | Qt::Key_D), this, &MainWindow::duplicateSelection);
    edit->addSeparator();
    QAction *prefs = edit->addAction(tr("&Settings…"), QKeySequence::Preferences, this, &MainWindow::showSettings);
    prefs->setMenuRole(QAction::PreferencesRole);

    // Insert
    QMenu *insert = menuBar()->addMenu(tr("&Insert"));
    for (ObjType t : allObjTypes())
        insert->addAction(objectIcon(t), objTypeName(t), this, [this, t]() { addObject(t); });
    insert->addSeparator();
    QMenu *anim = insert->addMenu(tr("Animation at Playhead"));
    for (AnimType t : allAnimTypes()) {
        anim->addAction(animTypeName(t), this, [this, t]() {
            if (m_selObject.isEmpty()) {
                statusBar()->showMessage(tr("Select an object first."), 3000);
                return;
            }
            addClip(m_selObject, m_time, t);
        });
    }
    insert->addAction(tr("Audio…"), this, &MainWindow::addAudioDialog);

    // Playback
    QMenu *play = menuBar()->addMenu(tr("&Playback"));
    m_actPlay = play->addAction(transportIcon(QStringLiteral("play")), tr("Play / Pause"),
                                QKeySequence(Qt::Key_Space), this, &MainWindow::togglePlay);
    play->addAction(transportIcon(QStringLiteral("start")), tr("Go to Start"),
                    QKeySequence(Qt::Key_Home), this, [this]() {
                        stopPlayback();
                        setTime(0.0);
                    });
    play->addAction(tr("Go to End"), QKeySequence(Qt::Key_End), this, [this]() {
        stopPlayback();
        setTime(m_project.effectiveLength());
    });
    play->addAction(tr("Previous Frame"), QKeySequence(Qt::Key_Comma), this, [this]() { stepFrames(-1); });
    play->addAction(tr("Next Frame"), QKeySequence(Qt::Key_Period), this, [this]() { stepFrames(1); });

    // View
    QMenu *view = menuBar()->addMenu(tr("&View"));
    m_actGrid = view->addAction(tr("Show &Grid"));
    m_actGrid->setCheckable(true);
    m_actGrid->setChecked(true);
    connect(m_actGrid, &QAction::toggled, m_canvas, &CanvasView::setShowGrid);
    view->addAction(tr("Zoom Timeline In"), QKeySequence(Qt::CTRL | Qt::Key_Equal), this,
                    [this]() { m_timeline->zoomBy(1.25); });
    view->addAction(tr("Zoom Timeline Out"), QKeySequence(Qt::CTRL | Qt::Key_Minus), this,
                    [this]() { m_timeline->zoomBy(0.8); });
    view->addAction(tr("Show Render Log"), this, [this]() {
        m_logDock->show();
        m_logDock->raise();
    });

    // Help
    QMenu *help = menuBar()->addMenu(tr("&Help"));
    QAction *about = help->addAction(tr("&About ManimForge"), this, &MainWindow::showAbout);
    about->setMenuRole(QAction::AboutRole);
    help->addAction(tr("Manim Documentation"), this,
                    []() { QDesktopServices::openUrl(QUrl(QStringLiteral("https://docs.manim.community"))); });
}

void MainWindow::createToolbar() {
    QToolBar *objects = addToolBar(tr("Objects"));
    objects->setObjectName(QStringLiteral("ObjectsToolbar"));
    objects->setIconSize(QSize(24, 24));
    objects->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    for (ObjType t : allObjTypes()) {
        QAction *a = objects->addAction(objectIcon(t), objTypeName(t), this, [this, t]() { addObject(t); });
        a->setToolTip(tr("Add a %1").arg(objTypeName(t)));
    }

    // Playback controls live in a bar right above the timeline, like a video editor.
    m_timelineLayout->insertWidget(0, createTransportBar());

    QToolBar *renderBar = addToolBar(tr("Render"));
    renderBar->setObjectName(QStringLiteral("RenderToolbar"));
    renderBar->setIconSize(QSize(18, 18));
    renderBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_quality = new QComboBox(this);
    for (auto q : {RenderRunner::Quality::Low, RenderRunner::Quality::Medium, RenderRunner::Quality::High,
                   RenderRunner::Quality::UltraHD})
        m_quality->addItem(RenderRunner::qualityLabel(q), static_cast<int>(q));
    m_quality->setCurrentIndex(QSettings().value(QStringLiteral("quality"), 1).toInt());
    connect(m_quality, &QComboBox::currentIndexChanged, this,
            [](int i) { QSettings().setValue(QStringLiteral("quality"), i); });
    renderBar->addWidget(m_quality);
    m_actRender->setIcon(transportIcon(QStringLiteral("render")));
    m_actRender->setText(tr("Render"));
    renderBar->addAction(m_actRender);
    renderBar->addAction(tr("Export .py"), this, &MainWindow::exportScript);
}

QWidget *MainWindow::createTransportBar() {
    const QColor accent("#F2B84B");
    auto *bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("TransportBar"));
    bar->setAttribute(Qt::WA_StyledBackground);
    bar->setStyleSheet(QStringLiteral(
        "#TransportBar { background: palette(window); border-bottom: 1px solid rgba(0,0,0,90); }"
        "#TransportBar QToolButton { border: none; border-radius: 6px; padding: 4px; }"
        "#TransportBar QToolButton:hover { background: rgba(255,255,255,22); }"
        "#TransportBar QToolButton:checked { background: rgba(242,184,75,40); color: #F2B84B; }"
        "#TransportBar QToolButton#PlayButton { background: #F2B84B; border-radius: 19px; padding: 0; }"
        "#TransportBar QToolButton#PlayButton:hover { background: #F7C96E; }"
        "#TimeLabel { color: #F2B84B; }"));

    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 6, 10, 6);
    row->setSpacing(4);

    auto button = [this, bar](const QIcon &icon, const QString &tip, auto slot) {
        auto *b = new QToolButton(bar);
        b->setIcon(icon);
        b->setIconSize(QSize(20, 20));
        b->setToolTip(tip);
        b->setAutoRaise(true);
        connect(b, &QToolButton::clicked, this, slot);
        return b;
    };
    auto textButton = [bar](QAction *action, const QString &text) {
        auto *b = new QToolButton(bar);
        b->setDefaultAction(action);
        b->setText(text);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setAutoRaise(true);
        return b;
    };

    row->addWidget(button(transportIcon(QStringLiteral("start")), tr("Go to start (Home)"), [this]() {
        stopPlayback();
        setTime(0.0);
    }));
    row->addWidget(button(transportIcon(QStringLiteral("prev")), tr("Previous frame (,)"), [this]() { stepFrames(-1); }));

    m_playButton = new QToolButton(bar);
    m_playButton->setObjectName(QStringLiteral("PlayButton"));
    m_playButton->setIcon(transportIcon(QStringLiteral("play"), QColor("#1C1E23")));
    m_playButton->setIconSize(QSize(20, 20));
    m_playButton->setFixedSize(38, 38);
    m_playButton->setToolTip(tr("Play / pause (Space)"));
    connect(m_playButton, &QToolButton::clicked, this, &MainWindow::togglePlay);
    row->addWidget(m_playButton);

    row->addWidget(button(transportIcon(QStringLiteral("next")), tr("Next frame (.)"), [this]() { stepFrames(1); }));
    row->addWidget(button(transportIcon(QStringLiteral("end")), tr("Go to end (End)"), [this]() {
        stopPlayback();
        setTime(m_project.effectiveLength());
    }));
    row->addSpacing(10);

    m_timeLabel = new QLabel(bar);
    m_timeLabel->setObjectName(QStringLiteral("TimeLabel"));
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(mono.pointSizeF() * 1.15);
    m_timeLabel->setFont(mono);
    row->addWidget(m_timeLabel);
    row->addStretch(1);

    row->addWidget(button(transportIcon(QStringLiteral("audio")), tr("Add audio"), [this]() { addAudioDialog(); }));

    m_loopButton = new QToolButton(bar);
    m_loopButton->setIcon(transportIcon(QStringLiteral("loop")));
    m_loopButton->setIconSize(QSize(20, 20));
    m_loopButton->setText(tr("Loop"));
    m_loopButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_loopButton->setCheckable(true);
    m_loopButton->setAutoRaise(true);
    m_loopButton->setToolTip(tr("Play the video over and over"));
    row->addWidget(m_loopButton);
    row->addSpacing(8);

    row->addWidget(textButton(m_actUndo, QStringLiteral("↶")));
    row->addWidget(textButton(m_actRedo, QStringLiteral("↷")));
    row->addSpacing(8);

    auto *zoomOut = new QToolButton(bar);
    zoomOut->setText(QStringLiteral("−"));
    zoomOut->setToolTip(tr("Zoom timeline out (Ctrl -)"));
    connect(zoomOut, &QToolButton::clicked, this, [this]() { m_timeline->zoomBy(0.8); });
    auto *fit = new QToolButton(bar);
    fit->setText(tr("Fit"));
    fit->setToolTip(tr("Show the whole video"));
    connect(fit, &QToolButton::clicked, m_timeline, &TimelineWidget::zoomToFit);
    auto *zoomIn = new QToolButton(bar);
    zoomIn->setText(QStringLiteral("+"));
    zoomIn->setToolTip(tr("Zoom timeline in (Ctrl +)"));
    connect(zoomIn, &QToolButton::clicked, this, [this]() { m_timeline->zoomBy(1.25); });
    for (QToolButton *b : {zoomOut, fit, zoomIn}) {
        b->setAutoRaise(true);
        row->addWidget(b);
    }
    return bar;
}

// ---------------------------------------------------------------------------
// Selection, time, refresh
// ---------------------------------------------------------------------------

void MainWindow::select(const QString &objectId, const QString &clipId, const QString &audioId) {
    m_selObject = m_project.object(objectId) ? objectId : QString();
    m_selClip = m_project.clip(clipId) ? clipId : QString();
    m_selAudio = m_project.audioClip(audioId) ? audioId : QString();

    m_canvas->setSelection(m_selObject, m_selClip);
    m_timeline->setSelection(m_selObject, m_selClip, m_selAudio);
    if (!m_selClip.isEmpty()) m_inspector->showClip(m_selClip);
    else if (!m_selAudio.isEmpty()) m_inspector->showAudio(m_selAudio);
    else if (!m_selObject.isEmpty()) m_inspector->showObject(m_selObject);
    else m_inspector->showProject();
}

void MainWindow::setTime(double t) {
    m_time = std::max(0.0, t);
    m_canvas->setTime(m_time);
    m_timeline->setTime(m_time);
    updateTimeLabel();
}

void MainWindow::updateTimeLabel() {
    auto fmt = [](double s) {
        const int m = static_cast<int>(s) / 60;
        const double rest = s - m * 60;
        return QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0')).arg(rest, 5, 'f', 2, QLatin1Char('0'));
    };
    m_timeLabel->setText(QStringLiteral("%1 / %2").arg(fmt(m_time), fmt(m_project.effectiveLength())));
}

void MainWindow::refreshAll() {
    m_audio.sync(m_project);
    m_timeline->refresh();
    m_canvas->update();
    m_inspector->refresh();
    updateTimeLabel();
    m_actUndo->setEnabled(!m_undo.isEmpty());
    m_actRedo->setEnabled(!m_redo.isEmpty());
}

void MainWindow::updateTitle() {
    const QString name = m_path.isEmpty() ? tr("Untitled") : QFileInfo(m_path).fileName();
    setWindowTitle(QStringLiteral("%1[*] - ManimForge").arg(name));
    setWindowModified(m_dirty);
}

// ---------------------------------------------------------------------------
// Editing and undo
// ---------------------------------------------------------------------------

void MainWindow::pushUndo() {
    m_undo.push_back(m_project.toJson());
    if (m_undo.size() > kMaxUndo) m_undo.removeFirst();
    m_redo.clear();
    m_actUndo->setEnabled(true);
    m_actRedo->setEnabled(false);
}

void MainWindow::beginEdit(const QString &key) {
    // Rapid changes to the same thing (a drag, typing, a spin box) become one undo step.
    if (key != m_lastEditKey || m_lastEditTimer.elapsed() > 1200) pushUndo();
    m_lastEditKey = key;
    m_lastEditTimer.restart();
}

void MainWindow::markDirty() {
    if (!m_dirty) {
        m_dirty = true;
        updateTitle();
    }
}

void MainWindow::onEdited() {
    markDirty();
    m_lastEditTimer.restart();
    refreshAll();
}

void MainWindow::restoreSnapshot(const QJsonObject &snap) {
    const QString obj = m_selObject, clip = m_selClip, audio = m_selAudio;
    m_project = Project::fromJson(snap);
    m_lastEditKey.clear();
    markDirty();
    refreshAll();
    select(obj, clip, audio);
}

void MainWindow::undo() {
    if (m_undo.isEmpty()) return;
    m_redo.push_back(m_project.toJson());
    restoreSnapshot(m_undo.takeLast());
}

void MainWindow::redo() {
    if (m_redo.isEmpty()) return;
    m_undo.push_back(m_project.toJson());
    restoreSnapshot(m_redo.takeLast());
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void MainWindow::addObject(ObjType type) {
    pushUndo();
    SceneObject obj = makeDefaultObject(type, m_project.newObjectId());

    // Name it "Circle 2" etc. and spread new objects out a little.
    int count = 0;
    for (const auto &o : m_project.objects)
        if (o.type == type) ++count;
    if (count > 0) obj.name = QStringLiteral("%1 %2").arg(objTypeName(type)).arg(count + 1);
    const int n = static_cast<int>(m_project.objects.size());
    obj.x = ((n % 5) - 2) * 0.6;
    obj.y = ((n / 5) % 3 - 1) * -0.6;
    m_project.objects.push_back(obj);

    // Give it an entrance at the playhead so it shows up in the timeline right away.
    AnimClip intro;
    intro.id = m_project.newClipId();
    intro.objectId = obj.id;
    intro.start = m_time;
    intro.duration = 1.0;
    intro.type = (type == ObjType::Text || type == ObjType::MathTex) ? AnimType::Write
                 : type == ObjType::Dot                              ? AnimType::FadeIn
                                                                     : AnimType::Create;
    m_project.clips.push_back(intro);

    markDirty();
    refreshAll();
    select(obj.id);
    statusBar()->showMessage(tr("Added %1 with a %2 animation at %3 s. Double-click its track to add more.")
                                 .arg(obj.name, animTypeName(intro.type))
                                 .arg(m_time, 0, 'f', 2),
                             6000);
}

void MainWindow::addClip(const QString &objectId, double time, AnimType type) {
    const SceneObject *obj = m_project.object(objectId);
    if (!obj) return;
    pushUndo();

    AnimClip c;
    c.id = m_project.newClipId();
    c.objectId = objectId;
    c.type = type;
    c.start = std::max(0.0, time);
    c.duration = 1.0;

    // If the object is already busy at that time, start right after the clip in the way,
    // so the new clip never hides underneath another one on the track.
    for (bool moved = true; moved;) {
        moved = false;
        for (const AnimClip &other : m_project.clips) {
            if (other.objectId == objectId && c.start < other.end() - 1e-9 && other.start < c.start + c.duration - 1e-9) {
                c.start = other.end();
                moved = true;
            }
        }
    }

    // Sensible starting parameters based on where the object is at that moment.
    const ObjState before = Evaluator::stateAt(m_project, *obj, c.start);
    c.targetX = std::clamp(before.x + 2.0, -6.5, 6.5);
    c.targetY = before.y;
    if (c.targetX == before.x) c.targetX = before.x - 2.0;
    m_project.clips.push_back(c);

    markDirty();
    refreshAll();
    select(objectId, c.id);
}

void MainWindow::deleteSelection() {
    if (!m_selClip.isEmpty()) deleteClip(m_selClip);
    else if (!m_selAudio.isEmpty()) deleteAudio(m_selAudio);
    else if (!m_selObject.isEmpty()) deleteObject(m_selObject);
}

void MainWindow::deleteObject(const QString &id) {
    if (!m_project.object(id)) return;
    pushUndo();
    m_project.removeObject(id);
    markDirty();
    refreshAll();
    select(QString());
}

void MainWindow::deleteClip(const QString &id) {
    const AnimClip *c = m_project.clip(id);
    if (!c) return;
    const QString obj = c->objectId;
    pushUndo();
    m_project.removeClip(id);
    markDirty();
    refreshAll();
    select(obj);
}

void MainWindow::deleteAudio(const QString &id) {
    if (!m_project.audioClip(id)) return;
    pushUndo();
    m_project.removeAudio(id);
    markDirty();
    refreshAll();
    select(QString());
}

void MainWindow::duplicateSelection() {
    if (const AnimClip *c = m_project.clip(m_selClip)) {
        pushUndo();
        AnimClip copy = *c;
        copy.id = m_project.newClipId();
        copy.start = c->end();
        m_project.clips.push_back(copy);
        markDirty();
        refreshAll();
        select(copy.objectId, copy.id);
    } else if (const SceneObject *o = m_project.object(m_selObject)) {
        pushUndo();
        SceneObject copy = *o;
        copy.id = m_project.newObjectId();
        copy.name = o->name + tr(" copy");
        copy.x += 0.5;
        copy.y -= 0.5;
        const auto clips = m_project.clipsFor(o->id);
        std::vector<AnimClip> newClips;
        for (const AnimClip *c : clips) {
            AnimClip nc = *c;
            nc.objectId = copy.id;
            newClips.push_back(nc);
        }
        m_project.objects.push_back(copy);
        for (AnimClip &nc : newClips) {
            nc.id = m_project.newClipId();
            m_project.clips.push_back(nc);
        }
        markDirty();
        refreshAll();
        select(copy.id);
    }
}

void MainWindow::addAudioFiles(const QStringList &paths, double time) {
    if (paths.isEmpty()) return;
    pushUndo();
    QString lastId;
    double t = time;
    for (const QString &path : paths) {
        AudioClip a;
        a.id = m_project.newAudioId();
        a.path = QFileInfo(path).absoluteFilePath();
        a.start = t;
        if (const Waveform *w = m_audio.waveform(a.path); w && w->duration > 0) a.duration = w->duration;
        m_project.audio.push_back(a);
        lastId = a.id;
        if (a.duration > 0) t += a.duration;   // several files play one after another
    }
    markDirty();
    refreshAll();
    select(QString(), QString(), lastId);
}

void MainWindow::addAudioDialog() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Add audio"), QSettings().value(QStringLiteral("lastAudioDir")).toString(),
        tr("Audio files (*.wav *.mp3 *.ogg *.flac *.m4a *.aac *.aiff *.opus);;All files (*)"));
    if (files.isEmpty()) return;
    QSettings().setValue(QStringLiteral("lastAudioDir"), QFileInfo(files.first()).absolutePath());
    addAudioFiles(files, m_time);
}

void MainWindow::replaceAudio(const QString &id) {
    AudioClip *a = m_project.audioClip(id);
    if (!a) return;
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Replace audio"), QFileInfo(a->path).absolutePath(),
        tr("Audio files (*.wav *.mp3 *.ogg *.flac *.m4a *.aac *.aiff *.opus);;All files (*)"));
    if (file.isEmpty()) return;
    pushUndo();
    a->path = QFileInfo(file).absoluteFilePath();
    a->duration = 0.0;
    if (const Waveform *w = m_audio.waveform(a->path); w && w->duration > 0) a->duration = w->duration;
    markDirty();
    refreshAll();
}

void MainWindow::onWaveformReady(const QString &path, double duration) {
    bool changed = false;
    for (AudioClip &a : m_project.audio) {
        if (a.path == path && std::abs(a.duration - duration) > 1e-3) {
            a.duration = duration;
            changed = true;
        }
    }
    if (changed) refreshAll();
    else m_timeline->viewport()->update();
}

// ---------------------------------------------------------------------------
// Playback
// ---------------------------------------------------------------------------

void MainWindow::togglePlay() {
    if (m_playing) {
        stopPlayback();
        return;
    }
    if (m_time >= m_project.effectiveLength() - 1e-3) setTime(0.0);
    m_playing = true;
    m_playStartTime = m_time;
    m_playClock.start();
    m_audio.play(m_time);
    m_playTimer.start();
    m_actPlay->setIcon(transportIcon(QStringLiteral("pause")));
    m_playButton->setIcon(transportIcon(QStringLiteral("pause"), QColor("#1C1E23")));
}

void MainWindow::stopPlayback() {
    if (!m_playing) return;
    m_playing = false;
    m_playTimer.stop();
    m_audio.stop();
    m_actPlay->setIcon(transportIcon(QStringLiteral("play")));
    m_playButton->setIcon(transportIcon(QStringLiteral("play"), QColor("#1C1E23")));
}

void MainWindow::onPlayTick() {
    const double t = m_playStartTime + m_playClock.elapsed() / 1000.0;
    const double end = m_project.effectiveLength();
    if (t >= end) {
        if (m_loopButton->isChecked()) {
            m_playStartTime = 0.0;
            m_playClock.restart();
            setTime(0.0);
            m_audio.play(0.0);
            return;
        }
        setTime(end);
        stopPlayback();
        return;
    }
    setTime(t);
    m_audio.tick(t);
}

void MainWindow::stepFrames(int frames) {
    stopPlayback();
    const double frame = 1.0 / kPreviewFps;
    setTime(std::round(m_time / frame + frames) * frame);
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

bool MainWindow::maybeSave() {
    if (!m_dirty) return true;
    const auto answer = QMessageBox::warning(this, tr("Unsaved changes"),
                                             tr("Do you want to save your changes to this project?"),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save) return save();
    return answer == QMessageBox::Discard;
}

void MainWindow::newProject() {
    if (!maybeSave()) return;
    stopPlayback();
    m_project = Project();
    m_path.clear();
    m_undo.clear();
    m_redo.clear();
    m_dirty = false;
    setTime(0.0);
    refreshAll();
    select(QString());
    updateTitle();
}

bool MainWindow::openProject(const QString &path) {
    Project p;
    QString error;
    if (!Project::load(path, p, &error)) {
        QMessageBox::critical(this, tr("Could not open project"), error);
        return false;
    }
    stopPlayback();
    m_project = p;
    m_path = path.startsWith(QLatin1Char(':')) ? QString() : QFileInfo(path).absoluteFilePath();
    m_undo.clear();
    m_redo.clear();
    m_dirty = false;
    setTime(0.0);
    refreshAll();
    select(QString());
    updateTitle();
    if (!m_path.isEmpty()) QSettings().setValue(QStringLiteral("lastProjectDir"), QFileInfo(m_path).absolutePath());
    return true;
}

void MainWindow::openDialog() {
    if (!maybeSave()) return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open project"), QSettings().value(QStringLiteral("lastProjectDir")).toString(), tr(kFileFilter));
    if (!path.isEmpty()) openProject(path);
}

void MainWindow::loadExample() {
    if (!maybeSave()) return;
    if (openProject(QStringLiteral(":/examples/demo.mforge")))
        statusBar()->showMessage(tr("Example loaded. Press Space to play, or Render to make the video."), 6000);
}

bool MainWindow::save() {
    if (m_path.isEmpty()) return saveAs();
    QString error;
    if (!m_project.save(m_path, &error)) {
        QMessageBox::critical(this, tr("Could not save"), error);
        return false;
    }
    m_dirty = false;
    updateTitle();
    statusBar()->showMessage(tr("Saved %1").arg(QFileInfo(m_path).fileName()), 3000);
    return true;
}

bool MainWindow::saveAs() {
    QString suggested = QSettings().value(QStringLiteral("lastProjectDir"), QDir::homePath()).toString() +
                        QLatin1Char('/') + (m_project.title.isEmpty() ? tr("Untitled") : m_project.title) +
                        QStringLiteral(".mforge");
    QString path = QFileDialog::getSaveFileName(this, tr("Save project"), suggested, tr(kFileFilter));
    if (path.isEmpty()) return false;
    if (!path.endsWith(QStringLiteral(".mforge"))) path += QStringLiteral(".mforge");
    m_path = path;
    QSettings().setValue(QStringLiteral("lastProjectDir"), QFileInfo(path).absolutePath());
    return save();
}

void MainWindow::exportScript() {
    const QString base = m_path.isEmpty() ? QDir::homePath() + QLatin1Char('/') + ManimGenerator::pythonClassName(m_project)
                                          : QFileInfo(m_path).absolutePath() + QLatin1Char('/') +
                                                QFileInfo(m_path).completeBaseName();
    QString path = QFileDialog::getSaveFileName(this, tr("Export Manim script"), base + QStringLiteral(".py"),
                                                tr("Python script (*.py)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".py"))) path += QStringLiteral(".py");
    QString error;
    if (!ManimGenerator::writeScript(m_project, path, &error)) {
        QMessageBox::critical(this, tr("Could not export"), error);
        return;
    }
    statusBar()->showMessage(tr("Exported %1. Render it with: manim -pqm \"%1\" %2")
                                 .arg(QFileInfo(path).fileName(), ManimGenerator::pythonClassName(m_project)),
                             8000);
}

// ---------------------------------------------------------------------------
// Render
// ---------------------------------------------------------------------------

QString MainWindow::renderFolder() const {
    QString safe = m_path.isEmpty() ? m_project.title : QFileInfo(m_path).completeBaseName();
    safe.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), QStringLiteral("_"));
    if (safe.isEmpty()) safe = QStringLiteral("untitled");
    if (!m_path.isEmpty()) return QFileInfo(m_path).absolutePath() + QLatin1Char('/') + safe + QStringLiteral("_render");
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/ManimForge/") + safe;
}

void MainWindow::render() {
    if (m_render.isRunning()) return;
    if (m_project.objects.empty()) {
        QMessageBox::information(this, tr("Nothing to render"), tr("Add at least one object first."));
        return;
    }
    stopPlayback();

    const QString folder = renderFolder();
    QDir().mkpath(folder);
    QString stem = QFileInfo(folder).fileName();
    if (stem.endsWith(QStringLiteral("_render"))) stem.chop(7);
    const QString script = folder + QLatin1Char('/') + stem + QStringLiteral(".py");
    QString error;
    if (!ManimGenerator::writeScript(m_project, script, &error)) {
        QMessageBox::critical(this, tr("Could not write the Manim script"), error);
        return;
    }

    m_log->clear();
    for (const QString &w : m_project.validate()) m_log->appendPlainText(tr("Warning: ") + w);
    m_logDock->show();
    m_logDock->raise();
    m_progress->setVisible(true);
    m_progress->setRange(0, 0);
    m_cancelRender->setVisible(true);
    m_actRender->setEnabled(false);
    statusBar()->showMessage(tr("Rendering with Manim…"));

    const auto quality = static_cast<RenderRunner::Quality>(m_quality->currentData().toInt());
    m_render.start(SettingsDialog::manimCommand(), script, ManimGenerator::pythonClassName(m_project),
                   folder + QStringLiteral("/media"), quality);
}

void MainWindow::onRenderFinished(bool ok, const QString &videoPath) {
    m_progress->setVisible(false);
    m_cancelRender->setVisible(false);
    m_actRender->setEnabled(true);

    if (!ok) {
        statusBar()->showMessage(tr("Render failed. See the render log for details."), 8000);
        m_logDock->show();
        m_logDock->raise();
        return;
    }
    statusBar()->showMessage(tr("Render finished: %1").arg(videoPath), 10000);

    QMessageBox box(this);
    box.setWindowTitle(tr("Render finished"));
    box.setIcon(QMessageBox::Information);
    box.setText(tr("Your video is ready."));
    box.setInformativeText(videoPath.isEmpty() ? tr("Manim finished, but the video file could not be located.")
                                               : videoPath);
    QPushButton *open = videoPath.isEmpty() ? nullptr : box.addButton(tr("Play video"), QMessageBox::AcceptRole);
    QPushButton *folder = box.addButton(tr("Show folder"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (open && box.clickedButton() == open) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(videoPath));
    } else if (box.clickedButton() == folder) {
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(videoPath.isEmpty() ? renderFolder() : QFileInfo(videoPath).absolutePath()));
    }
}

// ---------------------------------------------------------------------------
// Misc
// ---------------------------------------------------------------------------

void MainWindow::showSettings() {
    SettingsDialog dlg(this);
    dlg.exec();
}

void MainWindow::showAbout() {
    QMessageBox::about(
        this, tr("About ManimForge"),
        tr("<h3>ManimForge %1</h3>"
           "<p>A visual editor for <a href='https://www.manim.community'>Manim</a> animations: "
           "place objects, arrange animations and audio on a timeline, and render with Manim.</p>"
           "<p>Written by Aiden Azarnoush<br>"
           "<a href='https://aiden-azarnoush.github.io'>aiden-azarnoush.github.io</a></p>"
           "<p>Manim is developed by the Manim Community and Grant Sanderson (3Blue1Brown). "
           "ManimForge is an independent project.</p>")
            .arg(QApplication::applicationVersion()));
}

void MainWindow::closeEvent(QCloseEvent *e) {
    if (!maybeSave()) {
        e->ignore();
        return;
    }
    m_render.cancel();
    QSettings settings;
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
    settings.setValue(QStringLiteral("windowState"), saveState());
    e->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e) {
    if (!e->mimeData()->hasUrls()) return;
    for (const QUrl &u : e->mimeData()->urls()) {
        const QString f = u.toLocalFile();
        if (f.endsWith(QStringLiteral(".mforge")) || TimelineWidget::isAudioFile(f)) {
            e->acceptProposedAction();
            return;
        }
    }
}

void MainWindow::dropEvent(QDropEvent *e) {
    QStringList audio;
    for (const QUrl &u : e->mimeData()->urls()) {
        const QString f = u.toLocalFile();
        if (f.endsWith(QStringLiteral(".mforge"))) {
            if (maybeSave()) openProject(f);
            return;
        }
        if (TimelineWidget::isAudioFile(f)) audio << f;
    }
    addAudioFiles(audio, m_time);
}
