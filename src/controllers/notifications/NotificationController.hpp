// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common/ChatterinoSetting.hpp"
#include "common/SignalVector.hpp"
#include "controllers/notifications/LiveChannel.hpp"
#include "util/QCompareTransparent.hpp"

#include <QTimer>
#include <QUrl>

namespace chatterino {

class Settings;
class Paths;
struct HelixStream;

class NotificationModel;

enum class Platform : uint8_t {
    Twitch,
    YouTube,
    Kick,
    Bilibili,
};

class NotificationController final
{
public:
    NotificationController();

    void initialize();

    /// The channels in a platform's table
    SignalVector<LiveChannel> &channels(Platform p);

    /// Turns a typed name or pasted link into the name a platform's table
    /// uses. Empty if it isn't one.
    static QString normalizeName(const QString &input, Platform p);

    bool isChannelNotified(const QString &channelName, Platform p,
                           const QString &resolvedChannelId = {}) const;
    void updateChannelNotification(const QString &channelName, Platform p,
                                   const QString &resolvedChannelId = {});
    void addChannelNotification(const QString &channelName, Platform p,
                                const QString &resolvedChannelId = {});
    void removeChannelNotification(const QString &channelName, Platform p,
                                   const QString &resolvedChannelId = {});

    struct NotificationPayload {
        QString channelId;
        QString streamId;
        QString channelName;
        QString displayName;
        QString title;
        bool isInitialUpdate = false;
        Platform platform = Platform::Twitch;
        QUrl url;
        QString resolvedChannelId;
        bool isDuplicateBroadcast = false;
    };

    void notifyChannelLive(const NotificationPayload &payload);

    void notifyTwitchChannelOffline(const QString &id) const;

    void playSound() const;

    NotificationModel *createModel(QObject *parent, Platform p);

private:
    void loadChannels(Platform p);
    void saveChannels(Platform p);
    int findChannel(const QString &channelName, Platform p,
                    const QString &resolvedChannelId) const;

    void fetchFakeChannels();
    void removeFakeChannel(const QString &channelName);
    void updateFakeChannel(const QString &channelName,
                           const std::optional<HelixStream> &stream);

    struct FakeChannel {
        QString id;
        bool isLive = false;
    };

    std::map<QString, FakeChannel, QCompareCaseInsensitive> fakeChannels_;

    /// Maps channel IDs to their most recently notified stream IDs
    std::map<QString, QString> lastNotifiedStreamIds_;

    QTimer liveStatusTimer_;

    std::map<Platform, SignalVector<LiveChannel>> channelMap;

    /// The tables. Which channels to notify for is also kept in the two older
    /// lists below, which Chatterino and Moltorino read from the same file.
    std::map<Platform, ChatterinoSetting<std::vector<LiveChannel>>>
        channelSettings_;
    /// Whether the older "open tabs when channels go live" list was moved into
    /// the Twitch table
    ChatterinoSetting<bool> movedAutoOpen_ = {
        "/terrino/liveChannels/movedAutoOpen", false};

    ChatterinoSetting<std::vector<QString>> twitchSetting_ = {
        "/notifications/twitch"};
    ChatterinoSetting<std::vector<QString>> youtubeSetting_ = {
        "/moltorino/notifications/youtube"};
};

}
