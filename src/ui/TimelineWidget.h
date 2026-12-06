// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// The timeline: one track per object holding its animation clips, plus audio
// tracks. Clips are moved by dragging and resized by dragging their edges.

#pragma once

#include "model/Project.h"

#include <QAbstractScrollArea>

class AudioEngine;

class TimelineWidget : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit TimelineWidget(Project *project, AudioEngine *audio, QWidget *parent = nullptr);

    void setTime(double t);
    void setSelection(const QString &objectId, const QString &clipId, const QString &audioId);
    void zoomBy(double factor);
    void zoomToFit();   // show the whole video
    void refresh();   // call after the project changed

    static bool isAudioFile(const QString &path);
    static QColor clipColor(AnimType t);

signals:
    void timeChanged(double t);
    void objectSelected(const QString &objectId);
    void clipSelected(const QString &clipId);
    void audioSelected(const QString &audioId);
    void editStarted(const QString &key);
    void edited();
    void requestAddClip(const QString &objectId, double time, AnimType type);
    void requestDeleteClip(const QString &clipId);
    void requestDuplicateClip(const QString &clipId);
    void requestDeleteObject(const QString &objectId);
    void requestDeleteAudio(const QString &audioId);
    void requestAddAudioFiles(const QStringList &paths, double time);
    void requestAddAudioDialog();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    enum class RowKind { Object, Audio, AddAudio };
    struct Row {
        RowKind kind;
        QString id;
        int top = 0;      // content y (before scrolling)
        int height = 0;
    };
    enum class HitKind { None, Ruler, Header, Empty, ClipBody, ClipStart, ClipEnd, Audio, AddAudio };
    struct Hit {
        HitKind kind = HitKind::None;
        int row = -1;
        QString id;       // object / clip / audio id
    };
    enum class DragMode { None, Scrub, MoveClip, ResizeStart, ResizeEnd, MoveAudio, ReorderRow };

    QVector<Row> buildRows() const;
    void updateScrollBars();
    double xForTime(double t) const;
    double timeForX(double x) const;
    int rowAtY(int y) const;
    QRectF clipRect(const AnimClip &c, const Row &row) const;
    QRectF audioRect(const AudioClip &a, const Row &row) const;
    Hit hitTest(const QPoint &pos) const;
    double snapTime(double t, const QString &ignoreId, bool enabled) const;
    double contentSeconds() const;
    void showAddMenu(const QString &objectId, double time, const QPoint &globalPos);

    Project *m_project;
    AudioEngine *m_audio;
    QVector<Row> m_rows;

    double m_time = 0.0;
    double m_pps = 90.0;   // pixels per second
    QString m_selObject, m_selClip, m_selAudio;

    DragMode m_drag = DragMode::None;
    QString m_dragId;
    double m_dragGrabOffset = 0.0;   // seconds between clip start and grab point
    double m_dragOrigStart = 0.0;
    double m_dragOrigEnd = 0.0;
    bool m_dragChanged = false;
    double m_dropTime = -1.0;
    int m_pressY = 0;
    int objectRowAtY(int y) const;   // index into m_rows of the object row under y, or -1

    static constexpr int kHeaderWidth = 160;
    static constexpr int kRulerHeight = 26;
    static constexpr int kRowHeight = 34;
    static constexpr int kAudioRowHeight = 48;
};
