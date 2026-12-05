// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "model/Evaluator.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

double sigmoid(double x) { return 1.0 / (1.0 + std::exp(-x)); }

// Manim's `smooth` rate function (inflection = 10).
double smooth(double t) {
    const double inflection = 10.0;
    const double error = sigmoid(-inflection / 2.0);
    return clamp01((sigmoid(inflection * (t - 0.5)) - error) / (1.0 - 2.0 * error));
}

double lerp(double a, double b, double t) { return a + (b - a) * t; }

QColor lerpColor(const QColor &a, const QColor &b, double t) {
    return QColor::fromRgbF(static_cast<float>(lerp(a.redF(), b.redF(), t)),
                            static_cast<float>(lerp(a.greenF(), b.greenF(), t)),
                            static_cast<float>(lerp(a.blueF(), b.blueF(), t)));
}

}  // namespace

namespace Evaluator {

double ease(const QString &name, double t) {
    t = clamp01(t);
    if (name == QLatin1String("linear")) return t;
    if (name == QLatin1String("rush_into")) return 2.0 * smooth(t / 2.0);
    if (name == QLatin1String("rush_from")) return 2.0 * smooth(t / 2.0 + 0.5) - 1.0;
    if (name == QLatin1String("ease_in_out_sine")) return -(std::cos(kPi * t) - 1.0) / 2.0;
    if (name == QLatin1String("ease_out_back")) {
        const double c1 = 1.70158, c3 = c1 + 1.0;
        return 1.0 + c3 * std::pow(t - 1.0, 3) + c1 * std::pow(t - 1.0, 2);
    }
    if (name == QLatin1String("there_and_back")) return smooth(t < 0.5 ? 2.0 * t : 2.0 * (1.0 - t));
    if (name == QLatin1String("double_smooth"))
        return t < 0.5 ? 0.5 * smooth(2.0 * t) : 0.5 * (1.0 + smooth(2.0 * t - 1.0));
    return smooth(t);
}

double thereAndBackWithPause(double t) {
    const double pause = 1.0 / 3.0;
    const double a = 2.0 / (1.0 - pause);
    if (t < 0.5 - pause / 2.0) return smooth(a * t);
    if (t < 0.5 + pause / 2.0) return 1.0;
    return smooth(a - a * t);
}

static ObjState baseState(const SceneObject &obj) {
    ObjState s;
    s.x = obj.x;
    s.y = obj.y;
    s.scale = obj.scale;
    s.rotation = obj.rotation;
    s.strokeColor = obj.strokeColor;
    s.fillColor = obj.fillColor;
    return s;
}

// Applies every clip that starts before `t` (and stops before `stopBefore`, if given).
static ObjState evaluate(const Project &project, const SceneObject &obj, double t,
                         const AnimClip *stopBefore) {
    ObjState s = baseState(obj);
    const auto clips = project.clipsFor(obj.id);

    // An object whose first clip introduces it is hidden until that clip starts.
    if (!clips.empty() && animIsIntroducer(clips.front()->type)) s.visible = false;

    for (const AnimClip *c : clips) {
        if (stopBefore && c == stopBefore) break;
        if (c->start > t) break;

        const double a = c->duration > 0 ? clamp01((t - c->start) / c->duration) : 1.0;
        const double e = ease(c->easing, a);

        switch (c->type) {
        case AnimType::Create:
        case AnimType::Write:
            s.visible = true;
            s.opacity = 1.0;
            s.draw = e;
            break;
        case AnimType::FadeIn:
            s.visible = true;
            s.draw = 1.0;
            s.opacity = e;
            break;
        case AnimType::GrowFromCenter:
            s.visible = true;
            s.draw = 1.0;
            s.opacity = 1.0;
            s.scale *= std::max(e, 0.0);
            break;
        case AnimType::FadeOut:
            s.opacity *= (1.0 - e);
            if (a >= 1.0) s.visible = false;
            break;
        case AnimType::Uncreate:
            s.draw = 1.0 - e;
            if (a >= 1.0) s.visible = false;
            break;
        case AnimType::MoveTo:
            s.x = lerp(s.x, c->targetX, e);
            s.y = lerp(s.y, c->targetY, e);
            break;
        case AnimType::Scale:
            s.scale *= lerp(1.0, c->factor, e);
            break;
        case AnimType::Rotate:
            s.rotation += c->angle * e;
            break;
        case AnimType::ChangeColor:
            s.strokeColor = lerpColor(s.strokeColor, c->color, e);
            s.fillColor = lerpColor(s.fillColor, c->color, e);
            break;
        case AnimType::Indicate: {
            // Manim's Indicate: scale up 1.2x and flash yellow, then back.
            const double k = thereAndBackWithPause(a);
            const QColor yellow("#FFFF00");
            s.scale *= lerp(1.0, 1.2, k);
            s.strokeColor = lerpColor(s.strokeColor, yellow, k);
            s.fillColor = lerpColor(s.fillColor, yellow, k);
            break;
        }
        }
    }
    return s;
}

ObjState stateAt(const Project &project, const SceneObject &obj, double t) {
    return evaluate(project, obj, t, nullptr);
}

ObjState stateBefore(const Project &project, const AnimClip &clip) {
    const SceneObject *obj = project.object(clip.objectId);
    if (!obj) return ObjState{};
    return evaluate(project, *obj, clip.start, &clip);
}

}  // namespace Evaluator
