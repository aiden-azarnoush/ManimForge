// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "model/Project.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

// ---------------------------------------------------------------------------
// Type tables
// ---------------------------------------------------------------------------

namespace {

struct ObjTypeInfo { ObjType type; const char *key; const char *name; };
const ObjTypeInfo kObjTypes[] = {
    {ObjType::Text, "text", "Text"},
    {ObjType::MathTex, "mathtex", "LaTeX"},
    {ObjType::Circle, "circle", "Circle"},
    {ObjType::Square, "square", "Square"},
    {ObjType::Rectangle, "rectangle", "Rectangle"},
    {ObjType::Triangle, "triangle", "Triangle"},
    {ObjType::Dot, "dot", "Dot"},
    {ObjType::Line, "line", "Line"},
    {ObjType::Arrow, "arrow", "Arrow"},
    {ObjType::Axes, "axes", "Axes"},
};

struct AnimTypeInfo { AnimType type; const char *key; const char *name; };
const AnimTypeInfo kAnimTypes[] = {
    {AnimType::Create, "create", "Create"},
    {AnimType::Write, "write", "Write"},
    {AnimType::FadeIn, "fade_in", "Fade In"},
    {AnimType::GrowFromCenter, "grow", "Grow From Center"},
    {AnimType::FadeOut, "fade_out", "Fade Out"},
    {AnimType::Uncreate, "uncreate", "Uncreate"},
    {AnimType::MoveTo, "move_to", "Move To"},
    {AnimType::Scale, "scale", "Scale"},
    {AnimType::Rotate, "rotate", "Rotate"},
    {AnimType::ChangeColor, "change_color", "Change Color"},
    {AnimType::Indicate, "indicate", "Indicate"},
};

QString colorToString(const QColor &c) { return c.name(QColor::HexRgb).toUpper(); }

QColor colorFromJson(const QJsonValue &v, const QColor &fallback) {
    const QColor c(v.toString());
    return c.isValid() ? c : fallback;
}

}  // namespace

QString objTypeName(ObjType t) {
    for (const auto &i : kObjTypes) if (i.type == t) return QString::fromLatin1(i.name);
    return QStringLiteral("Object");
}

QString objTypeKey(ObjType t) {
    for (const auto &i : kObjTypes) if (i.type == t) return QString::fromLatin1(i.key);
    return QStringLiteral("circle");
}

ObjType objTypeFromKey(const QString &k) {
    for (const auto &i : kObjTypes) if (k == QLatin1String(i.key)) return i.type;
    return ObjType::Circle;
}

QList<ObjType> allObjTypes() {
    QList<ObjType> out;
    for (const auto &i : kObjTypes) out << i.type;
    return out;
}

QString animTypeName(AnimType t) {
    for (const auto &i : kAnimTypes) if (i.type == t) return QString::fromLatin1(i.name);
    return QStringLiteral("Animation");
}

QString animTypeKey(AnimType t) {
    for (const auto &i : kAnimTypes) if (i.type == t) return QString::fromLatin1(i.key);
    return QStringLiteral("create");
}

AnimType animTypeFromKey(const QString &k) {
    for (const auto &i : kAnimTypes) if (k == QLatin1String(i.key)) return i.type;
    return AnimType::Create;
}

QList<AnimType> allAnimTypes() {
    QList<AnimType> out;
    for (const auto &i : kAnimTypes) out << i.type;
    return out;
}

bool animIsIntroducer(AnimType t) {
    return t == AnimType::Create || t == AnimType::Write || t == AnimType::FadeIn ||
           t == AnimType::GrowFromCenter;
}

bool animIsRemover(AnimType t) {
    return t == AnimType::FadeOut || t == AnimType::Uncreate;
}

QStringList easingNames() {
    return {QStringLiteral("smooth"),       QStringLiteral("linear"),
            QStringLiteral("rush_into"),    QStringLiteral("rush_from"),
            QStringLiteral("ease_in_out_sine"), QStringLiteral("ease_out_back"),
            QStringLiteral("there_and_back"), QStringLiteral("double_smooth")};
}

// ---------------------------------------------------------------------------
// SceneObject
// ---------------------------------------------------------------------------

QJsonObject SceneObject::toJson() const {
    QJsonObject o;
    o["id"] = id;
    o["name"] = name;
    o["type"] = objTypeKey(type);
    o["x"] = x;
    o["y"] = y;
    o["rotation"] = rotation;
    o["scale"] = scale;
    o["width"] = width;
    o["height"] = height;
    o["strokeColor"] = colorToString(strokeColor);
    o["fillColor"] = colorToString(fillColor);
    o["fillOpacity"] = fillOpacity;
    o["strokeWidth"] = strokeWidth;
    o["text"] = text;
    o["fontSize"] = fontSize;
    return o;
}

SceneObject SceneObject::fromJson(const QJsonObject &o) {
    SceneObject s;
    s.id = o["id"].toString();
    s.type = objTypeFromKey(o["type"].toString());
    s.name = o["name"].toString(objTypeName(s.type));
    s.x = o["x"].toDouble(0.0);
    s.y = o["y"].toDouble(0.0);
    s.rotation = o["rotation"].toDouble(0.0);
    s.scale = o["scale"].toDouble(1.0);
    s.width = o["width"].toDouble(2.0);
    s.height = o["height"].toDouble(1.0);
    s.strokeColor = colorFromJson(o["strokeColor"], s.strokeColor);
    s.fillColor = colorFromJson(o["fillColor"], s.fillColor);
    s.fillOpacity = o["fillOpacity"].toDouble(0.0);
    s.strokeWidth = o["strokeWidth"].toDouble(4.0);
    s.text = o["text"].toString(QStringLiteral("Hello"));
    s.fontSize = o["fontSize"].toDouble(48.0);
    return s;
}

SceneObject makeDefaultObject(ObjType type, const QString &id) {
    SceneObject s;
    s.id = id;
    s.type = type;
    s.name = objTypeName(type);
    switch (type) {
    case ObjType::Text:
        s.text = QStringLiteral("Hello, Manim");
        s.strokeColor = s.fillColor = QColor("#FFFFFF");
        s.fillOpacity = 1.0;
        break;
    case ObjType::MathTex:
        s.text = QStringLiteral("e^{i\\pi} + 1 = 0");
        s.strokeColor = s.fillColor = QColor("#FFFFFF");
        s.fillOpacity = 1.0;
        break;
    case ObjType::Circle:
        s.width = 2.0;
        s.strokeColor = s.fillColor = QColor("#58C4DD");
        s.fillOpacity = 0.3;
        break;
    case ObjType::Square:
        s.width = 2.0;
        s.strokeColor = s.fillColor = QColor("#83C167");
        s.fillOpacity = 0.3;
        break;
    case ObjType::Rectangle:
        s.width = 3.0;
        s.height = 1.6;
        s.strokeColor = s.fillColor = QColor("#FFFF00");
        s.fillOpacity = 0.2;
        break;
    case ObjType::Triangle:
        s.width = 2.0;
        s.strokeColor = s.fillColor = QColor("#FC6255");
        s.fillOpacity = 0.3;
        break;
    case ObjType::Dot:
        s.width = 0.16;
        s.strokeColor = s.fillColor = QColor("#FFFFFF");
        s.fillOpacity = 1.0;
        break;
    case ObjType::Line:
    case ObjType::Arrow:
        s.width = 3.0;
        s.strokeColor = s.fillColor = QColor("#FFFFFF");
        break;
    case ObjType::Axes:
        s.width = 8.0;
        s.height = 5.0;
        s.strokeColor = s.fillColor = QColor("#FFFFFF");
        s.strokeWidth = 2.0;
        break;
    }
    return s;
}

// ---------------------------------------------------------------------------
// AnimClip
// ---------------------------------------------------------------------------

QJsonObject AnimClip::toJson() const {
    QJsonObject o;
    o["id"] = id;
    o["object"] = objectId;
    o["type"] = animTypeKey(type);
    o["start"] = start;
    o["duration"] = duration;
    o["easing"] = easing;
    o["targetX"] = targetX;
    o["targetY"] = targetY;
    o["factor"] = factor;
    o["angle"] = angle;
    o["color"] = colorToString(color);
    return o;
}

AnimClip AnimClip::fromJson(const QJsonObject &o) {
    AnimClip c;
    c.id = o["id"].toString();
    c.objectId = o["object"].toString();
    c.type = animTypeFromKey(o["type"].toString());
    c.start = std::max(0.0, o["start"].toDouble(0.0));
    c.duration = std::max(0.05, o["duration"].toDouble(1.0));
    c.easing = o["easing"].toString(QStringLiteral("smooth"));
    if (!easingNames().contains(c.easing)) c.easing = QStringLiteral("smooth");
    c.targetX = o["targetX"].toDouble(0.0);
    c.targetY = o["targetY"].toDouble(0.0);
    c.factor = o["factor"].toDouble(1.5);
    c.angle = o["angle"].toDouble(90.0);
    c.color = colorFromJson(o["color"], c.color);
    return c;
}

// ---------------------------------------------------------------------------
// AudioClip
// ---------------------------------------------------------------------------

QJsonObject AudioClip::toJson() const {
    QJsonObject o;
    o["id"] = id;
    o["path"] = path;
    o["start"] = start;
    o["duration"] = duration;
    o["gainDb"] = gainDb;
    return o;
}

AudioClip AudioClip::fromJson(const QJsonObject &o) {
    AudioClip a;
    a.id = o["id"].toString();
    a.path = o["path"].toString();
    a.start = std::max(0.0, o["start"].toDouble(0.0));
    a.duration = std::max(0.0, o["duration"].toDouble(0.0));
    a.gainDb = o["gainDb"].toDouble(0.0);
    return a;
}

// ---------------------------------------------------------------------------
// Project
// ---------------------------------------------------------------------------

SceneObject *Project::object(const QString &id) {
    for (auto &o : objects) if (o.id == id) return &o;
    return nullptr;
}

const SceneObject *Project::object(const QString &id) const {
    for (const auto &o : objects) if (o.id == id) return &o;
    return nullptr;
}

AnimClip *Project::clip(const QString &id) {
    for (auto &c : clips) if (c.id == id) return &c;
    return nullptr;
}

const AnimClip *Project::clip(const QString &id) const {
    for (const auto &c : clips) if (c.id == id) return &c;
    return nullptr;
}

AudioClip *Project::audioClip(const QString &id) {
    for (auto &a : audio) if (a.id == id) return &a;
    return nullptr;
}

std::vector<const AnimClip *> Project::clipsFor(const QString &objectId) const {
    std::vector<const AnimClip *> out;
    for (const auto &c : clips) if (c.objectId == objectId) out.push_back(&c);
    std::stable_sort(out.begin(), out.end(),
                     [](const AnimClip *a, const AnimClip *b) { return a->start < b->start; });
    return out;
}

double Project::contentEnd() const {
    double end = 0.0;
    for (const auto &c : clips) end = std::max(end, c.end());
    for (const auto &a : audio) end = std::max(end, a.end());
    return end;
}

double Project::effectiveLength() const {
    return std::max({length, contentEnd(), 0.5});
}

namespace {
template <typename Container>
QString nextId(const Container &items, const QString &prefix) {
    int n = 1;
    for (const auto &item : items) {
        if (item.id.startsWith(prefix)) {
            bool ok = false;
            const int v = item.id.mid(prefix.size()).toInt(&ok);
            if (ok) n = std::max(n, v + 1);
        }
    }
    return prefix + QString::number(n);
}
}  // namespace

QString Project::newObjectId() const { return nextId(objects, QStringLiteral("obj")); }
QString Project::newClipId() const { return nextId(clips, QStringLiteral("clip")); }
QString Project::newAudioId() const { return nextId(audio, QStringLiteral("audio")); }

void Project::removeObject(const QString &id) {
    objects.erase(std::remove_if(objects.begin(), objects.end(),
                                 [&](const SceneObject &o) { return o.id == id; }),
                  objects.end());
    clips.erase(std::remove_if(clips.begin(), clips.end(),
                               [&](const AnimClip &c) { return c.objectId == id; }),
                clips.end());
}

void Project::removeClip(const QString &id) {
    clips.erase(std::remove_if(clips.begin(), clips.end(),
                               [&](const AnimClip &c) { return c.id == id; }),
                clips.end());
}

void Project::removeAudio(const QString &id) {
    audio.erase(std::remove_if(audio.begin(), audio.end(),
                               [&](const AudioClip &a) { return a.id == id; }),
                audio.end());
}

QStringList Project::validate() const {
    QStringList warnings;
    for (const auto &obj : objects) {
        const auto list = clipsFor(obj.id);
        for (size_t i = 0; i + 1 < list.size(); ++i) {
            if (list[i + 1]->start < list[i]->end() - 1e-6) {
                warnings << QStringLiteral("\"%1\": \"%2\" overlaps \"%3\". Overlapping clips on one "
                                           "object fight each other in Manim; the later one wins.")
                                .arg(obj.name, animTypeName(list[i]->type),
                                     animTypeName(list[i + 1]->type));
            }
        }
        bool removed = false;
        for (const AnimClip *c : list) {
            if (removed && !animIsIntroducer(c->type)) {
                warnings << QStringLiteral("\"%1\": \"%2\" at %3 s happens after the object was removed.")
                                .arg(obj.name, animTypeName(c->type))
                                .arg(c->start, 0, 'f', 2);
            }
            if (animIsRemover(c->type)) removed = true;
            if (animIsIntroducer(c->type)) removed = false;
        }
    }
    for (const auto &a : audio) {
        if (!QFileInfo::exists(a.path))
            warnings << QStringLiteral("Audio file not found: %1").arg(a.path);
    }
    return warnings;
}

QJsonObject Project::toJson() const {
    QJsonObject root;
    root["format"] = QStringLiteral("manimforge");
    root["version"] = FileVersion;
    root["title"] = title;
    root["sceneName"] = sceneName;
    root["background"] = colorToString(background);
    root["length"] = length;

    QJsonArray objs, cls, aud;
    for (const auto &o : objects) objs.append(o.toJson());
    for (const auto &c : clips) cls.append(c.toJson());
    for (const auto &a : audio) aud.append(a.toJson());
    root["objects"] = objs;
    root["clips"] = cls;
    root["audio"] = aud;
    return root;
}

Project Project::fromJson(const QJsonObject &root) {
    Project p;
    p.title = root["title"].toString(QStringLiteral("Untitled"));
    p.sceneName = root["sceneName"].toString(QStringLiteral("ForgeScene"));
    p.background = colorFromJson(root["background"], QColor("#000000"));
    p.length = std::max(0.5, root["length"].toDouble(10.0));
    for (const auto &v : root["objects"].toArray()) p.objects.push_back(SceneObject::fromJson(v.toObject()));
    for (const auto &v : root["clips"].toArray()) {
        AnimClip c = AnimClip::fromJson(v.toObject());
        if (p.object(c.objectId)) p.clips.push_back(c);   // drop orphaned clips
    }
    for (const auto &v : root["audio"].toArray()) p.audio.push_back(AudioClip::fromJson(v.toObject()));
    return p;
}

bool Project::save(const QString &path, QString *error) const {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

bool Project::load(const QString &path, Project &out, QString *error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Not a valid project file: %1").arg(pe.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    if (root["format"].toString() != QLatin1String("manimforge")) {
        if (error) *error = QStringLiteral("This file is not a ManimForge project.");
        return false;
    }
    out = Project::fromJson(root);

    // Resolve relative audio paths against the project's folder.
    const QFileInfo info(path);
    for (auto &a : out.audio) {
        if (!a.path.isEmpty() && QFileInfo(a.path).isRelative())
            a.path = info.absoluteDir().absoluteFilePath(a.path);
    }
    return true;
}
