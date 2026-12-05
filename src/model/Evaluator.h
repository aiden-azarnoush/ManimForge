// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// The evaluator computes what each object looks like at a given time, so the
// editor can preview and scrub instantly without running Manim. It mirrors the
// meaning of each animation in the generated Manim script, but it is only an
// approximation: the final render is always done by Manim itself.

#pragma once

#include "model/Project.h"

struct ObjState {
    bool visible = true;
    double x = 0.0;
    double y = 0.0;
    double scale = 1.0;
    double rotation = 0.0;   // degrees
    double opacity = 1.0;    // multiplies stroke and fill opacity
    double draw = 1.0;       // 0..1, how much of the outline is drawn (Create/Write)
    QColor strokeColor;
    QColor fillColor;
};

namespace Evaluator {

// Manim rate functions, by name.
double ease(const QString &name, double t);
double thereAndBackWithPause(double t);

// State of one object at time t (seconds).
ObjState stateAt(const Project &project, const SceneObject &obj, double t);

// State of the object at the moment a clip starts (used for "Move To" defaults).
ObjState stateBefore(const Project &project, const AnimClip &clip);

}  // namespace Evaluator
