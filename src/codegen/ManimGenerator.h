// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// Turns a Project into a stand-alone Manim Community Edition Python script.
// The script contains a tiny runtime (ForgeTimeline) that starts each clip at
// its exact time on the timeline, so overlapping clips on different objects and
// arbitrary gaps behave exactly as they look in the editor.

#pragma once

#include "model/Project.h"

#include <QString>

namespace ManimGenerator {

// Returns the full Python source for the project.
QString generate(const Project &project);

// Writes the script to `path`. Returns false and fills `error` on failure.
bool writeScript(const Project &project, const QString &path, QString *error = nullptr);

// A Python-safe class name derived from the project's scene name.
QString pythonClassName(const Project &project);

}  // namespace ManimGenerator
