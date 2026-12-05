// ManimForge: a visual editor for Manim animations.
// Written by Aiden Azarnoush.

#include "audio/AudioEngine.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QUrl>
#include <algorithm>
#include <cmath>

AudioEngine::AudioEngine(QObject *parent) : QObject(parent) {}

AudioEngine::~AudioEngine() {
    stop();
    for (auto &t : m_tracks) {
        delete t.player;
        delete t.output;
    }
    qDeleteAll(m_decoders);
}

void AudioEngine::sync(const Project &project) {
    // Same set of clips and files? Then just update timing and gain.
    bool same = project.audio.size() == m_tracks.size();
    if (same) {
        for (size_t i = 0; i < m_tracks.size(); ++i) {
            if (m_tracks[i].clipId != project.audio[i].id || m_tracks[i].path != project.audio[i].path) {
                same = false;
                break;
            }
        }
    }

    if (!same) {
        stop();
        for (auto &t : m_tracks) {
            t.player->deleteLater();
            t.output->deleteLater();
        }
        m_tracks.clear();
        for (const AudioClip &a : project.audio) {
            Track t;
            t.clipId = a.id;
            t.path = a.path;
            t.output = new QAudioOutput(this);
            t.player = new QMediaPlayer(this);
            t.player->setAudioOutput(t.output);
            t.player->setSource(QUrl::fromLocalFile(a.path));
            m_tracks.push_back(t);
            requestDecode(a.path);
        }
    }

    for (size_t i = 0; i < m_tracks.size(); ++i) {
        Track &t = m_tracks[i];
        const AudioClip &a = project.audio[i];
        t.start = a.start;
        t.duration = a.duration;
        t.gainDb = a.gainDb;
        t.output->setVolume(static_cast<float>(std::clamp(std::pow(10.0, a.gainDb / 20.0), 0.0, 1.0)));
    }
}

void AudioEngine::startTrackAt(Track &t, double time) {
    const double local = time - t.start;
    t.player->setPosition(static_cast<qint64>(std::max(0.0, local) * 1000.0));
    t.player->play();
    t.started = true;
}

void AudioEngine::play(double fromTime) {
    m_playing = true;
    for (auto &t : m_tracks) {
        t.started = false;
        t.player->pause();
        const double local = fromTime - t.start;
        const bool inside = local >= 0.0 && (t.duration <= 0.0 || local < t.duration);
        if (inside) startTrackAt(t, fromTime);
    }
}

void AudioEngine::tick(double time) {
    if (!m_playing) return;
    for (auto &t : m_tracks) {
        if (!t.started && time >= t.start && (t.duration <= 0.0 || time < t.start + t.duration))
            startTrackAt(t, time);
    }
}

void AudioEngine::stop() {
    m_playing = false;
    for (auto &t : m_tracks) {
        t.started = false;
        if (t.player) t.player->pause();
    }
}

const Waveform *AudioEngine::waveform(const QString &path) {
    if (path.isEmpty()) return nullptr;
    if (!m_waveforms.contains(path)) requestDecode(path);
    auto it = m_waveforms.constFind(path);
    return it == m_waveforms.constEnd() ? nullptr : &it.value();
}

void AudioEngine::requestDecode(const QString &path) {
    if (path.isEmpty() || m_waveforms.contains(path)) return;
    m_waveforms.insert(path, Waveform{});

    auto *decoder = new QAudioDecoder(this);
    m_decoders.insert(path, decoder);
    decoder->setSource(QUrl::fromLocalFile(path));

    // Running state for this decode.
    struct Acc { double bucketFrames = 0; double framesInBucket = 0; float peak = 0; qint64 totalFrames = 0; int rate = 0; };
    auto acc = std::make_shared<Acc>();

    connect(decoder, &QAudioDecoder::bufferReady, this, [this, decoder, path, acc]() {
        const QAudioBuffer buffer = decoder->read();
        if (!buffer.isValid()) return;
        const QAudioFormat fmt = buffer.format();
        const int channels = std::max(1, fmt.channelCount());
        if (acc->rate == 0) {
            acc->rate = fmt.sampleRate();
            acc->bucketFrames = std::max(1.0, acc->rate * m_waveforms[path].bucketSeconds);
        }
        const qsizetype frames = buffer.frameCount();
        Waveform &w = m_waveforms[path];

        auto sampleAt = [&](qsizetype i) -> float {
            switch (fmt.sampleFormat()) {
            case QAudioFormat::Float: return std::abs(buffer.constData<float>()[i]);
            case QAudioFormat::Int16: return std::abs(buffer.constData<qint16>()[i] / 32768.0f);
            case QAudioFormat::Int32: return std::abs(buffer.constData<qint32>()[i] / 2147483648.0f);
            case QAudioFormat::UInt8: return std::abs((buffer.constData<quint8>()[i] - 128) / 128.0f);
            default: return 0.0f;
            }
        };

        for (qsizetype f = 0; f < frames; ++f) {
            float v = 0.0f;
            for (int c = 0; c < channels; ++c) v = std::max(v, sampleAt(f * channels + c));
            acc->peak = std::max(acc->peak, v);
            if (++acc->framesInBucket >= acc->bucketFrames) {
                w.peaks.push_back(std::min(1.0f, acc->peak));
                acc->peak = 0.0f;
                acc->framesInBucket = 0;
            }
        }
        acc->totalFrames += frames;
    });

    auto finish = [this, decoder, path, acc]() {
        Waveform &w = m_waveforms[path];
        if (acc->rate > 0) w.duration = static_cast<double>(acc->totalFrames) / acc->rate;
        if (!w.peaks.isEmpty()) {
            const float maxPeak = *std::max_element(w.peaks.cbegin(), w.peaks.cend());
            if (maxPeak > 0.0f)
                for (float &p : w.peaks) p /= maxPeak;
        }
        w.ready = true;
        m_decoders.remove(path);
        decoder->deleteLater();
        if (w.duration > 0.0) emit waveformReady(path, w.duration);
        else probeDurationWithPlayer(path);
    };

    connect(decoder, &QAudioDecoder::finished, this, finish);
    connect(decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), this,
            [this, decoder, path](QAudioDecoder::Error) {
                // Decoding is not available for this file or platform: fall back to
                // asking a media player for the length (no waveform, but still usable).
                m_waveforms[path].ready = true;
                m_decoders.remove(path);
                decoder->deleteLater();
                probeDurationWithPlayer(path);
            });

    decoder->start();
}

void AudioEngine::probeDurationWithPlayer(const QString &path) {
    auto *player = new QMediaPlayer(this);
    connect(player, &QMediaPlayer::durationChanged, this, [this, player, path](qint64 ms) {
        if (ms <= 0) return;
        m_waveforms[path].duration = ms / 1000.0;
        emit waveformReady(path, ms / 1000.0);
        player->deleteLater();
    });
    connect(player, &QMediaPlayer::errorOccurred, player, &QObject::deleteLater);
    player->setSource(QUrl::fromLocalFile(path));
}
