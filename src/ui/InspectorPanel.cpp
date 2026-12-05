// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "ui/InspectorPanel.h"

#include "ui/TimelineWidget.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

QLabel *heading(const QString &text, QWidget *parent) {
    auto *l = new QLabel(QStringLiteral("<b>%1</b>").arg(text.toHtmlEscaped()), parent);
    l->setContentsMargins(0, 4, 0, 6);
    return l;
}

QLabel *hint(const QString &text, QWidget *parent) {
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    l->setFont(f);
    l->setStyleSheet(QStringLiteral("color: palette(mid);"));
    return l;
}

QWidget *scrollWrap(QWidget *inner) {
    auto *scroll = new QScrollArea;
    scroll->setWidget(inner);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    return scroll;
}

}  // namespace

InspectorPanel::InspectorPanel(Project *project, QWidget *parent) : QWidget(parent), m_project(project) {
    m_stack = new QStackedWidget(this);
    m_stack->addWidget(scrollWrap(buildProjectPage()));
    m_stack->addWidget(scrollWrap(buildObjectPage()));
    m_stack->addWidget(scrollWrap(buildClipPage()));
    m_stack->addWidget(scrollWrap(buildAudioPage()));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_stack);
    setMinimumWidth(270);
    showProject();
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void InspectorPanel::change(const QString &field, const std::function<void()> &apply) {
    if (m_updating) return;
    const QString id = m_stack->currentIndex() == ObjectPage ? m_objectId
                       : m_stack->currentIndex() == ClipPage  ? m_clipId
                       : m_stack->currentIndex() == AudioPage ? m_audioId
                                                              : QStringLiteral("project");
    emit editStarted(QStringLiteral("inspector:%1:%2").arg(field, id));
    apply();
    emit edited();
}

QDoubleSpinBox *InspectorPanel::makeSpin(double min, double max, double step, int decimals, const QString &suffix,
                                         const QString &field, std::function<void(double)> apply) {
    auto *s = new QDoubleSpinBox(this);
    s->setRange(min, max);
    s->setSingleStep(step);
    s->setDecimals(decimals);
    s->setSuffix(suffix);
    s->setKeyboardTracking(false);
    s->setAccelerated(true);
    connect(s, &QDoubleSpinBox::valueChanged, this, [this, field, apply](double v) { change(field, [&]() { apply(v); }); });
    return s;
}

void InspectorPanel::setButtonColor(QPushButton *b, const QColor &c) {
    b->setProperty("color", c);
    b->setText(c.name().toUpper());
    const double luma = 0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF();
    const QColor textColor = luma > 0.6 ? Qt::black : Qt::white;
    b->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid #555; "
                                    "border-radius: 4px; padding: 4px; }")
                         .arg(c.name(), textColor.name()));
}

QPushButton *InspectorPanel::makeColorButton(const QString &field, std::function<void(const QColor &)> apply) {
    auto *b = new QPushButton(this);
    setButtonColor(b, Qt::white);
    connect(b, &QPushButton::clicked, this, [this, b, field, apply]() {
        const QColor current = b->property("color").value<QColor>();
        const QColor c = QColorDialog::getColor(current, this, tr("Choose colour"));
        if (!c.isValid()) return;
        setButtonColor(b, c);
        change(field, [&]() { apply(c); });
    });
    return b;
}

void InspectorPanel::setSpin(QDoubleSpinBox *s, double v) {
    if (std::abs(s->value() - v) > 1e-9) s->setValue(v);
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------

QWidget *InspectorPanel::buildProjectPage() {
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->addRow(heading(tr("Project"), page));

    m_title = new QLineEdit(page);
    connect(m_title, &QLineEdit::textEdited, this, [this](const QString &t) {
        change(QStringLiteral("title"), [&]() { m_project->title = t; });
    });
    m_sceneName = new QLineEdit(page);
    m_sceneName->setToolTip(tr("The Python class name of the Manim scene"));
    connect(m_sceneName, &QLineEdit::textEdited, this, [this](const QString &t) {
        change(QStringLiteral("scene"), [&]() { m_project->sceneName = t; });
    });
    m_background = makeColorButton(QStringLiteral("bg"), [this](const QColor &c) { m_project->background = c; });
    m_length = makeSpin(0.5, 3600, 0.5, 2, QStringLiteral(" s"), QStringLiteral("length"),
                        [this](double v) { m_project->length = v; });

    form->addRow(tr("Title"), m_title);
    form->addRow(tr("Scene name"), m_sceneName);
    form->addRow(tr("Background"), m_background);
    form->addRow(tr("Length"), m_length);
    form->addRow(hint(tr("The video is at least this long, and grows to fit your clips and audio.\n\n"
                         "Select an object, clip or audio track to edit it here."),
                      page));
    return page;
}

QWidget *InspectorPanel::buildObjectPage() {
    auto *page = new QWidget;
    m_objForm = new QFormLayout(page);
    m_objType = heading(QString(), page);
    m_objForm->addRow(m_objType);

    m_objName = new QLineEdit(page);
    connect(m_objName, &QLineEdit::textEdited, this, [this](const QString &t) {
        change(QStringLiteral("name"), [&]() { if (auto *o = m_project->object(m_objectId)) o->name = t; });
    });
    m_objText = new QPlainTextEdit(page);
    m_objText->setFixedHeight(70);
    connect(m_objText, &QPlainTextEdit::textChanged, this, [this]() {
        const QString t = m_objText->toPlainText();
        change(QStringLiteral("text"), [&]() { if (auto *o = m_project->object(m_objectId)) o->text = t; });
    });

    auto objField = [this](auto setter) {
        return [this, setter](double v) { if (auto *o = m_project->object(m_objectId)) setter(*o, v); };
    };
    m_objFont = makeSpin(4, 400, 2, 0, QString(), "font", objField([](SceneObject &o, double v) { o.fontSize = v; }));
    m_objX = makeSpin(-50, 50, 0.1, 2, QString(), "x", objField([](SceneObject &o, double v) { o.x = v; }));
    m_objY = makeSpin(-50, 50, 0.1, 2, QString(), "y", objField([](SceneObject &o, double v) { o.y = v; }));
    m_objW = makeSpin(0.01, 100, 0.1, 2, QString(), "w", objField([](SceneObject &o, double v) { o.width = v; }));
    m_objH = makeSpin(0.01, 100, 0.1, 2, QString(), "h", objField([](SceneObject &o, double v) { o.height = v; }));
    m_objScale = makeSpin(0.01, 100, 0.1, 2, QStringLiteral("×"), "scale",
                          objField([](SceneObject &o, double v) { o.scale = v; }));
    m_objRot = makeSpin(-3600, 3600, 5, 1, QStringLiteral("°"), "rot",
                        objField([](SceneObject &o, double v) { o.rotation = v; }));
    m_objStroke = makeColorButton("stroke", [this](const QColor &c) {
        if (auto *o = m_project->object(m_objectId)) o->strokeColor = c;
    });
    m_objFill = makeColorButton("fill", [this](const QColor &c) {
        if (auto *o = m_project->object(m_objectId)) o->fillColor = c;
    });
    m_objFillOpacity = makeSpin(0, 1, 0.05, 2, QString(), "fillop",
                                objField([](SceneObject &o, double v) { o.fillOpacity = v; }));
    m_objStrokeWidth = makeSpin(0, 50, 0.5, 1, QString(), "sw",
                                objField([](SceneObject &o, double v) { o.strokeWidth = v; }));

    auto *pos = new QHBoxLayout;
    pos->addWidget(new QLabel(QStringLiteral("x"), page));
    pos->addWidget(m_objX, 1);
    pos->addWidget(new QLabel(QStringLiteral("y"), page));
    pos->addWidget(m_objY, 1);

    m_objWLabel = new QLabel(tr("Width"), page);
    m_objForm->addRow(tr("Name"), m_objName);
    m_objForm->addRow(tr("Text"), m_objText);
    m_objForm->addRow(tr("Font size"), m_objFont);
    m_objForm->addRow(tr("Position"), pos);
    m_objForm->addRow(m_objWLabel, m_objW);
    m_objForm->addRow(tr("Height"), m_objH);
    m_objForm->addRow(tr("Scale"), m_objScale);
    m_objForm->addRow(tr("Rotation"), m_objRot);
    m_objForm->addRow(tr("Stroke colour"), m_objStroke);
    m_objForm->addRow(tr("Fill colour"), m_objFill);
    m_objForm->addRow(tr("Fill opacity"), m_objFillOpacity);
    m_objForm->addRow(tr("Stroke width"), m_objStrokeWidth);

    auto *addAnim = new QPushButton(tr("Add animation at playhead ▾"), page);
    auto *menu = new QMenu(addAnim);
    for (AnimType t : allAnimTypes()) {
        QPixmap pm(12, 12);
        pm.fill(TimelineWidget::clipColor(t));
        menu->addAction(QIcon(pm), animTypeName(t), this, [this, t]() { emit requestAddClip(m_objectId, t); });
    }
    addAnim->setMenu(menu);
    auto *del = new QPushButton(tr("Delete object"), page);
    connect(del, &QPushButton::clicked, this, [this]() { emit requestDeleteObject(m_objectId); });

    m_objForm->addRow(addAnim);
    m_objForm->addRow(del);
    m_objForm->addRow(hint(tr("Positions are in Manim units: the frame is about 14.2 wide and 8 tall, "
                              "with (0, 0) in the middle. Drag on the stage to move; hold Shift to snap."),
                           page));
    return page;
}

QWidget *InspectorPanel::buildClipPage() {
    auto *page = new QWidget;
    m_clipForm = new QFormLayout(page);
    m_clipForm->addRow(heading(tr("Animation"), page));

    m_clipObject = new QLabel(page);
    m_clipType = new QComboBox(page);
    for (AnimType t : allAnimTypes()) m_clipType->addItem(animTypeName(t), animTypeKey(t));
    connect(m_clipType, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_updating) return;
        const AnimType type = animTypeFromKey(m_clipType->currentData().toString());
        change(QStringLiteral("type"), [&]() { if (auto *c = m_project->clip(m_clipId)) c->type = type; });
        refresh();
    });

    auto clipField = [this](auto setter) {
        return [this, setter](double v) { if (auto *c = m_project->clip(m_clipId)) setter(*c, v); };
    };
    m_clipStart = makeSpin(0, 3600, 0.1, 2, QStringLiteral(" s"), "start",
                           clipField([](AnimClip &c, double v) { c.start = v; }));
    m_clipDur = makeSpin(0.05, 600, 0.1, 2, QStringLiteral(" s"), "dur",
                         clipField([](AnimClip &c, double v) { c.duration = v; }));
    m_clipEasing = new QComboBox(page);
    m_clipEasing->addItems(easingNames());
    connect(m_clipEasing, &QComboBox::currentTextChanged, this, [this](const QString &e) {
        change(QStringLiteral("easing"), [&]() { if (auto *c = m_project->clip(m_clipId)) c->easing = e; });
    });
    m_clipTX = makeSpin(-50, 50, 0.1, 2, QString(), "tx", clipField([](AnimClip &c, double v) { c.targetX = v; }));
    m_clipTY = makeSpin(-50, 50, 0.1, 2, QString(), "ty", clipField([](AnimClip &c, double v) { c.targetY = v; }));
    m_clipFactor = makeSpin(0.01, 100, 0.1, 2, QStringLiteral("×"), "factor",
                            clipField([](AnimClip &c, double v) { c.factor = v; }));
    m_clipAngle = makeSpin(-3600, 3600, 15, 1, QStringLiteral("°"), "angle",
                           clipField([](AnimClip &c, double v) { c.angle = v; }));
    m_clipColor = makeColorButton("color", [this](const QColor &col) {
        if (auto *c = m_project->clip(m_clipId)) c->color = col;
    });

    auto *target = new QHBoxLayout;
    target->addWidget(new QLabel(QStringLiteral("x"), page));
    target->addWidget(m_clipTX, 1);
    target->addWidget(new QLabel(QStringLiteral("y"), page));
    target->addWidget(m_clipTY, 1);
    auto *targetWidget = new QWidget(page);
    targetWidget->setLayout(target);
    target->setContentsMargins(0, 0, 0, 0);

    m_clipMoveHint = hint(tr("Tip: with this clip selected, drag the object on the stage to set where it goes."), page);

    m_clipForm->addRow(tr("Object"), m_clipObject);
    m_clipForm->addRow(tr("Type"), m_clipType);
    m_clipForm->addRow(tr("Start"), m_clipStart);
    m_clipForm->addRow(tr("Duration"), m_clipDur);
    m_clipForm->addRow(tr("Easing"), m_clipEasing);
    m_clipForm->addRow(tr("Move to"), targetWidget);
    m_clipForm->addRow(m_clipMoveHint);
    m_clipForm->addRow(tr("Scale by"), m_clipFactor);
    m_clipForm->addRow(tr("Angle"), m_clipAngle);
    m_clipForm->addRow(tr("New colour"), m_clipColor);

    auto *del = new QPushButton(tr("Delete animation"), page);
    connect(del, &QPushButton::clicked, this, [this]() { emit requestDeleteClip(m_clipId); });
    m_clipForm->addRow(del);
    m_clipForm->addRow(hint(tr("Drag a clip on the timeline to move it, or drag its edges to change its "
                               "length. Hold Shift while dragging to turn snapping off."),
                            page));
    return page;
}

QWidget *InspectorPanel::buildAudioPage() {
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->addRow(heading(tr("Audio"), page));

    m_audioFile = new QLabel(page);
    m_audioFile->setWordWrap(true);
    m_audioFile->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_audioStart = makeSpin(0, 3600, 0.1, 2, QStringLiteral(" s"), "astart", [this](double v) {
        if (auto *a = m_project->audioClip(m_audioId)) a->start = v;
    });
    m_audioDur = new QLabel(page);
    m_audioGain = makeSpin(-60, 20, 1, 1, QStringLiteral(" dB"), "gain", [this](double v) {
        if (auto *a = m_project->audioClip(m_audioId)) a->gainDb = v;
    });

    auto *replace = new QPushButton(tr("Replace file…"), page);
    connect(replace, &QPushButton::clicked, this, [this]() { emit requestReplaceAudio(m_audioId); });
    auto *del = new QPushButton(tr("Remove audio"), page);
    connect(del, &QPushButton::clicked, this, [this]() { emit requestDeleteAudio(m_audioId); });

    form->addRow(tr("File"), m_audioFile);
    form->addRow(tr("Starts at"), m_audioStart);
    form->addRow(tr("Length"), m_audioDur);
    form->addRow(tr("Gain"), m_audioGain);
    form->addRow(replace);
    form->addRow(del);
    form->addRow(hint(tr("Manim mixes the audio into the final video. Positive gain is used in the "
                         "render; the editor preview can only play at up to 0 dB."),
                      page));
    return page;
}

// ---------------------------------------------------------------------------
// Selection and refresh
// ---------------------------------------------------------------------------

void InspectorPanel::showProject() {
    m_objectId.clear();
    m_clipId.clear();
    m_audioId.clear();
    m_stack->setCurrentIndex(ProjectPage);
    refresh();
}

void InspectorPanel::showObject(const QString &id) {
    if (!m_project->object(id)) return showProject();
    m_objectId = id;
    m_clipId.clear();
    m_audioId.clear();
    m_stack->setCurrentIndex(ObjectPage);
    refresh();
}

void InspectorPanel::showClip(const QString &id) {
    const AnimClip *c = m_project->clip(id);
    if (!c) return showProject();
    m_clipId = id;
    m_objectId = c->objectId;
    m_audioId.clear();
    m_stack->setCurrentIndex(ClipPage);
    refresh();
}

void InspectorPanel::showAudio(const QString &id) {
    if (!m_project->audioClip(id)) return showProject();
    m_audioId = id;
    m_objectId.clear();
    m_clipId.clear();
    m_stack->setCurrentIndex(AudioPage);
    refresh();
}

void InspectorPanel::refresh() {
    m_updating = true;
    switch (m_stack->currentIndex()) {
    case ProjectPage:
        if (m_title->text() != m_project->title) m_title->setText(m_project->title);
        if (m_sceneName->text() != m_project->sceneName) m_sceneName->setText(m_project->sceneName);
        setButtonColor(m_background, m_project->background);
        setSpin(m_length, m_project->length);
        break;

    case ObjectPage: {
        const SceneObject *o = m_project->object(m_objectId);
        if (!o) {
            m_updating = false;
            return showProject();
        }
        const bool isText = o->type == ObjType::Text || o->type == ObjType::MathTex;
        const bool hasHeight = o->type == ObjType::Rectangle || o->type == ObjType::Axes;
        const bool hasFill = !isText && o->type != ObjType::Line && o->type != ObjType::Arrow &&
                             o->type != ObjType::Axes && o->type != ObjType::Dot;
        const bool hasStroke = !isText && o->type != ObjType::Dot;

        m_objType->setText(QStringLiteral("<b>%1</b>").arg(objTypeName(o->type)));
        if (m_objName->text() != o->name) m_objName->setText(o->name);
        if (m_objText->toPlainText() != o->text) m_objText->setPlainText(o->text);
        m_objText->setPlaceholderText(o->type == ObjType::MathTex ? tr("LaTeX, e.g. \\frac{a}{b}") : QString());

        switch (o->type) {
        case ObjType::Circle:
        case ObjType::Dot: m_objWLabel->setText(tr("Diameter")); break;
        case ObjType::Square: m_objWLabel->setText(tr("Side")); break;
        case ObjType::Line:
        case ObjType::Arrow: m_objWLabel->setText(tr("Length")); break;
        default: m_objWLabel->setText(tr("Width")); break;
        }

        m_objForm->setRowVisible(m_objText, isText);
        m_objForm->setRowVisible(m_objFont, isText);
        m_objForm->setRowVisible(m_objW, !isText);
        m_objForm->setRowVisible(m_objH, hasHeight);
        m_objForm->setRowVisible(m_objStroke, hasStroke);
        m_objForm->setRowVisible(m_objStrokeWidth, hasStroke);
        m_objForm->setRowVisible(m_objFill, hasFill || isText || o->type == ObjType::Dot);
        m_objForm->setRowVisible(m_objFillOpacity, hasFill);

        setSpin(m_objFont, o->fontSize);
        setSpin(m_objX, o->x);
        setSpin(m_objY, o->y);
        setSpin(m_objW, o->width);
        setSpin(m_objH, o->height);
        setSpin(m_objScale, o->scale);
        setSpin(m_objRot, o->rotation);
        setButtonColor(m_objStroke, o->strokeColor);
        setButtonColor(m_objFill, o->fillColor);
        setSpin(m_objFillOpacity, o->fillOpacity);
        setSpin(m_objStrokeWidth, o->strokeWidth);
        break;
    }

    case ClipPage: {
        const AnimClip *c = m_project->clip(m_clipId);
        if (!c) {
            m_updating = false;
            return showProject();
        }
        const SceneObject *o = m_project->object(c->objectId);
        m_clipObject->setText(o ? o->name : QString());
        m_clipType->setCurrentIndex(m_clipType->findData(animTypeKey(c->type)));
        setSpin(m_clipStart, c->start);
        setSpin(m_clipDur, c->duration);
        if (m_clipEasing->currentText() != c->easing) m_clipEasing->setCurrentText(c->easing);
        setSpin(m_clipTX, c->targetX);
        setSpin(m_clipTY, c->targetY);
        setSpin(m_clipFactor, c->factor);
        setSpin(m_clipAngle, c->angle);
        setButtonColor(m_clipColor, c->color);

        const bool move = c->type == AnimType::MoveTo;
        m_clipForm->setRowVisible(m_clipTX->parentWidget(), move);
        m_clipForm->setRowVisible(m_clipMoveHint, move);
        m_clipForm->setRowVisible(m_clipFactor, c->type == AnimType::Scale);
        m_clipForm->setRowVisible(m_clipAngle, c->type == AnimType::Rotate);
        m_clipForm->setRowVisible(m_clipColor, c->type == AnimType::ChangeColor);
        m_clipForm->setRowVisible(m_clipEasing, c->type != AnimType::Indicate);
        break;
    }

    case AudioPage: {
        const AudioClip *a = m_project->audioClip(m_audioId);
        if (!a) {
            m_updating = false;
            return showProject();
        }
        m_audioFile->setText(QFileInfo(a->path).fileName());
        m_audioFile->setToolTip(a->path);
        setSpin(m_audioStart, a->start);
        m_audioDur->setText(a->duration > 0 ? QStringLiteral("%1 s").arg(a->duration, 0, 'f', 2) : tr("reading…"));
        setSpin(m_audioGain, a->gainDb);
        break;
    }
    }
    m_updating = false;
}
