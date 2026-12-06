// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "ui/TimelineWidget.h"

#include "audio/AudioEngine.h"

#include <QContextMenuEvent>
#include <QFileInfo>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QUrl>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace {
constexpr int kLeftPad = 10;   // pixels between the header and time 0
constexpr double kMinClip = 0.1;

QString formatSeconds(double s, double step) {
    if (step >= 1.0) {
        const int total = static_cast<int>(std::round(s));
        if (total >= 60) return QStringLiteral("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QLatin1Char('0'));
        return QStringLiteral("%1s").arg(total);
    }
    return QStringLiteral("%1s").arg(s, 0, 'f', step >= 0.25 ? 2 : 1);
}
}  // namespace

TimelineWidget::TimelineWidget(Project *project, AudioEngine *audio, QWidget *parent)
    : QAbstractScrollArea(parent), m_project(project), m_audio(audio) {
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setMinimumHeight(160);
    setFocusPolicy(Qt::ClickFocus);
    refresh();
}

bool TimelineWidget::isAudioFile(const QString &path) {
    static const QStringList exts = {"wav", "mp3", "ogg", "flac", "m4a", "aac", "aiff", "aif", "opus"};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

QColor TimelineWidget::clipColor(AnimType t) {
    if (animIsIntroducer(t)) return QColor("#3F9A5B");
    if (animIsRemover(t)) return QColor("#B5484B");
    switch (t) {
    case AnimType::MoveTo:
    case AnimType::Scale:
    case AnimType::Rotate: return QColor("#3C78C2");
    case AnimType::ChangeColor: return QColor("#8A55C2");
    case AnimType::Indicate: return QColor("#C2862F");
    default: return QColor("#5F6B7A");
    }
}

void TimelineWidget::setTime(double t) {
    m_time = t;
    // Keep the playhead in view while playing.
    const double x = xForTime(t);
    const int w = viewport()->width();
    if (m_drag == DragMode::None && (x > w - 30 || x < kHeaderWidth)) {
        horizontalScrollBar()->setValue(static_cast<int>(t * m_pps - (w - kHeaderWidth) * 0.25));
    }
    viewport()->update();
}

void TimelineWidget::setSelection(const QString &objectId, const QString &clipId, const QString &audioId) {
    m_selObject = objectId;
    m_selClip = clipId;
    m_selAudio = audioId;
    viewport()->update();
}

void TimelineWidget::refresh() {
    m_rows = buildRows();
    updateScrollBars();
    viewport()->update();
}

void TimelineWidget::zoomBy(double factor) {
    const double center = timeForX(kHeaderWidth + (viewport()->width() - kHeaderWidth) / 2.0);
    m_pps = std::clamp(m_pps * factor, 15.0, 600.0);
    updateScrollBars();
    horizontalScrollBar()->setValue(static_cast<int>(center * m_pps - (viewport()->width() - kHeaderWidth) / 2.0));
    viewport()->update();
}

void TimelineWidget::zoomToFit() {
    const double usable = std::max(100, viewport()->width() - kHeaderWidth - kLeftPad - 30);
    m_pps = std::clamp(usable / m_project->effectiveLength(), 15.0, 600.0);
    updateScrollBars();
    horizontalScrollBar()->setValue(0);
    viewport()->update();
}

double TimelineWidget::contentSeconds() const { return std::max(m_project->effectiveLength(), m_time) + 3.0; }

QVector<TimelineWidget::Row> TimelineWidget::buildRows() const {
    QVector<Row> rows;
    int y = kRulerHeight;
    // Top row = the object drawn in front, like video tracks in an editor.
    for (auto it = m_project->objects.rbegin(); it != m_project->objects.rend(); ++it) {
        const SceneObject &o = *it;
        rows.push_back({RowKind::Object, o.id, y, kRowHeight});
        y += kRowHeight;
    }
    for (const AudioClip &a : m_project->audio) {
        rows.push_back({RowKind::Audio, a.id, y, kAudioRowHeight});
        y += kAudioRowHeight;
    }
    rows.push_back({RowKind::AddAudio, QString(), y, kRowHeight});
    return rows;
}

void TimelineWidget::updateScrollBars() {
    const int contentW = static_cast<int>(contentSeconds() * m_pps) + kLeftPad + 40;
    const int viewW = viewport()->width() - kHeaderWidth;
    horizontalScrollBar()->setRange(0, std::max(0, contentW - viewW));
    horizontalScrollBar()->setPageStep(std::max(1, viewW));
    horizontalScrollBar()->setSingleStep(20);

    const int contentH = m_rows.isEmpty() ? 0 : m_rows.last().top + m_rows.last().height;
    const int viewH = viewport()->height();
    verticalScrollBar()->setRange(0, std::max(0, contentH - viewH));
    verticalScrollBar()->setPageStep(std::max(1, viewH - kRulerHeight));
    verticalScrollBar()->setSingleStep(kRowHeight / 2);
}

void TimelineWidget::resizeEvent(QResizeEvent *e) {
    QAbstractScrollArea::resizeEvent(e);
    updateScrollBars();
}

void TimelineWidget::scrollContentsBy(int, int) { viewport()->update(); }

double TimelineWidget::xForTime(double t) const {
    return kHeaderWidth + kLeftPad + t * m_pps - horizontalScrollBar()->value();
}

double TimelineWidget::timeForX(double x) const {
    return (x - kHeaderWidth - kLeftPad + horizontalScrollBar()->value()) / m_pps;
}

int TimelineWidget::objectRowAtY(int y) const {
    const int cy = y + verticalScrollBar()->value();
    int last = -1;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].kind != RowKind::Object) break;
        last = i;
        if (cy < m_rows[i].top + m_rows[i].height) return i;
    }
    return last;   // below the object rows: the last one
}

int TimelineWidget::rowAtY(int y) const {
    if (y < kRulerHeight) return -1;
    const int cy = y + verticalScrollBar()->value();
    for (int i = 0; i < m_rows.size(); ++i)
        if (cy >= m_rows[i].top && cy < m_rows[i].top + m_rows[i].height) return i;
    return -1;
}

QRectF TimelineWidget::clipRect(const AnimClip &c, const Row &row) const {
    const double top = row.top - verticalScrollBar()->value();
    const double x0 = xForTime(c.start), x1 = xForTime(c.end());
    return QRectF(x0, top + 4, std::max(4.0, x1 - x0), row.height - 8);
}

QRectF TimelineWidget::audioRect(const AudioClip &a, const Row &row) const {
    const double top = row.top - verticalScrollBar()->value();
    const double dur = a.duration > 0 ? a.duration : 4.0;
    const double x0 = xForTime(a.start), x1 = xForTime(a.start + dur);
    return QRectF(x0, top + 4, std::max(4.0, x1 - x0), row.height - 8);
}

TimelineWidget::Hit TimelineWidget::hitTest(const QPoint &pos) const {
    Hit h;
    if (pos.y() < kRulerHeight) {
        h.kind = pos.x() >= kHeaderWidth ? HitKind::Ruler : HitKind::None;
        return h;
    }
    h.row = rowAtY(pos.y());
    if (h.row < 0) return h;
    const Row &row = m_rows[h.row];
    if (pos.x() < kHeaderWidth) {
        h.kind = row.kind == RowKind::AddAudio ? HitKind::AddAudio : HitKind::Header;
        h.id = row.id;
        return h;
    }
    switch (row.kind) {
    case RowKind::Object: {
        // Topmost (latest drawn) clip first.
        for (auto it = m_project->clips.rbegin(); it != m_project->clips.rend(); ++it) {
            if (it->objectId != row.id) continue;
            const QRectF r = clipRect(*it, row);
            if (!r.adjusted(-3, 0, 3, 0).contains(pos)) continue;
            h.id = it->id;
            if (r.width() > 18 && pos.x() <= r.left() + 6) h.kind = HitKind::ClipStart;
            else if (pos.x() >= r.right() - 6) h.kind = HitKind::ClipEnd;
            else h.kind = HitKind::ClipBody;
            return h;
        }
        h.kind = HitKind::Empty;
        h.id = row.id;
        return h;
    }
    case RowKind::Audio: {
        if (const AudioClip *a = const_cast<Project *>(m_project)->audioClip(row.id)) {
            if (audioRect(*a, row).contains(pos)) {
                h.kind = HitKind::Audio;
                h.id = a->id;
                return h;
            }
        }
        h.kind = HitKind::Empty;
        h.id = QString();
        return h;
    }
    case RowKind::AddAudio:
        h.kind = HitKind::AddAudio;
        return h;
    }
    return h;
}

double TimelineWidget::snapTime(double t, const QString &ignoreId, bool enabled) const {
    t = std::max(0.0, t);
    if (!enabled) return t;
    const double threshold = 8.0 / m_pps;   // 8 pixels
    double best = t;
    double bestDist = threshold;
    auto consider = [&](double c) {
        const double d = std::abs(c - t);
        if (d < bestDist) {
            bestDist = d;
            best = c;
        }
    };
    consider(0.0);
    consider(m_time);
    for (const AnimClip &c : m_project->clips) {
        if (c.id == ignoreId) continue;
        consider(c.start);
        consider(c.end());
    }
    for (const AudioClip &a : m_project->audio) {
        if (a.id == ignoreId) continue;
        consider(a.start);
        if (a.duration > 0) consider(a.end());
    }
    if (best == t) {   // fall back to a tenth-of-a-second grid
        const double grid = m_pps >= 200 ? 0.05 : 0.1;
        best = std::round(t / grid) * grid;
    }
    return std::max(0.0, best);
}

void TimelineWidget::paintEvent(QPaintEvent *) {
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const QColor base = pal.color(QPalette::Base);
    const QColor window = pal.color(QPalette::Window);
    const QColor text = pal.color(QPalette::Text);
    const int W = viewport()->width();
    const int H = viewport()->height();
    const int vs = verticalScrollBar()->value();

    p.fillRect(viewport()->rect(), base);

    // ---- Rows -------------------------------------------------------------
    p.save();
    p.setClipRect(QRect(0, kRulerHeight, W, H - kRulerHeight));
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &row = m_rows[i];
        const QRectF band(0, row.top - vs, W, row.height);
        if (band.bottom() < kRulerHeight || band.top() > H) continue;

        QColor bg = (i % 2) ? base : base.lighter(108);
        if (row.kind == RowKind::Object && row.id == m_selObject) bg = bg.lighter(125);
        p.fillRect(band, bg);
        p.setPen(QColor(0, 0, 0, 60));
        p.drawLine(band.bottomLeft(), band.bottomRight());

        if (row.kind == RowKind::Object) {
            for (const AnimClip &c : m_project->clips) {
                if (c.objectId != row.id) continue;
                const QRectF r = clipRect(c, row);
                if (r.right() < kHeaderWidth || r.left() > W) continue;
                const bool sel = c.id == m_selClip;
                QColor col = clipColor(c.type);
                if (sel) col = col.lighter(130);
                QPainterPath path;
                path.addRoundedRect(r, 5, 5);
                p.fillPath(path, col);
                p.setPen(sel ? QPen(Qt::white, 2) : QPen(col.darker(150), 1));
                p.drawPath(path);
                // Overlapping clips on one object fight each other in Manim: flag them.
                bool overlaps = false;
                for (const AnimClip &o : m_project->clips) {
                    if (o.id != c.id && o.objectId == c.objectId && c.start < o.end() - 1e-6 && o.start < c.end() - 1e-6) {
                        overlaps = true;
                        break;
                    }
                }
                if (overlaps) {
                    p.setPen(QPen(QColor("#FFD54F"), 2, Qt::DashLine));
                    p.drawPath(path);
                }
                // Edge grips
                p.setPen(QPen(QColor(255, 255, 255, 90), 1));
                if (r.width() > 24) {
                    p.drawLine(QPointF(r.left() + 3, r.top() + 6), QPointF(r.left() + 3, r.bottom() - 6));
                    p.drawLine(QPointF(r.right() - 3, r.top() + 6), QPointF(r.right() - 3, r.bottom() - 6));
                }
                p.setPen(Qt::white);
                QString label = animTypeName(c.type);
                if (r.width() > 120) label += QStringLiteral("  ·  %1s").arg(c.duration, 0, 'f', 2);
                p.drawText(r.adjusted(8, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                           p.fontMetrics().elidedText(label, Qt::ElideRight, static_cast<int>(r.width() - 14)));
            }
        } else if (row.kind == RowKind::Audio) {
            const AudioClip *a = m_project->audioClip(row.id);
            if (!a) continue;
            const QRectF r = audioRect(*a, row);
            const bool sel = a->id == m_selAudio;
            QPainterPath path;
            path.addRoundedRect(r, 5, 5);
            const QColor col = sel ? QColor("#2E8A8A").lighter(125) : QColor("#2E7373");
            p.fillPath(path, col);
            if (a->duration <= 0) p.setPen(QPen(Qt::white, 1, Qt::DashLine));
            else p.setPen(sel ? QPen(Qt::white, 2) : QPen(col.darker(150), 1));
            p.drawPath(path);

            // Waveform
            if (const Waveform *wf = m_audio->waveform(a->path); wf && !wf->peaks.isEmpty()) {
                p.save();
                p.setClipPath(path);
                p.setPen(QColor(255, 255, 255, 120));
                const double mid = r.center().y();
                const double half = r.height() / 2.0 - 6;
                const int x0 = std::max(static_cast<int>(r.left()), kHeaderWidth);
                const int x1 = std::min(static_cast<int>(r.right()), W);
                for (int x = x0; x < x1; ++x) {
                    const double local = timeForX(x) - a->start;
                    const int idx = static_cast<int>(local / wf->bucketSeconds);
                    if (idx < 0 || idx >= wf->peaks.size()) continue;
                    const double ph = std::max(0.5, wf->peaks[idx] * half);
                    p.drawLine(QPointF(x, mid - ph), QPointF(x, mid + ph));
                }
                p.restore();
            }
            p.setPen(Qt::white);
            QString label = QFileInfo(a->path).fileName();
            if (a->duration <= 0) label += tr("  (reading…)");
            p.drawText(r.adjusted(8, 2, -6, 0), Qt::AlignTop | Qt::AlignLeft,
                       p.fontMetrics().elidedText(label, Qt::ElideRight, static_cast<int>(r.width() - 14)));
        } else {
            p.setPen(QColor(text.red(), text.green(), text.blue(), 110));
            p.drawText(band.adjusted(kHeaderWidth + 12, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       tr("Drop audio files here, or click “+ Audio” to add music or a voice-over"));
        }
    }

    // Region past the end of the video
    const double endX = xForTime(m_project->effectiveLength());
    if (endX < W) p.fillRect(QRectF(endX, kRulerHeight, W - endX, H), QColor(0, 0, 0, 70));
    p.restore();

    // ---- Header column ----------------------------------------------------
    p.save();
    p.setClipRect(QRect(0, kRulerHeight, kHeaderWidth, H - kRulerHeight));
    p.fillRect(QRect(0, kRulerHeight, kHeaderWidth, H), window);
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &row = m_rows[i];
        const QRect band(0, row.top - vs, kHeaderWidth, row.height);
        if (row.kind == RowKind::Object) {
            const SceneObject *o = m_project->object(row.id);
            if (!o) continue;
            if (o->id == m_selObject) p.fillRect(band, window.lighter(130));
            // Grip dots: the name can be dragged up or down.
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(text.red(), text.green(), text.blue(), 70));
            for (int gy = -4; gy <= 4; gy += 4)
                for (int gx = 0; gx <= 3; gx += 3)
                    p.drawEllipse(QPointF(band.right() - 14 + gx, band.center().y() + gy), 1.1, 1.1);
            p.setBrush(o->strokeColor);
            p.drawRoundedRect(QRectF(band.left() + 10, band.center().y() - 5, 10, 10), 2, 2);
            p.setPen(text);
            p.drawText(band.adjusted(28, 0, -20, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(o->name, Qt::ElideRight, band.width() - 48));
        } else if (row.kind == RowKind::Audio) {
            const AudioClip *a = m_project->audioClip(row.id);
            if (!a) continue;
            if (a->id == m_selAudio) p.fillRect(band, window.lighter(130));
            p.setPen(text);
            p.drawText(band.adjusted(10, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(QStringLiteral("♪  ") + QFileInfo(a->path).completeBaseName(),
                                                  Qt::ElideRight, band.width() - 16));
        } else {
            p.setPen(QColor("#4DA3FF"));
            p.drawText(band.adjusted(10, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, tr("+ Audio…"));
        }
        p.setPen(QColor(0, 0, 0, 60));
        p.drawLine(band.bottomLeft(), band.bottomRight());
    }
    p.setPen(QColor(0, 0, 0, 90));
    p.drawLine(kHeaderWidth - 1, kRulerHeight, kHeaderWidth - 1, H);
    p.restore();

    // ---- Ruler ------------------------------------------------------------
    p.fillRect(QRect(0, 0, W, kRulerHeight), window.darker(115));
    p.setPen(text);
    p.drawText(QRect(10, 0, kHeaderWidth - 20, kRulerHeight), Qt::AlignVCenter | Qt::AlignLeft,
               QStringLiteral("%1 / %2 s").arg(m_time, 0, 'f', 2).arg(m_project->effectiveLength(), 0, 'f', 1));
    p.save();
    p.setClipRect(QRect(kHeaderWidth, 0, W - kHeaderWidth, kRulerHeight));
    static const double steps[] = {0.1, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60};
    double major = 60;
    for (double s : steps) {
        if (s * m_pps >= 70) {
            major = s;
            break;
        }
    }
    const double minor = major / 5.0;
    const double t0 = std::max(0.0, timeForX(kHeaderWidth));
    const double t1 = timeForX(W);
    for (double t = std::floor(t0 / minor) * minor; t <= t1; t += minor) {
        if (t < -1e-9) continue;
        const double x = xForTime(t);
        const bool isMajor = std::abs(std::remainder(t, major)) < minor * 0.25;
        p.setPen(QColor(text.red(), text.green(), text.blue(), isMajor ? 170 : 70));
        p.drawLine(QPointF(x, kRulerHeight - (isMajor ? 10 : 5)), QPointF(x, kRulerHeight));
        if (isMajor) p.drawText(QPointF(x + 3, 13), formatSeconds(t, major));
    }
    const double endXr = xForTime(m_project->effectiveLength());
    p.setPen(QPen(QColor("#FFB74D"), 2));
    p.drawLine(QPointF(endXr, 0), QPointF(endXr, kRulerHeight));
    p.restore();

    // ---- Playhead ---------------------------------------------------------
    const double px = xForTime(m_time);
    if (px >= kHeaderWidth - 1) {
        p.setPen(QPen(QColor("#FF5252"), 1.5));
        p.drawLine(QPointF(px, 0), QPointF(px, H));
        QPolygonF head;
        head << QPointF(px - 6, 0) << QPointF(px + 6, 0) << QPointF(px, 9);
        p.setBrush(QColor("#FF5252"));
        p.setPen(Qt::NoPen);
        p.drawPolygon(head);
    }

    // Drop indicator for audio files
    if (m_dropTime >= 0) {
        const double dx = xForTime(m_dropTime);
        p.setPen(QPen(QColor("#4DD0E1"), 2, Qt::DashLine));
        p.drawLine(QPointF(dx, kRulerHeight), QPointF(dx, H));
    }

    p.setPen(QColor(0, 0, 0, 90));
    p.drawLine(0, kRulerHeight - 1, W, kRulerHeight - 1);
}

void TimelineWidget::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) return;
    const Hit h = hitTest(e->pos());
    const double t = timeForX(e->position().x());
    m_dragChanged = false;

    switch (h.kind) {
    case HitKind::Ruler:
        m_drag = DragMode::Scrub;
        emit timeChanged(std::max(0.0, t));
        break;
    case HitKind::Header:
        if (m_rows[h.row].kind == RowKind::Object) {
            emit objectSelected(h.id);
            m_drag = DragMode::ReorderRow;   // drag the name up or down to change the layer order
            m_dragId = h.id;
            m_pressY = e->pos().y();
        } else {
            emit audioSelected(h.id);
        }
        break;
    case HitKind::Empty:
        if (!h.id.isEmpty()) emit objectSelected(h.id);
        else emit objectSelected(QString());
        break;
    case HitKind::ClipBody:
    case HitKind::ClipStart:
    case HitKind::ClipEnd: {
        emit clipSelected(h.id);
        const AnimClip *c = m_project->clip(h.id);
        if (!c) break;
        m_dragId = h.id;
        m_dragOrigStart = c->start;
        m_dragOrigEnd = c->end();
        m_dragGrabOffset = t - c->start;
        m_drag = h.kind == HitKind::ClipBody ? DragMode::MoveClip
                 : h.kind == HitKind::ClipStart ? DragMode::ResizeStart
                                                : DragMode::ResizeEnd;
        break;
    }
    case HitKind::Audio: {
        emit audioSelected(h.id);
        const AudioClip *a = m_project->audioClip(h.id);
        if (!a) break;
        m_dragId = h.id;
        m_dragOrigStart = a->start;
        m_dragGrabOffset = t - a->start;
        m_drag = DragMode::MoveAudio;
        break;
    }
    case HitKind::AddAudio:
        emit requestAddAudioDialog();
        break;
    case HitKind::None:
        break;
    }
}

void TimelineWidget::mouseMoveEvent(QMouseEvent *e) {
    const double t = timeForX(e->position().x());
    const bool snap = !(e->modifiers() & Qt::ShiftModifier);

    if (m_drag == DragMode::None) {
        const Hit h = hitTest(e->pos());
        switch (h.kind) {
        case HitKind::ClipStart:
        case HitKind::ClipEnd: viewport()->setCursor(Qt::SizeHorCursor); break;
        case HitKind::ClipBody:
        case HitKind::Audio: viewport()->setCursor(Qt::OpenHandCursor); break;
        case HitKind::AddAudio: viewport()->setCursor(Qt::PointingHandCursor); break;
        case HitKind::Header:
            if (h.row >= 0 && m_rows[h.row].kind == RowKind::Object) viewport()->setCursor(Qt::OpenHandCursor);
            else viewport()->unsetCursor();
            break;
        default: viewport()->unsetCursor();
        }
        return;
    }

    if (m_drag == DragMode::Scrub) {
        emit timeChanged(std::max(0.0, t));
        return;
    }

    auto begin = [this]() {
        if (!m_dragChanged) {
            m_dragChanged = true;
            static int gesture = 0;   // each drag is its own undo step
            emit editStarted(QStringLiteral("timeline:%1:%2").arg(m_dragId).arg(++gesture));
        }
    };

    if (m_drag == DragMode::ReorderRow) {
        if (std::abs(e->pos().y() - m_pressY) < 4 && !m_dragChanged) return;
        viewport()->setCursor(Qt::ClosedHandCursor);
        const int target = objectRowAtY(e->pos().y());
        if (target < 0) return;
        auto &objs = m_project->objects;
        const int n = static_cast<int>(objs.size());
        const int to = n - 1 - target;   // rows are shown in reverse drawing order
        int from = -1;
        for (int i = 0; i < n; ++i)
            if (objs[i].id == m_dragId) from = i;
        if (from < 0 || from == to) return;
        begin();
        SceneObject moved = objs[from];
        objs.erase(objs.begin() + from);
        objs.insert(objs.begin() + to, moved);
        m_rows = buildRows();
        emit edited();
        viewport()->update();
        return;
    }

    if (m_drag == DragMode::MoveAudio) {
        AudioClip *a = m_project->audioClip(m_dragId);
        if (!a) return;
        const double ns = snapTime(t - m_dragGrabOffset, a->id, snap);
        if (std::abs(ns - a->start) < 1e-9) return;
        begin();
        a->start = ns;
        viewport()->setCursor(Qt::ClosedHandCursor);
        emit edited();
        viewport()->update();
        return;
    }

    AnimClip *c = m_project->clip(m_dragId);
    if (!c) return;
    const double dur = m_dragOrigEnd - m_dragOrigStart;
    double newStart = c->start, newDur = c->duration;

    if (m_drag == DragMode::MoveClip) {
        const double raw = std::max(0.0, t - m_dragGrabOffset);
        double s = snapTime(raw, c->id, snap);
        if (snap && std::abs(s - raw) * m_pps > 7.9) {   // start didn't snap to anything: try the end
            const double e2 = snapTime(raw + dur, c->id, true);
            s = std::max(0.0, e2 - dur);
        }
        newStart = s;
        newDur = dur;
        viewport()->setCursor(Qt::ClosedHandCursor);

        // Dragged onto another object's row: the animation now belongs to that object.
        const int row = rowAtY(e->pos().y());
        if (row >= 0 && m_rows[row].kind == RowKind::Object && m_rows[row].id != c->objectId) {
            begin();
            c->objectId = m_rows[row].id;
            c->start = newStart;
            emit edited();
            viewport()->update();
            return;
        }
    } else if (m_drag == DragMode::ResizeEnd) {
        const double end = snapTime(t, c->id, snap);
        newDur = std::max(kMinClip, end - c->start);
    } else if (m_drag == DragMode::ResizeStart) {
        const double s = std::clamp(snapTime(t, c->id, snap), 0.0, m_dragOrigEnd - kMinClip);
        newStart = s;
        newDur = m_dragOrigEnd - s;
    }

    if (std::abs(newStart - c->start) < 1e-9 && std::abs(newDur - c->duration) < 1e-9) return;
    begin();
    c->start = newStart;
    c->duration = newDur;
    updateScrollBars();
    emit edited();
    viewport()->update();
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent *) {
    if (m_drag == DragMode::MoveClip && m_dragChanged) emit clipSelected(m_dragId);   // re-sync if it changed rows
    if (m_drag == DragMode::ReorderRow && m_dragChanged) emit objectSelected(m_dragId);
    m_drag = DragMode::None;
    m_dragId.clear();
    viewport()->unsetCursor();
}

void TimelineWidget::mouseDoubleClickEvent(QMouseEvent *e) {
    const Hit h = hitTest(e->pos());
    if (h.kind == HitKind::Empty && h.row >= 0 && m_rows[h.row].kind == RowKind::Object)
        showAddMenu(h.id, snapTime(timeForX(e->position().x()), QString(), true), e->globalPosition().toPoint());
}

void TimelineWidget::showAddMenu(const QString &objectId, double time, const QPoint &globalPos) {
    QMenu menu(this);
    menu.addSection(tr("Add animation at %1 s").arg(time, 0, 'f', 2));
    for (AnimType t : allAnimTypes()) {
        QAction *a = menu.addAction(animTypeName(t));
        QPixmap pm(12, 12);
        pm.fill(clipColor(t));
        a->setIcon(QIcon(pm));
        connect(a, &QAction::triggered, this, [this, objectId, time, t]() { emit requestAddClip(objectId, time, t); });
    }
    menu.exec(globalPos);
}

void TimelineWidget::contextMenuEvent(QContextMenuEvent *e) {
    const Hit h = hitTest(e->pos());
    const double t = snapTime(timeForX(e->pos().x()), QString(), true);
    switch (h.kind) {
    case HitKind::ClipBody:
    case HitKind::ClipStart:
    case HitKind::ClipEnd: {
        emit clipSelected(h.id);
        QMenu menu(this);
        menu.addAction(tr("Duplicate"), this, [this, id = h.id]() { emit requestDuplicateClip(id); });
        menu.addAction(tr("Delete"), this, [this, id = h.id]() { emit requestDeleteClip(id); });
        menu.exec(e->globalPos());
        break;
    }
    case HitKind::Audio: {
        emit audioSelected(h.id);
        QMenu menu(this);
        menu.addAction(tr("Remove audio"), this, [this, id = h.id]() { emit requestDeleteAudio(id); });
        menu.exec(e->globalPos());
        break;
    }
    case HitKind::Empty:
        if (h.row >= 0 && m_rows[h.row].kind == RowKind::Object) showAddMenu(h.id, t, e->globalPos());
        break;
    case HitKind::Header:
        if (h.row >= 0 && m_rows[h.row].kind == RowKind::Object) {
            emit objectSelected(h.id);
            QMenu menu(this);
            QMenu *add = menu.addMenu(tr("Add animation at playhead"));
            for (AnimType type : allAnimTypes())
                add->addAction(animTypeName(type), this,
                               [this, id = h.id, type]() { emit requestAddClip(id, m_time, type); });
            menu.addSeparator();
            menu.addAction(tr("Delete object"), this, [this, id = h.id]() { emit requestDeleteObject(id); });
            menu.exec(e->globalPos());
        } else if (h.row >= 0 && m_rows[h.row].kind == RowKind::Audio) {
            QMenu menu(this);
            menu.addAction(tr("Remove audio"), this, [this, id = h.id]() { emit requestDeleteAudio(id); });
            menu.exec(e->globalPos());
        }
        break;
    default:
        break;
    }
}

void TimelineWidget::wheelEvent(QWheelEvent *e) {
    if (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) {
        zoomBy(e->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15);
        e->accept();
        return;
    }
    if (e->modifiers() & Qt::ShiftModifier) {
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - e->angleDelta().y());
        e->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(e);
}

void TimelineWidget::dragEnterEvent(QDragEnterEvent *e) {
    if (e->mimeData()->hasUrls()) {
        for (const QUrl &u : e->mimeData()->urls()) {
            if (u.isLocalFile() && isAudioFile(u.toLocalFile())) {
                e->acceptProposedAction();
                return;
            }
        }
    }
    e->ignore();
}

void TimelineWidget::dragMoveEvent(QDragMoveEvent *e) {
    m_dropTime = snapTime(timeForX(e->position().x()), QString(), true);
    e->acceptProposedAction();
    viewport()->update();
}

void TimelineWidget::dragLeaveEvent(QDragLeaveEvent *) {
    m_dropTime = -1.0;
    viewport()->update();
}

void TimelineWidget::dropEvent(QDropEvent *e) {
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile() && isAudioFile(u.toLocalFile())) files << u.toLocalFile();
    const double t = std::max(0.0, snapTime(timeForX(e->position().x()), QString(), true));
    m_dropTime = -1.0;
    viewport()->update();
    if (!files.isEmpty()) {
        emit requestAddAudioFiles(files, t);
        e->acceptProposedAction();
    }
}
