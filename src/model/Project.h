// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#pragma once

#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <vector>

// ---------------------------------------------------------------------------
// Scene objects
// ---------------------------------------------------------------------------

enum class ObjType {
    Text,
    MathTex,
    Circle,
    Square,
    Rectangle,
    Triangle,
    Dot,
    Line,
    Arrow,
    Axes,
};

QString objTypeName(ObjType t);          // "Circle"
QString objTypeKey(ObjType t);           // "circle" (used in files)
ObjType objTypeFromKey(const QString &k);
QList<ObjType> allObjTypes();

struct SceneObject {
    QString id;        // stable, Python-safe identifier, e.g. "obj3"
    QString name;      // label shown in the UI
    ObjType type = ObjType::Circle;

    // Position and transform, in Manim units (the frame is 14.22 x 8 units, origin at centre).
    double x = 0.0;
    double y = 0.0;
    double rotation = 0.0;   // degrees, counter-clockwise
    double scale = 1.0;

    // Geometry. Meaning depends on type:
    //   Circle: width = diameter, Square: width = side, Rectangle/Axes: width x height,
    //   Line/Arrow: width = length (drawn along rotation), Triangle: width = size.
    double width = 2.0;
    double height = 1.0;

    // Style
    QColor strokeColor = QColor("#58C4DD");   // Manim BLUE
    QColor fillColor = QColor("#58C4DD");
    double fillOpacity = 0.0;
    double strokeWidth = 4.0;

    // Text / LaTeX
    QString text = QStringLiteral("Hello");
    double fontSize = 48.0;

    QJsonObject toJson() const;
    static SceneObject fromJson(const QJsonObject &o);
};

// ---------------------------------------------------------------------------
// Animation clips (one block on an object's timeline track)
// ---------------------------------------------------------------------------

enum class AnimType {
    Create,
    Write,
    FadeIn,
    GrowFromCenter,
    FadeOut,
    Uncreate,
    MoveTo,
    Scale,
    Rotate,
    ChangeColor,
    Indicate,
};

QString animTypeName(AnimType t);
QString animTypeKey(AnimType t);
AnimType animTypeFromKey(const QString &k);
QList<AnimType> allAnimTypes();
bool animIsIntroducer(AnimType t);  // makes the object appear
bool animIsRemover(AnimType t);     // makes the object disappear

// Easing curves, using Manim's own rate-function names.
QStringList easingNames();

struct AnimClip {
    QString id;
    QString objectId;
    AnimType type = AnimType::Create;
    double start = 0.0;      // seconds
    double duration = 1.0;   // seconds
    QString easing = QStringLiteral("smooth");

    // Parameters (only the ones relevant to `type` are used)
    double targetX = 0.0;    // MoveTo
    double targetY = 0.0;    // MoveTo
    double factor = 1.5;     // Scale
    double angle = 90.0;     // Rotate, degrees
    QColor color = QColor("#FC6255");  // ChangeColor (Manim RED)

    double end() const { return start + duration; }

    QJsonObject toJson() const;
    static AnimClip fromJson(const QJsonObject &o);
};

// ---------------------------------------------------------------------------
// Audio clips
// ---------------------------------------------------------------------------

struct AudioClip {
    QString id;
    QString path;            // absolute path, or relative to the project file
    double start = 0.0;      // seconds on the timeline
    double duration = 0.0;   // seconds, filled in once the file is probed (0 = unknown)
    double gainDb = 0.0;

    double end() const { return start + duration; }

    QJsonObject toJson() const;
    static AudioClip fromJson(const QJsonObject &o);
};

// ---------------------------------------------------------------------------
// Project
// ---------------------------------------------------------------------------

struct Project {
    static constexpr double FrameWidth = 14.0 + 2.0 / 9.0;  // Manim default (8 * 16/9)
    static constexpr double FrameHeight = 8.0;
    static constexpr int FileVersion = 1;

    QString title = QStringLiteral("Untitled");
    QString sceneName = QStringLiteral("ForgeScene");
    QColor background = QColor("#000000");
    double length = 10.0;    // seconds

    std::vector<SceneObject> objects;   // drawing order: first = bottom
    std::vector<AnimClip> clips;
    std::vector<AudioClip> audio;

    // Lookup helpers (return nullptr when not found)
    SceneObject *object(const QString &id);
    const SceneObject *object(const QString &id) const;
    AnimClip *clip(const QString &id);
    const AnimClip *clip(const QString &id) const;
    AudioClip *audioClip(const QString &id);

    // Clips belonging to one object, sorted by start time.
    std::vector<const AnimClip *> clipsFor(const QString &objectId) const;

    // Latest end time of any clip or audio clip.
    double contentEnd() const;
    // The length the render will actually use.
    double effectiveLength() const;

    // Unique ids
    QString newObjectId() const;
    QString newClipId() const;
    QString newAudioId() const;

    void removeObject(const QString &id);   // also removes its clips
    void removeClip(const QString &id);
    void removeAudio(const QString &id);

    // Simple sanity checks. Returns human-readable warnings.
    QStringList validate() const;

    QJsonObject toJson() const;
    static Project fromJson(const QJsonObject &o);

    bool save(const QString &path, QString *error = nullptr) const;
    static bool load(const QString &path, Project &out, QString *error = nullptr);
};

// A fresh object of the given type with sensible defaults.
SceneObject makeDefaultObject(ObjType type, const QString &id);
