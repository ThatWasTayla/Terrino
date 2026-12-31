// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#pragma once

#include "widgets/BaseWidget.hpp"

#include <pajlada/signals/signalholder.hpp>
#include <QElapsedTimer>
#include <QPointer>
#include <QStandardPaths>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVector>

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QSplitter;

namespace chatterino {

class LowLatencyHlsProxy;

struct CommandContext;
class Channel;

/// Where a stream for the player comes from
enum class StreamPlatform { Twitch, Kick, YouTube, TikTok, Bilibili };

/// A window that plays a Twitch, Kick, YouTube or TikTok stream with libmpv
/// (libmpv-2.dll next to Terrino.exe), with a latency reducer that speeds
/// playback up slightly while it's behind.
class StreamPlayerWindow : public BaseWidget
{
public:
    /// Opens (or brings forward) the player for a Twitch channel
    static void showFor(const QString &login);
    /// Opens the player for any platform. `source` is what the platform's
    /// chat uses: a login, slug, YouTube handle or video, or TikTok
    /// handle.
    static void showFor(StreamPlatform platform, const QString &source);
    /// The player for a chat, or false if it can't play that kind of chat
    static bool showForChannel(const Channel &channel);
    /// A player inside another window (a Mod View panel), or
    /// nullptr if that kind of chat can't be played
    static StreamPlayerWindow *createEmbedded(const Channel &channel,
                                              QWidget *parent);

    ~StreamPlayerWindow() override;

    /// Stops the stream (its panel was closed) or starts it again
    void setActive(bool active);

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct Variant {
        QString name;  // like "1080p60 (source)" or "audio_only"
        QString group;
        QString url;
        /// Played through yt-dlp with this format when set
        QString ytdlFormat;
    };

    StreamPlayerWindow(StreamPlatform platform, QString login,
                       QWidget *embedParent = nullptr);
    bool embedded_ = false;
    bool active_ = true;

    /// Uses the same zoom as the main window
    void updateScale();
    void createPlayer();
    void destroyPlayer();
    void startStream();
    void loadPlaylist(const QString &token, const QString &signature);
    void resolveKick();
    void resolveYouTube();
    /// Falls back to yt-dlp (if it's installed) for a YouTube video
    void playYouTubeWithYtdlp(const QString &videoID, const QString &why);
    void resolveTikTok();
    void resolveBilibili();
    /// Reads a master playlist's qualities (or plays it as-is if it's not one)
    void loadVariants(const QUrl &url);
    void setVariants(QVector<Variant> variants);
    void setHeaders(const QString &headers);
    void playVariant(int index);
    void retryLater(const QString &status);
    void tick();
    void handleEvents();
    void reduceLatency(double buffered, std::optional<double> delay,
                       bool hold = false);
    /// Seconds behind live, when the playlist has time stamps
    std::optional<double> currentDelay(double buffered) const;
    void setStatus(const QString &text);
    void showStatus();
    void checkCaptions();
    void applyCaptions();
    void setChatVisible(bool visible);
    std::shared_ptr<Channel> chatChannel();
    /// Starts or stops waiting for this channel to raid someone
    void watchRaids();
    /// Plays the channel that was raided instead, video and chat
    void followRaid(const QString &login, const QString &displayName);
    void applyAlwaysOnTop();
    void command(const QStringList &args);
    /// Saves the current frame to Pictures/Terrino and
    /// copies it to the clipboard
    void takeScreenshot();
    /// Starts or stops saving the stream to Videos/Terrino
    void toggleRecording();
    /// Starts the next file of the recording. A file holds one connection to
    /// the stream, so changing the quality or reconnecting starts another.
    void startRecordingFile();
    /// Stops recording and says why, if it wasn't asked for
    void stopRecording(const QString &why = {});
    /// The player finished a file of the recording
    void recordingFileDone(int error);
    /// Shows the time, and stops when the disk is full or the stream is gone
    void checkRecording();
    void showRecordingState();
    void showRecordingResult();
    /// A new file in this folder, like "channel 2026-12-13 12-30-05.mkv", or
    /// an empty string if the folder can't be made
    QString newMediaPath(QStandardPaths::StandardLocation location,
                         const QString &extension) const;
    /// Shows a message for a few seconds
    void showNotice(const QString &text, int milliseconds);
    void setFlag(const char *name, bool value);
    void setDouble(const char *name, double value);
    double getDouble(const char *name, double fallback) const;
    bool getFlag(const char *name) const;
    /// Moves the playback speed toward this, a little at a time
    void applySpeed(double target);

    StreamPlatform platform_ = StreamPlatform::Twitch;
    QString login_;
    QString key_;
    /// Keeps a chat open while playing from it (YouTube and TikTok need it to
    /// know what's live)
    std::shared_ptr<Channel> source_;
    void *mpv_ = nullptr;
    QVector<Variant> variants_;
    int currentVariant_ = -1;
    int generation_ = 0;

    // Recording
    bool recording_ = false;
    /// Whether the current stream has loaded, so it can be recorded
    bool streamLoaded_ = false;
    /// The file being written. Empty while there's none.
    QString recordingPath_;
    /// The last file of this recording that has something in it
    QString recordedPath_;
    int recordedFiles_ = 0;
    QString recordingStopReason_;
    /// Tells the player's answers about each file apart
    std::uint64_t recordingID_ = 0;
    QElapsedTimer recordingTime_;
    /// Runs while the stream is gone
    QElapsedTimer recordingGap_;
    int recordingCheckTicks_ = 0;

    // Latency reducer state
    bool catchingUp_ = false;
    double currentSpeed_ = 1.0;
    QElapsedTimer lastJump_;
    /// Set when playback resumes after stopping to load
    QElapsedTimer stallRecovery_;
    bool wasStalled_ = false;
    /// Playing slightly slower to build the buffer back up
    bool rebuilding_ = false;
    /// Low-latency playlist rewriter (Twitch and Kick)
    LowLatencyHlsProxy *proxy_ = nullptr;
    bool usingProxy_ = false;
    // Ad breaks
    double lastGoodDelay_ = 2.0;
    bool wasInAd_ = false;
    bool adStatusShown_ = false;

    QTimer ticker_;
    QTimer retry_;

    QWidget *video_{};
    QLabel *status_{};
    QLabel *stats_{};
    QPushButton *pause_{};
    QPushButton *mute_{};
    QSlider *volume_{};
    QLabel *volumeLabel_{};
    QComboBox *quality_{};
    QPushButton *live_{};
    QCheckBox *onTop_{};
    QPushButton *fullscreen_{};
    QPushButton *captions_{};
    QPushButton *chat_{};
    QPushButton *screenshot_{};
    QPushButton *record_{};
    QSplitter *splitter_{};
    /// A full split (header, input, usercards), like one in a tab
    QPointer<QWidget> chatView_;
    std::shared_ptr<Channel> chatChannel_;

    // Following raids
    pajlada::Signals::SignalHolder settingConnections_;
    pajlada::Signals::SignalHolder raidConnections_;
    /// Shown with the status for a while after following a raid, so loading
    /// the next stream doesn't hide it
    QString raidNotice_;
    QTimer raidNoticeTimer_;
    QString statusText_;
    /// Leave the next stream paused when it loads
    bool keepPaused_ = false;
    int captionTrack_ = -1;
    int captionCheckTicks_ = 0;
};

namespace commands {

/// /player [channel]: opens the stream player
QString openStreamPlayer(const CommandContext &ctx);

}  // namespace commands

}  // namespace chatterino
