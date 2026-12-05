// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "codegen/ManimGenerator.h"

#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>

namespace {

// The runtime shipped inside every generated script. It lets one long play()
// call start each clip at its exact timeline time.
const char *kRuntime = R"PY(
# ---------------------------------------------------------------------------
# ManimForge runtime. Generated code; edits here are overwritten on export.
# ---------------------------------------------------------------------------
try:
    from manim.animation.animation import prepare_animation as _forge_prepare
except ImportError:  # older Manim versions
    def _forge_prepare(anim):
        return anim.build() if hasattr(anim, "build") else anim


class ForgeClip:
    """One block on the ManimForge timeline."""

    def __init__(self, start, duration, factory):
        self.start = float(start)
        self.duration = max(float(duration), 1e-6)
        self.factory = factory  # builds the Manim animation when the clip starts
        self.anim = None
        self.done = False


class ForgeTimeline(Animation):
    """Plays every clip at its own start time inside a single play() call.

    Each animation is built only when its clip starts, so it always picks up the
    object's current position, size and colour, exactly like the editor preview.
    """

    def __init__(self, scene, anchor, clips, total, order=(), **kwargs):
        self.forge_scene = scene
        self.forge_clips = sorted(clips, key=lambda c: c.start)
        self.forge_rank = {id(m): i for i, m in enumerate(order)}
        super().__init__(anchor, run_time=max(float(total), 1e-3), rate_func=linear, **kwargs)

    def begin(self):
        for clip in self.forge_clips:
            clip.anim = None
            clip.done = False
        super().begin()

    def _forge_restack(self):
        scene = self.forge_scene
        scene.mobjects.sort(key=lambda m: self.forge_rank.get(id(m), -1))
        # Keep the Cairo renderer's per-frame draw list in step with the scene.
        if getattr(scene, "moving_mobjects", None):
            scene.moving_mobjects = list(scene.mobjects)

    def interpolate_mobject(self, alpha):
        t = alpha * self.run_time
        scene = self.forge_scene
        changed = False
        for clip in self.forge_clips:
            if clip.done:
                continue
            if t < clip.start:
                break
            if clip.anim is None:
                clip.anim = _forge_prepare(clip.factory())
                clip.anim._setup_scene(scene)
                clip.anim.begin()
                if clip.anim.mobject not in scene.mobjects:
                    scene.add(clip.anim.mobject)
                changed = True
            a = min(1.0, (t - clip.start) / clip.duration)
            clip.anim.interpolate(a)
            if a >= 1.0:
                clip.anim.finish()
                clip.anim.clean_up_from_scene(scene)
                clip.done = True
                changed = True
        if changed:
            self._forge_restack()
# ---------------------------------------------------------------------------
)PY";

QString num(double v) {
    if (std::abs(v) < 1e-9) return QStringLiteral("0");
    QString s = QString::number(v, 'f', 4);
    while (s.contains('.') && (s.endsWith('0'))) s.chop(1);
    if (s.endsWith('.')) s.chop(1);
    return s;
}

// A double-quoted Python string literal.
QString pyStr(const QString &s) {
    QString out;
    out.reserve(s.size() + 2);
    out += '"';
    for (const QChar ch : s) {
        switch (ch.unicode()) {
        case '\\': out += QStringLiteral("\\\\"); break;
        case '"': out += QStringLiteral("\\\""); break;
        case '\n': out += QStringLiteral("\\n"); break;
        case '\r': break;
        case '\t': out += QStringLiteral("\\t"); break;
        default: out += ch;
        }
    }
    out += '"';
    return out;
}

QString pyColor(const QColor &c) { return pyStr(c.name(QColor::HexRgb).toUpper()); }

// Keeps comments on one line.
QString commentSafe(const QString &s) {
    QString out = s;
    out.replace('\n', ' ').replace('\r', ' ');
    return out;
}

QString rateFunc(const QString &easing) {
    return QStringLiteral("rate_functions.%1").arg(easingNames().contains(easing) ? easing
                                                                                   : QStringLiteral("smooth"));
}

QString constructor(const SceneObject &o) {
    const QString stroke = pyColor(o.strokeColor);
    const QString fill = pyColor(o.fillColor);
    const QString sw = num(o.strokeWidth);
    const QString fillCall = QStringLiteral(".set_fill(%1, opacity=%2)").arg(fill, num(o.fillOpacity));

    switch (o.type) {
    case ObjType::Text:
        return QStringLiteral("Text(%1, font_size=%2, color=%3)")
            .arg(pyStr(o.text), num(o.fontSize), fill);
    case ObjType::MathTex:
        return QStringLiteral("MathTex(%1, font_size=%2, color=%3)")
            .arg(pyStr(o.text), num(o.fontSize), fill);
    case ObjType::Circle:
        return QStringLiteral("Circle(radius=%1, color=%2, stroke_width=%3)%4")
            .arg(num(o.width / 2.0), stroke, sw, fillCall);
    case ObjType::Square:
        return QStringLiteral("Square(side_length=%1, color=%2, stroke_width=%3)%4")
            .arg(num(o.width), stroke, sw, fillCall);
    case ObjType::Rectangle:
        return QStringLiteral("Rectangle(width=%1, height=%2, color=%3, stroke_width=%4)%5")
            .arg(num(o.width), num(o.height), stroke, sw, fillCall);
    case ObjType::Triangle:
        return QStringLiteral("Triangle(color=%1, stroke_width=%2)%3.scale_to_fit_width(%4)")
            .arg(stroke, sw, fillCall, num(o.width));
    case ObjType::Dot:
        return QStringLiteral("Dot(radius=%1, color=%2)").arg(num(o.width / 2.0), fill);
    case ObjType::Line:
        return QStringLiteral("Line(LEFT * %1, RIGHT * %1, color=%2, stroke_width=%3)")
            .arg(num(o.width / 2.0), stroke, sw);
    case ObjType::Arrow:
        return QStringLiteral("Arrow(LEFT * %1, RIGHT * %1, buff=0, color=%2, stroke_width=%3)")
            .arg(num(o.width / 2.0), stroke, sw);
    case ObjType::Axes:
        return QStringLiteral(
                   "Axes(x_range=[-5, 5, 1], y_range=[-3, 3, 1], x_length=%1, y_length=%2, "
                   "axis_config={\"color\": %3, \"stroke_width\": %4})")
            .arg(num(o.width), num(o.height), stroke, sw);
    }
    return QStringLiteral("Dot()");
}

QString clipFactory(const AnimClip &c) {
    const QString o = c.objectId;
    const QString rf = rateFunc(c.easing);
    switch (c.type) {
    case AnimType::Create: return QStringLiteral("Create(%1, rate_func=%2)").arg(o, rf);
    case AnimType::Write: return QStringLiteral("Write(%1, rate_func=%2)").arg(o, rf);
    case AnimType::FadeIn: return QStringLiteral("FadeIn(%1, rate_func=%2)").arg(o, rf);
    case AnimType::GrowFromCenter: return QStringLiteral("GrowFromCenter(%1, rate_func=%2)").arg(o, rf);
    case AnimType::FadeOut: return QStringLiteral("FadeOut(%1, rate_func=%2)").arg(o, rf);
    case AnimType::Uncreate: return QStringLiteral("Uncreate(%1, rate_func=%2)").arg(o, rf);
    case AnimType::MoveTo:
        return QStringLiteral("%1.animate(rate_func=%2).move_to([%3, %4, 0])")
            .arg(o, rf, num(c.targetX), num(c.targetY));
    case AnimType::Scale:
        return QStringLiteral("%1.animate(rate_func=%2).scale(%3)").arg(o, rf, num(c.factor));
    case AnimType::Rotate:
        return QStringLiteral("Rotate(%1, angle=%2 * DEGREES, rate_func=%3)").arg(o, num(c.angle), rf);
    case AnimType::ChangeColor:
        return QStringLiteral("%1.animate(rate_func=%2).set_color(%3)").arg(o, rf, pyColor(c.color));
    case AnimType::Indicate: return QStringLiteral("Indicate(%1)").arg(o);
    }
    return QStringLiteral("Wait()");
}

}  // namespace

namespace ManimGenerator {

QString pythonClassName(const Project &project) {
    QString name = project.sceneName;
    name.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")));
    if (name.isEmpty() || name.front().isDigit()) name.prepend(QStringLiteral("Forge"));
    return name;
}

QString generate(const Project &project) {
    QString out;
    QTextStream s(&out);
    const double total = project.effectiveLength();

    s << "# " << commentSafe(project.title) << "\n";
    s << "# Generated by ManimForge on "
      << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) << ".\n";
    s << "# Render with:  manim -pqm <this file> " << pythonClassName(project) << "\n\n";
    s << "from manim import *\n\n";
    s << "config.disable_caching = True\n";
    s << kRuntime << "\n\n";

    s << "class " << pythonClassName(project) << "(Scene):\n";
    s << "    def construct(self):\n";
    s << "        self.camera.background_color = " << pyColor(project.background) << "\n";
    s << "        anchor = Mobject()  # keeps every object redrawn each frame\n";
    s << "        self.add(anchor)\n\n";

    // Objects
    if (!project.objects.empty()) s << "        # Objects\n";
    for (const SceneObject &o : project.objects) {
        s << "        " << o.id << " = " << constructor(o) << "  # " << commentSafe(o.name) << "\n";
        if (std::abs(o.scale - 1.0) > 1e-9) s << "        " << o.id << ".scale(" << num(o.scale) << ")\n";
        if (std::abs(o.rotation) > 1e-9)
            s << "        " << o.id << ".rotate(" << num(o.rotation) << " * DEGREES)\n";
        s << "        " << o.id << ".move_to([" << num(o.x) << ", " << num(o.y) << ", 0])\n";
    }

    // Objects visible from the start: those whose first clip does not introduce them.
    QStringList initiallyVisible;
    for (const SceneObject &o : project.objects) {
        const auto list = project.clipsFor(o.id);
        if (list.empty() || !animIsIntroducer(list.front()->type)) initiallyVisible << o.id;
    }
    if (!initiallyVisible.isEmpty()) {
        s << "\n        # On screen from the start\n";
        s << "        self.add(" << initiallyVisible.join(QStringLiteral(", ")) << ")\n";
    }

    // Audio
    bool wroteAudioHeader = false;
    for (const AudioClip &a : project.audio) {
        if (a.path.isEmpty()) continue;
        if (!wroteAudioHeader) {
            s << "\n        # Audio\n";
            wroteAudioHeader = true;
        }
        s << "        self.add_sound(" << pyStr(a.path) << ", time_offset=" << num(a.start);
        if (std::abs(a.gainDb) > 1e-9) s << ", gain=" << num(a.gainDb);
        s << ")\n";
    }

    // Timeline
    std::vector<const AnimClip *> sorted;
    for (const AnimClip &c : project.clips)
        if (project.object(c.objectId)) sorted.push_back(&c);
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const AnimClip *a, const AnimClip *b) { return a->start < b->start; });

    s << "\n        # Timeline: (start seconds, duration seconds, animation)\n";
    s << "        clips = [\n";
    for (const AnimClip *c : sorted) {
        s << "            ForgeClip(" << num(c->start) << ", " << num(c->duration) << ", lambda: "
          << clipFactory(*c) << "),\n";
    }
    s << "        ]\n";

    QStringList order;
    for (const SceneObject &o : project.objects) order << o.id;
    s << "        order = [anchor" << (order.isEmpty() ? QString() : QStringLiteral(", ") + order.join(QStringLiteral(", ")))
      << "]\n";
    s << "        self.play(ForgeTimeline(self, anchor, clips, total=" << num(total) << ", order=order))\n";
    return out;
}

bool writeScript(const Project &project, const QString &path, QString *error) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(generate(project).toUtf8());
    return true;
}

}  // namespace ManimGenerator
