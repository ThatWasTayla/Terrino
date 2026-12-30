// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "controllers/notifications/NotificationController.hpp"

#include "Application.hpp"
#include "common/QLogging.hpp"
#include "controllers/notifications/NotificationModel.hpp"
#include "controllers/sound/ISoundController.hpp"
#include "messages/Message.hpp"
#include "messages/MessageBuilder.hpp"
#include "messages/MessageElement.hpp"
#include "providers/bilibili/BilibiliChannel.hpp"
#include "providers/twitch/api/Helix.hpp"
#include "providers/twitch/TwitchIrcServer.hpp"
#include "providers/youtube/YouTubeApi.hpp"
#include "singletons/Settings.hpp"
#include "singletons/StreamerMode.hpp"
#include "singletons/Toasts.hpp"
#include "singletons/WindowManager.hpp"
#include "util/Helpers.hpp"

#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <array>
#include <ranges>

namespace ranges = std::ranges;

namespace chatterino {

namespace {

constexpr std::array ALL_PLATFORMS{Platform::Twitch, Platform::YouTube,
                                   Platform::Kick, Platform::Bilibili};

const char *settingPath(Platform p)
{
    switch (p)
    {
        case Platform::Twitch:
            return "/terrino/liveChannels/twitch";
        case Platform::YouTube:
            return "/terrino/liveChannels/youtube";
        case Platform::Kick:
            return "/terrino/liveChannels/kick";
        case Platform::Bilibili:
            return "/terrino/liveChannels/bilibili";
    }
    return "";
}

MessagePlatform messagePlatform(Platform p)
{
    switch (p)
    {
        case Platform::YouTube:
            return MessagePlatform::YouTube;
        case Platform::Kick:
            return MessagePlatform::Kick;
        case Platform::Bilibili:
            return MessagePlatform::Bilibili;
        case Platform::Twitch:
            break;
    }
    return MessagePlatform::AnyOrTwitch;
}

}  // namespace

NotificationController::NotificationController()
{
    for (const auto p : ALL_PLATFORMS)
    {
        this->channelSettings_.try_emplace(p, settingPath(p));
        this->loadChannels(p);
        std::ignore =
            this->channelMap[p].delayedItemsChanged.connect([this, p] {
                this->saveChannels(p);
            });
    }

    QObject::connect(&this->liveStatusTimer_, &QTimer::timeout, [this] {
        this->fetchFakeChannels();
    });
    this->liveStatusTimer_.start(60 * 1000);
}

void NotificationController::initialize()
{
    this->fetchFakeChannels();
}

SignalVector<LiveChannel> &NotificationController::channels(Platform p)
{
    return this->channelMap[p];
}

void NotificationController::loadChannels(Platform p)
{
    auto rows = this->channelSettings_.at(p).getValue();
    const auto find = [&rows](const QString &name) {
        return ranges::find_if(rows, [&name](const auto &row) {
            return row.name.compare(name, Qt::CaseInsensitive) == 0;
        });
    };

    // The older lists decide who to notify for, so changes made to them by
    // another app aren't lost
    if (p == Platform::Twitch || p == Platform::YouTube)
    {
        for (auto &row : rows)
        {
            row.notify = false;
        }
        const auto names = p == Platform::Twitch
                               ? this->twitchSetting_.getValue()
                               : this->youtubeSetting_.getValue();
        for (const auto &saved : names)
        {
            const auto name = p == Platform::YouTube
                                  ? YouTubeApi::normalizeSource(saved)
                                  : saved;
            if (auto it = find(name); it != rows.end())
            {
                it->notify = true;
            }
            else
            {
                rows.push_back({.name = name});
            }
        }
    }

    const bool moveAutoOpen =
        p == Platform::Twitch && !this->movedAutoOpen_.getValue();
    if (moveAutoOpen)
    {
        const auto closing = getSettings()->autoCloseChannels.getValue();
        for (const auto &saved : getSettings()->autoOpenChannels.getValue())
        {
            const auto name = saved.trimmed();
            if (name.isEmpty())
            {
                continue;
            }
            auto it = find(name);
            if (it == rows.end())
            {
                it = rows.insert(rows.end(), {.name = name, .notify = false});
            }
            it->openTab = true;
            it->switchToTab = getSettings()->autoOpenSwitchToTab;
            it->openInBrowser = getSettings()->autoOpenInBrowser;
            it->closeTab = closing.contains(name, Qt::CaseInsensitive);
        }
    }

    for (const auto &row : rows)
    {
        this->channelMap[p].append(row);
    }

    if (moveAutoOpen)
    {
        this->saveChannels(p);
        this->movedAutoOpen_ = true;
    }
}

void NotificationController::saveChannels(Platform p)
{
    const auto &rows = this->channelMap[p].raw();
    this->channelSettings_.at(p).setValue(rows);

    if (p != Platform::Twitch && p != Platform::YouTube)
    {
        return;
    }
    std::vector<QString> names;
    for (const auto &row : rows)
    {
        if (row.notify)
        {
            names.push_back(row.name);
        }
    }
    (p == Platform::Twitch ? this->twitchSetting_ : this->youtubeSetting_)
        .setValue(names);
}

QString NotificationController::normalizeName(const QString &input, Platform p)
{
    auto name = input.trimmed();
    switch (p)
    {
        case Platform::Twitch: {
            static const QRegularExpression link(
                QStringLiteral("^(https?://)?((www|m)\\.)?twitch\\.tv/"),
                QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression valid(
                QStringLiteral("^[a-zA-Z0-9_]{1,25}$"));
            name.remove(link);
            name.remove(u'@');
            name = name.section(u'/', 0, 0).section(u'?', 0, 0);
            return valid.match(name).hasMatch() ? name : QString{};
        }
        case Platform::Kick: {
            static const QRegularExpression link(
                QStringLiteral("^(https?://)?(www\\.)?kick\\.com/"),
                QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression valid(
                QStringLiteral("^[a-z0-9_-]{1,50}$"));
            name.remove(link);
            name.remove(u'@');
            name = name.section(u'/', 0, 0).section(u'?', 0, 0).toLower();
            return valid.match(name).hasMatch() ? name : QString{};
        }
        case Platform::YouTube:
            if (name.isEmpty() || !YouTubeApi::isValidSource(name))
            {
                return {};
            }
            return YouTubeApi::normalizeSource(name);
        case Platform::Bilibili:
            return BilibiliChannel::normalizeRoom(name);
    }
    return {};
}

void NotificationController::updateChannelNotification(
    const QString &channelName, Platform p, const QString &resolvedChannelId)
{
    if (this->isChannelNotified(channelName, p, resolvedChannelId))
    {
        this->removeChannelNotification(channelName, p, resolvedChannelId);
    }
    else
    {
        this->addChannelNotification(channelName, p, resolvedChannelId);
    }
}

int NotificationController::findChannel(const QString &channelName, Platform p,
                                        const QString &resolvedChannelId) const
{
    const auto normalized = p == Platform::YouTube
                                ? YouTubeApi::normalizeSource(channelName)
                                : channelName;
    const auto canonical = resolvedChannelId.isEmpty()
                               ? QString{}
                               : QStringLiteral("channel:") + resolvedChannelId;
    const auto &rows = this->channelMap.at(p).raw();
    const auto it = ranges::find_if(rows, [&](const auto &row) {
        return p == Platform::YouTube
                   ? row.name == normalized ||
                         (!canonical.isEmpty() && row.name == canonical)
                   : row.name.compare(channelName, Qt::CaseInsensitive) == 0;
    });
    return it == rows.end() ? -1 : static_cast<int>(it - rows.begin());
}

bool NotificationController::isChannelNotified(
    const QString &channelName, Platform p,
    const QString &resolvedChannelId) const
{
    const auto index = this->findChannel(channelName, p, resolvedChannelId);
    return index >= 0 && this->channelMap.at(p).raw()[index].notify;
}

void NotificationController::addChannelNotification(
    const QString &channelName, Platform p, const QString &resolvedChannelId)
{
    auto &rows = this->channelMap[p];
    const auto index = this->findChannel(channelName, p, resolvedChannelId);
    if (index >= 0)
    {
        auto row = rows.raw()[index];
        if (!row.notify)
        {
            row.notify = true;
            rows.removeAt(index);
            rows.insert(row, index);
        }
        return;
    }

    auto name = channelName;
    if (p == Platform::YouTube)
    {
        name = resolvedChannelId.isEmpty()
                   ? YouTubeApi::normalizeSource(channelName)
                   : QStringLiteral("channel:") + resolvedChannelId;
    }
    rows.append({.name = name});
}

void NotificationController::removeChannelNotification(
    const QString &channelName, Platform p, const QString &resolvedChannelId)
{
    auto &rows = this->channelMap[p];
    const auto index = this->findChannel(channelName, p, resolvedChannelId);
    if (index < 0 || !rows.raw()[index].notify)
    {
        return;
    }
    auto row = rows.raw()[index];
    row.notify = false;
    rows.removeAt(index);
    // Keep it in the table if it's there for more than notifications
    if (row.openTab || row.openInBrowser || row.closeTab)
    {
        rows.insert(row, index);
    }
}

void NotificationController::playSound() const
{
    QUrl highlightSoundUrl =
        getSettings()->notificationCustomSound
            ? QUrl::fromLocalFile(
                  getSettings()->notificationPathSound.getValue())
            : QUrl("qrc:/sounds/ping2.wav");

    getApp()->getSound()->play(highlightSoundUrl);
}

NotificationModel *NotificationController::createModel(QObject *parent,
                                                       Platform p)
{
    auto *model = new NotificationModel(parent, p);
    model->initialize(&this->channelMap[p]);
    return model;
}

void NotificationController::notifyChannelLive(
    const NotificationPayload &payload)
{
    const bool showNotification =
        !payload.isDuplicateBroadcast &&
        !(getSettings()->suppressInitialLiveNotification &&
          payload.isInitialUpdate) &&
        !(getApp()->getStreamerMode()->isEnabled() &&
          getSettings()->streamerModeSuppressLiveNotifications);
    const bool notifyChannel =
        showNotification &&
        this->isChannelNotified(payload.channelName, payload.platform,
                                payload.resolvedChannelId);

    if (payload.platform == Platform::Twitch && !payload.channelId.isEmpty() &&
        !payload.streamId.isEmpty())
    {
        auto [streamIt, inserted] = this->lastNotifiedStreamIds_.try_emplace(
            payload.channelId, payload.streamId);
        if (!inserted && streamIt->second == payload.streamId)
        {
            return;
        }
        if (!inserted)
        {
            this->notifyTwitchChannelOffline(payload.channelId);
            streamIt->second = payload.streamId;
        }
    }
    else if (payload.platform == Platform::YouTube &&
             !payload.streamId.isEmpty())
    {
        // Both an open YouTube tab and the check in AutoOpenTabs can report a
        // stream, under different names. The first one that's in the table
        // notifies.
        const auto seen = QStringLiteral(":youtube:") + payload.streamId +
                          (notifyChannel ? u":notified" : u":seen");
        if (!this->lastNotifiedStreamIds_.try_emplace(seen, payload.streamId)
                 .second)
        {
            return;
        }
    }

    bool playedSound = false;

    if (notifyChannel)
    {
        if (Toasts::isEnabled())
        {
            getApp()->getToasts()->sendChannelNotification(
                payload.channelName, payload.title, payload.url,
                payload.displayName);
        }
        if (getSettings()->notificationPlaySound)
        {
            this->playSound();
            playedSound = true;
        }
        if (getSettings()->notificationFlashTaskbar)
        {
            getApp()->getWindows()->sendAlert();
        }
    }

    auto liveChannel = getApp()->getTwitch()->getLiveChannel();
    if (payload.platform != Platform::Twitch)
    {
        MessageBuilder builder;
        builder.emplace<TimestampElement>();
        builder->messageText =
            getSettings()->showTitleInLiveMessage
                ? QString("%1 is live: %2")
                      .arg(payload.displayName, payload.title)
                : QString("%1 is live!").arg(payload.displayName);
        builder->searchText = builder->messageText;
        builder
            .emplace<TextElement>(builder->messageText,
                                  MessageElementFlag::Text, MessageColor::Text)
            ->setLink({Link::Url, payload.url.toString()});
        builder->id = payload.channelId;
        builder->channelName = payload.channelName;
        builder->platform = messagePlatform(payload.platform);
        builder->flags.set(MessageFlag::DoNotLog);
        liveChannel->addMessage(builder.release(), MessageContext::Original);
    }
    else
    {
        liveChannel->addMessage(MessageBuilder::makeLiveMessage(
                                    {
                                        .id = payload.channelId,
                                        .login = payload.channelName,
                                        .displayName = payload.displayName,
                                    },
                                    payload.title),
                                MessageContext::Original);
    }

    if (showNotification && !playedSound &&
        getSettings()->notificationOnAnyChannel)
    {
        this->playSound();
    }
}

void NotificationController::notifyTwitchChannelOffline(const QString &id) const
{

    auto snapshot =
        getApp()->getTwitch()->getLiveChannel()->getMessageSnapshot(200);
    for (const auto &s : snapshot | std::views::reverse)
    {
        if (s->id == id)
        {
            s->flags.set(MessageFlag::Disabled);
            break;
        }
    }
}

void NotificationController::fetchFakeChannels()
{
    qCDebug(chatterinoNotification) << "fetching fake channels";

    QStringList channels;
    for (const auto &row : this->channelMap[Platform::Twitch].raw())
    {
        const auto &name = row.name;
        if (!row.notify)
        {
            this->fakeChannels_.erase(name);
            continue;
        }
        auto chan = getApp()->getTwitch()->getChannelOrEmpty(name);
        if (chan->isEmpty())
        {
            channels.push_back(name);
        }
        else
        {
            this->fakeChannels_.erase(name);
        }
    }

    for (const auto &batch : splitListIntoBatches(channels))
    {
        getHelix()->fetchStreams(
            {}, batch,
            [batch, this](const auto &streams) {
                std::map<QString, std::optional<HelixStream>,
                         QCompareCaseInsensitive>
                    liveStreams;
                for (const auto &stream : streams)
                {
                    liveStreams.emplace(stream.userLogin, stream);
                }

                for (const auto &name : batch)
                {
                    auto it = liveStreams.find(name);
                    if (it == liveStreams.end())
                    {
                        this->updateFakeChannel(name, std::nullopt);
                    }
                    else
                    {
                        this->updateFakeChannel(name, it->second);
                    }
                }
            },
            [batch]() {

                qCWarning(chatterinoNotification)
                    << "Failed to fetch live status for " << batch;
            },
            []() {

            });
    }
}
void NotificationController::updateFakeChannel(
    const QString &channelName, const std::optional<HelixStream> &stream)
{
    bool live = stream.has_value();
    qCDebug(chatterinoNotification).nospace().noquote()
        << "[FakeTwitchChannel " << channelName
        << "] New live status: " << stream.has_value();

    auto channelIt = this->fakeChannels_.find(channelName);
    bool isInitialUpdate = false;
    if (channelIt == this->fakeChannels_.end())
    {
        channelIt = this->fakeChannels_
                        .emplace(channelName,
                                 FakeChannel{
                                     .id = {},
                                     .isLive = live,
                                 })
                        .first;
        isInitialUpdate = true;
    }
    if (channelIt->second.isLive == live && !isInitialUpdate)
    {
        return;
    }

    if (live && channelIt->second.id.isNull())
    {
        channelIt->second.id = stream->userId;
    }

    channelIt->second.isLive = live;

    if (!live)
    {

        this->notifyTwitchChannelOffline(channelIt->second.id);
        return;
    }

    this->notifyChannelLive({
        .channelId = stream->userId,
        .streamId = stream->id,
        .channelName = channelName,
        .displayName = stream->userName,
        .title = stream->title,
        .isInitialUpdate = isInitialUpdate,
    });
}

}
