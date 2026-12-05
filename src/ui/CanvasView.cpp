// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "ui/CanvasView.h"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kSqrt3 = 1.7320508075688772;
constexpr double kPi = 3.14159265358979323846;

// Manim draws stroke widths in hundredths of a unit, independent of scale.
double penWidth(const SceneObject &o, double ppu) { return std::max(0.75, o.strokeWidth * 0.01 * ppu); }

QColor withAlpha(QColor c, double a) {
    c.setAlphaF(static_cast<float>(std::clamp(a, 0.0, 1.0)));
    return c;
}

// Markers used by prettifyLatex() for superscripts and subscripts.
constexpr char16_t kSupStart = 0x0001;
constexpr char16_t kSubStart = 0x0002;
constexpr char16_t kScriptEnd = 0x0003;

// Text as a path, centred on the origin, in a y-down space where 100 = one em.
// Understands the super/subscript markers produced by prettifyLatex().
QPainterPath textPath(const QString &text, bool math) {
    QFont font(math ? QStringLiteral("Times New Roman") : QStringLiteral("Helvetica"));
    font.setStyleHint(math ? QFont::Serif : QFont::SansSerif);
    font.setItalic(math);
    font.setPixelSize(100);
    QFont small = font;
    small.setPixelSize(64);
    const QFontMetricsF fm(font), fmSmall(small);

    struct Run { QString text; int mode; };   // mode: 0 normal, 1 superscript, 2 subscript
    QPainterPath path;
    double y = 0.0;
    for (const QString &line : text.split('\n')) {
        QVector<Run> runs;
        int mode = 0;
        QString current;
        for (const QChar ch : line) {
            const char16_t u = ch.unicode();
            if (u == kSupStart || u == kSubStart || u == kScriptEnd) {
                if (!current.isEmpty()) runs.push_back({current, mode});
                current.clear();
                mode = u == kSupStart ? 1 : u == kSubStart ? 2 : 0;
            } else {
                current += ch;
            }
        }
        if (!current.isEmpty()) runs.push_back({current, mode});

        double width = 0.0;
        for (const Run &r : runs) width += r.mode ? fmSmall.horizontalAdvance(r.text) : fm.horizontalAdvance(r.text);
        double x = -width / 2.0;
        for (const Run &r : runs) {
            const double dy = r.mode == 1 ? -40.0 : r.mode == 2 ? 20.0 : 0.0;
            path.addText(QPointF(x, y + dy), r.mode ? small : font, r.text);
            x += r.mode ? fmSmall.horizontalAdvance(r.text) : fm.horizontalAdvance(r.text);
        }
        y += fm.lineSpacing();
    }
    const QPointF c = path.boundingRect().center();
    path.translate(-c);
    return path;
}

// Draws the first `fraction` of a path's outline (used for Create / Write previews).
void strokePartial(QPainter &p, const QPainterPath &devicePath, double fraction) {
    if (fraction >= 0.999) {
        p.drawPath(devicePath);
        return;
    }
    if (fraction <= 0.001) return;
    const QList<QPolygonF> polys = devicePath.toSubpathPolygons();
    double total = 0.0;
    for (const QPolygonF &poly : polys)
        for (int i = 1; i < poly.size(); ++i) total += QLineF(poly[i - 1], poly[i]).length();
    double remaining = total * fraction;
    for (const QPolygonF &poly : polys) {
        QPolygonF part;
        if (!poly.isEmpty()) part << poly.first();
        for (int i = 1; i < poly.size() && remaining > 0.0; ++i) {
            const QLineF seg(poly[i - 1], poly[i]);
            const double len = seg.length();
            if (len <= remaining) {
                part << poly[i];
                remaining -= len;
            } else {
                part << seg.pointAt(remaining / len);
                remaining = 0.0;
            }
        }
        if (part.size() > 1) p.drawPolyline(part);
        if (remaining <= 0.0) break;
    }
}

}  // namespace

CanvasView::CanvasView(Project *project, QWidget *parent) : QWidget(parent), m_project(project) {
    setMinimumSize(480, 270);
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void CanvasView::setTime(double t) {
    m_time = t;
    update();
}

void CanvasView::setSelection(const QString &objectId, const QString &clipId) {
    m_selectedObject = objectId;
    m_selectedClip = clipId;
    update();
}

void CanvasView::setShowGrid(bool on) {
    m_showGrid = on;
    update();
}

QRectF CanvasView::frameRect() const {
    const double margin = 16.0;
    const double aw = width() - 2 * margin, ah = height() - 2 * margin;
    const double aspect = Project::FrameWidth / Project::FrameHeight;
    double w = aw, h = aw / aspect;
    if (h > ah) {
        h = ah;
        w = ah * aspect;
    }
    return QRectF((width() - w) / 2.0, (height() - h) / 2.0, w, h);
}

double CanvasView::pixelsPerUnit() const { return frameRect().width() / Project::FrameWidth; }

QPointF CanvasView::toScreen(double x, double y) const {
    const QRectF f = frameRect();
    const double k = pixelsPerUnit();
    return {f.center().x() + x * k, f.center().y() - y * k};
}

QPointF CanvasView::toScene(const QPointF &s) const {
    const QRectF f = frameRect();
    const double k = pixelsPerUnit();
    return {(s.x() - f.center().x()) / k, (f.center().y() - s.y()) / k};
}

QString CanvasView::prettifyLatex(const QString &tex) {
    static const QList<QPair<QString, QString>> symbols = {
        {"alpha", "α"}, {"beta", "β"},    {"gamma", "γ"},  {"delta", "δ"},   {"epsilon", "ε"},
        {"theta", "θ"}, {"lambda", "λ"},  {"mu", "μ"},     {"pi", "π"},      {"rho", "ρ"},
        {"sigma", "σ"}, {"tau", "τ"},     {"phi", "φ"},    {"omega", "ω"},   {"Gamma", "Γ"},
        {"Delta", "Δ"}, {"Theta", "Θ"},   {"Lambda", "Λ"}, {"Sigma", "Σ"},   {"Phi", "Φ"},
        {"Omega", "Ω"}, {"infty", "∞"},   {"cdot", "·"},   {"times", "×"},   {"pm", "±"},
        {"leq", "≤"},   {"geq", "≥"},     {"neq", "≠"},    {"approx", "≈"},  {"int", "∫"},
        {"sum", "∑"},   {"prod", "∏"},    {"partial", "∂"}, {"nabla", "∇"},  {"sqrt", "√"},
        {"rightarrow", "→"}, {"to", "→"}, {"leftarrow", "←"}, {"in", "∈"},   {"forall", "∀"},
        {"exists", "∃"}, {"left", ""},    {"right", ""},   {"quad", "  "},
    };
    QString s = tex;
    s.replace(QRegularExpression(QStringLiteral("\\\\frac\\{([^{}]*)\\}\\{([^{}]*)\\}")),
              QStringLiteral("(\\1)/(\\2)"));
    for (const auto &sym : symbols)
        s.replace(QRegularExpression(QStringLiteral("\\\\%1(?![A-Za-z])").arg(sym.first)), sym.second);

    // Superscripts and subscripts become markers that textPath() draws raised or lowered.
    static const QRegularExpression script(QStringLiteral("([\\^_])(?:\\{([^{}]*)\\}|(\\\\?\\w|.))"));
    QString result;
    qsizetype last = 0;
    auto it = script.globalMatch(s);
    while (it.hasNext()) {
        const auto m = it.next();
        result += s.mid(last, m.capturedStart() - last);
        const QString body = m.capturedLength(2) > 0 || m.captured(0).contains('{') ? m.captured(2) : m.captured(3);
        result += QChar(m.captured(1) == QLatin1String("^") ? kSupStart : kSubStart);
        result += body;
        result += QChar(kScriptEnd);
        last = m.capturedEnd();
    }
    result += s.mid(last);
    result.remove('{').remove('}');
    result.replace(QStringLiteral("\\,"), QStringLiteral(" ")).replace(QStringLiteral("\\;"), QStringLiteral(" "));
    result.replace(QStringLiteral("\\\\"), QStringLiteral("\n"));
    result.remove('\\');
    return result;
}

void CanvasView::paintObject(QPainter &p, const SceneObject &obj, const ObjState &st,
                             const QPointF &center, double ppu, QRectF *boundsOut) {
    const double k = ppu * st.scale;
    QTransform t;   // local Manim units (y up) -> screen
    t.translate(center.x(), center.y());
    t.scale(k, -k);
    t.rotate(st.rotation);

    const QColor stroke = withAlpha(st.strokeColor, st.opacity);
    const double fillAlpha = obj.fillOpacity * st.opacity * st.draw;
    QPen pen(stroke, penWidth(obj, ppu), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);

    QPainterPath outline;   // stroked (and filled when closed)
    QPainterPath solid;     // always filled with the stroke colour (arrow tips)
    bool closed = true;
    const double w = obj.width, h = obj.height;

    switch (obj.type) {
    case ObjType::Text:
    case ObjType::MathTex: {
        const bool math = obj.type == ObjType::MathTex;
        QPainterPath path = textPath(math ? prettifyLatex(obj.text) : obj.text, math);
        if (st.draw < 0.999) {
            const QRectF b = path.boundingRect();
            QPainterPath reveal;
            reveal.addRect(QRectF(b.left() - 1, b.top() - 1, (b.width() + 2) * st.draw, b.height() + 2));
            path = path.intersected(reveal);
        }
        // Manim units per em, roughly matched to what Manim renders for Text and MathTex.
        const double em = obj.fontSize * (math ? 0.0118 : 0.0165);
        QTransform tt;
        tt.translate(center.x(), center.y());
        tt.rotate(-st.rotation);
        tt.scale(em * k / 100.0, em * k / 100.0);
        const QPainterPath dev = tt.map(path);
        p.fillPath(dev, withAlpha(st.fillColor, st.opacity));   // Manim text is always fully opaque
        if (boundsOut) *boundsOut = tt.map(textPath(math ? prettifyLatex(obj.text) : obj.text, math)).boundingRect();
        return;
    }
    case ObjType::Circle:
        outline.addEllipse(QPointF(0, 0), w / 2.0, w / 2.0);
        break;
    case ObjType::Square:
        outline.addRect(QRectF(-w / 2.0, -w / 2.0, w, w));
        break;
    case ObjType::Rectangle:
        outline.addRect(QRectF(-w / 2.0, -h / 2.0, w, h));
        break;
    case ObjType::Triangle: {
        const double r = w / kSqrt3;
        QPolygonF tri;
        for (double a : {90.0, 210.0, 330.0}) {
            const double rad = a * kPi / 180.0;
            tri << QPointF(r * std::cos(rad), r * std::sin(rad) - r / 4.0);  // centre the bounding box
        }
        tri << tri.first();
        outline.addPolygon(tri);
        outline.closeSubpath();
        break;
    }
    case ObjType::Dot: {
        QPainterPath dot;
        dot.addEllipse(QPointF(0, 0), w / 2.0, w / 2.0);
        const QPainterPath dev = t.map(dot);
        p.fillPath(dev, withAlpha(st.fillColor, st.opacity * st.draw));
        if (boundsOut) *boundsOut = dev.boundingRect();
        return;
    }
    case ObjType::Line:
        closed = false;
        outline.moveTo(-w / 2.0, 0);
        outline.lineTo(w / 2.0, 0);
        break;
    case ObjType::Arrow: {
        closed = false;
        const double tip = std::min(0.35, 0.25 * w);
        outline.moveTo(-w / 2.0, 0);
        outline.lineTo(w / 2.0 - tip * 0.9, 0);
        QPolygonF head;
        head << QPointF(w / 2.0, 0) << QPointF(w / 2.0 - tip, tip / 2.0) << QPointF(w / 2.0 - tip, -tip / 2.0);
        solid.addPolygon(head);
        solid.closeSubpath();
        break;
    }
    case ObjType::Axes: {
        closed = false;
        const double tip = 0.25;
        outline.moveTo(-w / 2.0, 0);
        outline.lineTo(w / 2.0 - tip * 0.9, 0);
        outline.moveTo(0, -h / 2.0);
        outline.lineTo(0, h / 2.0 - tip * 0.9);
        for (int i = -5; i <= 5; ++i) {
            if (i == 0) continue;
            const double x = i * w / 10.0 * 0.95;
            outline.moveTo(x, -0.08);
            outline.lineTo(x, 0.08);
        }
        for (int i = -3; i <= 3; ++i) {
            if (i == 0) continue;
            const double y = i * h / 6.0 * 0.95;
            outline.moveTo(-0.08, y);
            outline.lineTo(0.08, y);
        }
        QPolygonF hx, hy;
        hx << QPointF(w / 2.0, 0) << QPointF(w / 2.0 - tip, tip / 2.5) << QPointF(w / 2.0 - tip, -tip / 2.5);
        hy << QPointF(0, h / 2.0) << QPointF(tip / 2.5, h / 2.0 - tip) << QPointF(-tip / 2.5, h / 2.0 - tip);
        solid.addPolygon(hx);
        solid.addPolygon(hy);
        break;
    }
    }

    // Manim rotates a shape first and then centres its bounding box on (x, y), so do the same.
    QTransform rs;
    rs.scale(k, -k);
    rs.rotate(st.rotation);
    QRectF box = rs.map(outline).boundingRect();
    if (!solid.isEmpty()) box = box.united(rs.map(solid).boundingRect());
    t = rs * QTransform::fromTranslate(center.x() - box.center().x(), center.y() - box.center().y());

    const QPainterPath devOutline = t.map(outline);
    if (closed && fillAlpha > 0.001) p.fillPath(devOutline, withAlpha(st.fillColor, fillAlpha));
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    strokePartial(p, devOutline, st.draw);
    QRectF bounds = devOutline.boundingRect();
    if (!solid.isEmpty()) {
        const QPainterPath devSolid = t.map(solid);
        if (st.draw > 0.95) p.fillPath(devSolid, stroke);
        bounds = bounds.united(devSolid.boundingRect());
    }
    if (boundsOut) *boundsOut = bounds.adjusted(-pen.widthF(), -pen.widthF(), pen.widthF(), pen.widthF());
}

void CanvasView::drawGrid(QPainter &p, const QRectF &frame) {
    const double k = pixelsPerUnit();
    p.save();
    p.setClipRect(frame);
    QPen minor(QColor(255, 255, 255, 18), 1.0);
    QPen axis(QColor(255, 255, 255, 45), 1.0);
    const QPointF c = frame.center();
    for (int i = -8; i <= 8; ++i) {
        p.setPen(i == 0 ? axis : minor);
        p.drawLine(QPointF(c.x() + i * k, frame.top()), QPointF(c.x() + i * k, frame.bottom()));
    }
    for (int j = -4; j <= 4; ++j) {
        p.setPen(j == 0 ? axis : minor);
        p.drawLine(QPointF(frame.left(), c.y() - j * k), QPointF(frame.right(), c.y() - j * k));
    }
    p.restore();
}

void CanvasView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().color(QPalette::Window).darker(140));

    const QRectF frame = frameRect();
    p.fillRect(frame, m_project->background);
    if (m_showGrid) drawGrid(p, frame);

    const double ppu = pixelsPerUnit();
    m_bounds.clear();
    m_paintOrder.clear();

    p.save();
    p.setClipRect(frame.adjusted(-1, -1, 1, 1));
    for (const SceneObject &obj : m_project->objects) {
        ObjState st = Evaluator::stateAt(*m_project, obj, m_time);
        const bool selected = obj.id == m_selectedObject;
        if (!st.visible || st.opacity <= 0.001 || st.draw <= 0.001) {
            if (!selected) continue;
            // Show a faint ghost of a hidden object while it is selected.
            st.visible = true;
            st.opacity = 0.25;
            st.draw = 1.0;
        }
        QRectF bounds;
        paintObject(p, obj, st, toScreen(st.x, st.y), ppu, &bounds);
        m_bounds.insert(obj.id, bounds);
        m_paintOrder << obj.id;
    }
    p.restore();

    // Frame border
    p.setPen(QPen(QColor(255, 255, 255, 60), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(frame);

    // Selection
    if (m_bounds.contains(m_selectedObject)) {
        const QRectF b = m_bounds.value(m_selectedObject).adjusted(-5, -5, 5, 5);
        p.setPen(QPen(QColor("#4DA3FF"), 1.5, Qt::DashLine));
        p.drawRect(b);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#4DA3FF"));
        for (const QPointF &c : {b.topLeft(), b.topRight(), b.bottomLeft(), b.bottomRight()})
            p.drawRect(QRectF(c - QPointF(3, 3), QSizeF(6, 6)));
    }

    // Target marker for a selected "Move To" clip
    if (const AnimClip *c = m_project->clip(m_selectedClip); c && c->type == AnimType::MoveTo) {
        const ObjState before = Evaluator::stateBefore(*m_project, *c);
        const QPointF from = toScreen(before.x, before.y);
        const QPointF to = toScreen(c->targetX, c->targetY);
        p.setPen(QPen(QColor("#FFB74D"), 1.5, Qt::DashLine));
        p.drawLine(from, to);
        p.setPen(QPen(QColor("#FFB74D"), 2.0));
        p.drawLine(to + QPointF(-8, 0), to + QPointF(8, 0));
        p.drawLine(to + QPointF(0, -8), to + QPointF(0, 8));
        p.drawEllipse(to, 5, 5);
    }

    // Empty-stage hint
    if (m_project->objects.empty()) {
        p.setPen(QColor(255, 255, 255, 120));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 1.3);
        p.setFont(f);
        p.drawText(frame, Qt::AlignCenter,
                   tr("Add an object from the toolbar to get started\n(Text, LaTeX, Circle, Square, …)"));
    }

    // Coordinates under the cursor
    p.setFont(font());
    p.setPen(QColor(255, 255, 255, 140));
    const QString info = m_hovering ? QStringLiteral("x = %1   y = %2")
                                          .arg(m_hoverScene.x(), 0, 'f', 2)
                                          .arg(m_hoverScene.y(), 0, 'f', 2)
                                    : QString();
    p.drawText(QRectF(frame.left(), frame.bottom() + 1, frame.width(), 15), Qt::AlignRight | Qt::AlignVCenter, info);
}

QString CanvasView::hitTest(const QPointF &pos) const {
    for (int i = m_paintOrder.size() - 1; i >= 0; --i) {
        const QString &id = m_paintOrder.at(i);
        if (m_bounds.value(id).adjusted(-4, -4, 4, 4).contains(pos)) return id;
    }
    return QString();
}

AnimClip *CanvasView::selectedMoveClip() {
    // Dragging edits "where the object is right now": the selected Move To clip,
    // or else the latest Move To clip that has already started.
    if (AnimClip *c = m_project->clip(m_selectedClip);
        c && c->type == AnimType::MoveTo && c->objectId == m_selectedObject)
        return c;
    AnimClip *best = nullptr;
    for (AnimClip &c : m_project->clips) {
        if (c.objectId == m_selectedObject && c.type == AnimType::MoveTo && c.start <= m_time + 1e-6) {
            if (!best || c.start >= best->start) best = &c;
        }
    }
    return best;
}

void CanvasView::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    const QString id = hitTest(e->position());
    emit objectClicked(id);   // the main window updates the selection
    if (id.isEmpty()) return;

    m_selectedObject = id;
    SceneObject *obj = m_project->object(id);
    if (!obj) return;

    AnimClip *move = selectedMoveClip();
    m_dragMovesClipTarget = move != nullptr;
    m_dragStartValue = move ? QPointF(move->targetX, move->targetY) : QPointF(obj->x, obj->y);
    m_dragStartScene = toScene(e->position());
    m_dragging = false;
    setCursor(Qt::ClosedHandCursor);
}

void CanvasView::mouseMoveEvent(QMouseEvent *e) {
    m_hoverScene = toScene(e->position());
    m_hovering = frameRect().contains(e->position());

    if ((e->buttons() & Qt::LeftButton) && !m_selectedObject.isEmpty() && cursor().shape() == Qt::ClosedHandCursor) {
        SceneObject *obj = m_project->object(m_selectedObject);
        if (!obj) return;
        if (!m_dragging) {
            m_dragging = true;
            static int gesture = 0;   // each drag is its own undo step
            emit editStarted(QStringLiteral("drag:%1:%2").arg(m_selectedObject).arg(++gesture));
        }
        QPointF v = m_dragStartValue + (m_hoverScene - m_dragStartScene);
        if (e->modifiers() & Qt::ShiftModifier) {   // snap to quarter units
            v.setX(std::round(v.x() * 4.0) / 4.0);
            v.setY(std::round(v.y() * 4.0) / 4.0);
        }
        AnimClip *move = m_dragMovesClipTarget ? selectedMoveClip() : nullptr;
        if (move) {
            move->targetX = v.x();
            move->targetY = v.y();
        } else {
            obj->x = v.x();
            obj->y = v.y();
        }
        emit edited();
    }
    update();
}

void CanvasView::mouseReleaseEvent(QMouseEvent *) {
    m_dragging = false;
    unsetCursor();
}

void CanvasView::leaveEvent(QEvent *) {
    m_hovering = false;
    update();
}

void CanvasView::keyPressEvent(QKeyEvent *e) {
    SceneObject *obj = m_project->object(m_selectedObject);
    if (!obj) {
        QWidget::keyPressEvent(e);
        return;
    }
    const double step = (e->modifiers() & Qt::ShiftModifier) ? 1.0 : 0.1;
    double dx = 0, dy = 0;
    switch (e->key()) {
    case Qt::Key_Left: dx = -step; break;
    case Qt::Key_Right: dx = step; break;
    case Qt::Key_Up: dy = step; break;
    case Qt::Key_Down: dy = -step; break;
    default: QWidget::keyPressEvent(e); return;
    }
    emit editStarted(QStringLiteral("nudge:") + obj->id);
    if (AnimClip *move = selectedMoveClip()) {
        move->targetX += dx;
        move->targetY += dy;
    } else {
        obj->x += dx;
        obj->y += dy;
    }
    emit edited();
    update();
}
