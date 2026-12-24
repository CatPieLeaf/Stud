#include "sounds.h"

#include "stud/stud_paths.h"

#include <QAudioOutput>
#include <QCoreApplication>
#include <QMediaPlayer>
#include <QPointer>
#include <QPropertyAnimation>
#include <QUrl>

#include <cstdio>

namespace stud::ui::sounds {

namespace {

constexpr int kFadeMs = 800;

QPointer<QMediaPlayer> g_music;

// `volume` percent as loud as it sounds, not as the signal is scaled.
float loudness(int volume) {
    return float(QAudio::convertVolume(volume / 100.0f, QAudio::LogarithmicVolumeScale, QAudio::LinearVolumeScale));
}

// Plays `file` and deletes itself when it ends or can't be played.
QMediaPlayer* play(const std::string& file, int volume, int loops) {
    if (file.empty() || volume <= 0) return nullptr;
    auto* player = new QMediaPlayer(qApp);
    auto* output = new QAudioOutput(player);
    output->setVolume(loudness(volume));
    player->setAudioOutput(output);
    player->setLoops(loops);
    QObject::connect(player, &QMediaPlayer::mediaStatusChanged, player, [player](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) player->deleteLater();
    });
    QObject::connect(player, &QMediaPlayer::errorOccurred, player, [player](QMediaPlayer::Error, const QString& error) {
        std::fprintf(stderr, "stud: could not play a sound: %s\n", qPrintable(error));
        player->deleteLater();
    });
    player->setSource(QUrl::fromLocalFile(QString::fromStdString(file)));
    player->play();
    return player;
}

}

QString folder() { return QString::fromStdString(stud::paths::data_dir()) + QStringLiteral("/sounds"); }

void play_launch(const stud::config::StudSettings& settings) {
    play(settings.launch_sound, settings.sound_volume, QMediaPlayer::Once);
}

void start_music(const stud::config::StudSettings& settings) {
    const bool wanted = !settings.music.empty() && settings.sound_volume > 0;
    if (g_music != nullptr && wanted && g_music->source() == QUrl::fromLocalFile(QString::fromStdString(settings.music))) {
        g_music->audioOutput()->setVolume(loudness(settings.sound_volume));
        return;
    }
    stop_music();
    g_music = play(settings.music, settings.sound_volume, QMediaPlayer::Infinite);
}

bool music_plays() { return g_music != nullptr; }

void stop_music() {
    QMediaPlayer* const music = g_music;
    if (music == nullptr) return;
    g_music = nullptr;
    auto* fade = new QPropertyAnimation(music->audioOutput(), "volume", music);
    fade->setEndValue(0.0f);
    fade->setDuration(kFadeMs);
    QObject::connect(fade, &QPropertyAnimation::finished, music, &QObject::deleteLater);
    fade->start();
}

}
