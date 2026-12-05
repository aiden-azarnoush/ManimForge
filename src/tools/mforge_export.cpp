// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// mforge-export: converts a .mforge project into a Manim Python script.
//
//   mforge-export project.mforge                 -> prints the script
//   mforge-export project.mforge scene.py        -> writes scene.py

#include "codegen/ManimGenerator.h"
#include "model/Project.h"

#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QTextStream err(stderr);
    QTextStream out(stdout);

    const QStringList args = app.arguments();
    if (args.size() < 2 || args.contains(QStringLiteral("-h")) || args.contains(QStringLiteral("--help"))) {
        err << "Usage: mforge-export <project.mforge> [output.py]\n";
        return args.size() < 2 ? 1 : 0;
    }

    Project project;
    QString error;
    if (!Project::load(args.at(1), project, &error)) {
        err << "Could not open " << args.at(1) << ": " << error << "\n";
        return 2;
    }

    for (const QString &w : project.validate()) err << "warning: " << w << "\n";

    if (args.size() >= 3) {
        if (!ManimGenerator::writeScript(project, args.at(2), &error)) {
            err << "Could not write " << args.at(2) << ": " << error << "\n";
            return 3;
        }
        err << "Wrote " << args.at(2) << " (scene " << ManimGenerator::pythonClassName(project) << ")\n";
    } else {
        out << ManimGenerator::generate(project);
    }
    return 0;
}
