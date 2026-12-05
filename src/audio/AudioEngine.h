// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.
//
// Plays the project's audio clips in sync with the editor's playhead, and
// decodes each file once to get its length and a waveform for the timeline.

#pragma once

#include "model/Project.h"

#include <QHash>
#include <QObject>
#include <QVector>
#include <memory>

class QAudioDecoder;
class QAudioOutput;
class QMediaPlayer;

struct Waveform {
    double duration = 0.0;          // seconds (0 while unknown)
    double bucketSeconds = 0.02;    // seconds per peak value
    QVector<float> peaks;           // 0..1
    bool ready = false;
};

class AudioEngine : public QObject {
    Q_OBJECT
public:
    explicit AudioEngine(QObject *parent = nullptr);
    ~AudioEngine() override;

    // Rebuild players to match the project's audio clips (cheap if unchanged).
    void sync(const Project &project);

    void play(double fromTime);
    void tick(double time);         // call every frame while playing
    void stop();
    bool isPlaying() const { return m_playing; }

    // Waveform/duration for a file (requests decoding the first time).
    const Waveform *waveform(const QString &path);

signals:
    void waveformReady(const QString &path, double duration);

private:
    struct Track {
        QString clipId;
        QString path;
        double start = 0.0;
        double duration = 0.0;
        double gainDb = 0.0;
        QMediaPlayer *player = nullptr;
        QAudioOutput *output = nullptr;
        bool started = false;
    };

    void startTrackAt(Track &t, double time);
    void requestDecode(const QString &path);
    void probeDurationWithPlayer(const QString &path);

    std::vector<Track> m_tracks;
    QHash<QString, Waveform> m_waveforms;
    QHash<QString, QAudioDecoder *> m_decoders;
    bool m_playing = false;
};
