// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#pragma once

#include "audio/AudioEngine.h"
#include "model/Project.h"
#include "render/RenderRunner.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QMainWindow>
#include <QTimer>
#include <QVector>

class CanvasView;
class InspectorPanel;
class TimelineWidget;
class QAction;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QDockWidget;
class QToolButton;
class QVBoxLayout;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    bool openProject(const QString &path);
    void loadExampleProject() { loadExample(); }
    void setPlayhead(double t) { setTime(t); }
    void selectObject(const QString &id) { select(id); }

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    // Setup
    void createActions();
    void createToolbar();
    QWidget *createTransportBar();
    void createDocks();
    QIcon objectIcon(ObjType type) const;

    // Selection, time, refresh
    void select(const QString &objectId, const QString &clipId = QString(), const QString &audioId = QString());
    void setTime(double t);
    void refreshAll();
    void updateTitle();
    void updateTimeLabel();

    // Editing and undo
    void beginEdit(const QString &key);   // snapshot for undo (merges rapid edits with the same key)
    void pushUndo();
    void markDirty();
    void onEdited();
    void undo();
    void redo();
    void restoreSnapshot(const QJsonObject &snap);

    // Commands
    void addObject(ObjType type);
    void addClip(const QString &objectId, double time, AnimType type);
    void deleteSelection();
    void deleteObject(const QString &id);
    void deleteClip(const QString &id);
    void deleteAudio(const QString &id);
    void duplicateSelection();
    void addAudioFiles(const QStringList &paths, double time);
    void addAudioDialog();
    void replaceAudio(const QString &id);
    void onWaveformReady(const QString &path, double duration);

    // Playback
    void togglePlay();
    void stopPlayback();
    void onPlayTick();
    void stepFrames(int frames);

    // Files
    bool maybeSave();
    void newProject();
    void openDialog();
    bool save();
    bool saveAs();
    void exportScript();
    void loadExample();

    // Render
    void render();
    void onRenderFinished(bool ok, const QString &videoPath);
    QString renderFolder() const;

    void showSettings();
    void showAbout();

    Project m_project;
    QString m_path;
    bool m_dirty = false;
    double m_time = 0.0;
    QString m_selObject, m_selClip, m_selAudio;

    QVector<QJsonObject> m_undo, m_redo;
    QString m_lastEditKey;
    QElapsedTimer m_lastEditTimer;

    QTimer m_playTimer;
    QElapsedTimer m_playClock;
    double m_playStartTime = 0.0;
    bool m_playing = false;

    AudioEngine m_audio;
    RenderRunner m_render;

    CanvasView *m_canvas = nullptr;
    TimelineWidget *m_timeline = nullptr;
    InspectorPanel *m_inspector = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QDockWidget *m_logDock = nullptr;
    QLabel *m_timeLabel = nullptr;
    QVBoxLayout *m_timelineLayout = nullptr;
    QToolButton *m_playButton = nullptr;
    QToolButton *m_loopButton = nullptr;
    QComboBox *m_quality = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_cancelRender = nullptr;

    QAction *m_actPlay = nullptr;
    QAction *m_actUndo = nullptr;
    QAction *m_actRedo = nullptr;
    QAction *m_actRender = nullptr;
    QAction *m_actGrid = nullptr;
};
