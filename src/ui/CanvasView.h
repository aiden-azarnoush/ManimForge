// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// The stage: shows the Manim frame at the current time, lets you select objects
// and drag them around. Positions are edited in Manim units.

#pragma once

#include "model/Evaluator.h"
#include "model/Project.h"

#include <QHash>
#include <QPointF>
#include <QWidget>

class CanvasView : public QWidget {
    Q_OBJECT
public:
    explicit CanvasView(Project *project, QWidget *parent = nullptr);

    void setTime(double t);
    void setSelection(const QString &objectId, const QString &clipId);
    void setShowGrid(bool on);
    bool showGrid() const { return m_showGrid; }

    // Draws one object (used by the canvas and for toolbar icons).
    static void paintObject(QPainter &p, const SceneObject &obj, const ObjState &state,
                            const QPointF &center, double pixelsPerUnit, QRectF *boundsOut = nullptr);

    // Turns LaTeX source into a readable approximation for the preview.
    static QString prettifyLatex(const QString &tex);

signals:
    void objectClicked(const QString &objectId);   // empty when the background was clicked
    void editStarted(const QString &key);          // before a change (for undo)
    void edited();                                 // after a change

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void leaveEvent(QEvent *) override;

private:
    QRectF frameRect() const;
    double pixelsPerUnit() const;
    QPointF toScreen(double x, double y) const;
    QPointF toScene(const QPointF &screen) const;
    QString hitTest(const QPointF &pos) const;
    AnimClip *selectedMoveClip();
    void drawGrid(QPainter &p, const QRectF &frame);

    Project *m_project;
    double m_time = 0.0;
    QString m_selectedObject;
    QString m_selectedClip;
    bool m_showGrid = true;

    QHash<QString, QRectF> m_bounds;   // screen bounds from the last paint, by object id
    QStringList m_paintOrder;

    bool m_dragging = false;
    bool m_dragMovesClipTarget = false;
    QPointF m_dragStartScene;
    QPointF m_dragStartValue;
    QPointF m_hoverScene;
    bool m_hovering = false;
};
