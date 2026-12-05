// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// Properties of whatever is selected: an object, an animation clip, an audio
// clip, or (with nothing selected) the project itself.

#pragma once

#include "model/Project.h"

#include <QWidget>
#include <functional>

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

class InspectorPanel : public QWidget {
    Q_OBJECT
public:
    explicit InspectorPanel(Project *project, QWidget *parent = nullptr);

    void showProject();
    void showObject(const QString &id);
    void showClip(const QString &id);
    void showAudio(const QString &id);

    // Re-read values from the model (after canvas/timeline drags, undo, ...).
    void refresh();

signals:
    void editStarted(const QString &key);
    void edited();
    void requestAddClip(const QString &objectId, AnimType type);
    void requestDeleteClip(const QString &clipId);
    void requestDeleteObject(const QString &objectId);
    void requestDeleteAudio(const QString &audioId);
    void requestReplaceAudio(const QString &audioId);

private:
    enum Page { ProjectPage, ObjectPage, ClipPage, AudioPage };

    QWidget *buildProjectPage();
    QWidget *buildObjectPage();
    QWidget *buildClipPage();
    QWidget *buildAudioPage();

    QDoubleSpinBox *makeSpin(double min, double max, double step, int decimals, const QString &suffix,
                             const QString &field, std::function<void(double)> apply);
    QPushButton *makeColorButton(const QString &field, std::function<void(const QColor &)> apply);
    static void setButtonColor(QPushButton *b, const QColor &c);
    void change(const QString &field, const std::function<void()> &apply);
    void setSpin(QDoubleSpinBox *s, double v);

    Project *m_project;
    QStackedWidget *m_stack = nullptr;
    QString m_objectId, m_clipId, m_audioId;
    bool m_updating = false;

    // Project page
    QLineEdit *m_title = nullptr;
    QLineEdit *m_sceneName = nullptr;
    QPushButton *m_background = nullptr;
    QDoubleSpinBox *m_length = nullptr;

    // Object page
    QFormLayout *m_objForm = nullptr;
    QLabel *m_objType = nullptr;
    QLineEdit *m_objName = nullptr;
    QPlainTextEdit *m_objText = nullptr;
    QDoubleSpinBox *m_objFont = nullptr;
    QDoubleSpinBox *m_objX = nullptr, *m_objY = nullptr;
    QDoubleSpinBox *m_objW = nullptr, *m_objH = nullptr;
    QLabel *m_objWLabel = nullptr;
    QDoubleSpinBox *m_objScale = nullptr, *m_objRot = nullptr;
    QPushButton *m_objStroke = nullptr, *m_objFill = nullptr;
    QDoubleSpinBox *m_objFillOpacity = nullptr, *m_objStrokeWidth = nullptr;

    // Clip page
    QFormLayout *m_clipForm = nullptr;
    QLabel *m_clipObject = nullptr;
    QComboBox *m_clipType = nullptr;
    QDoubleSpinBox *m_clipStart = nullptr, *m_clipDur = nullptr;
    QComboBox *m_clipEasing = nullptr;
    QDoubleSpinBox *m_clipTX = nullptr, *m_clipTY = nullptr;
    QLabel *m_clipMoveHint = nullptr;
    QDoubleSpinBox *m_clipFactor = nullptr, *m_clipAngle = nullptr;
    QPushButton *m_clipColor = nullptr;

    // Audio page
    QLabel *m_audioFile = nullptr;
    QDoubleSpinBox *m_audioStart = nullptr;
    QLabel *m_audioDur = nullptr;
    QDoubleSpinBox *m_audioGain = nullptr;
};
