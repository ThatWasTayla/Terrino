#include "singletons/AutoOpenTabs.hpp"

#include "Application.hpp"
#include "common/Channel.hpp"
#include "common/QLogging.hpp"
#include "controllers/accounts/AccountController.hpp"
#include "controllers/notifications/NotificationController.hpp"
#include "providers/bilibili/BilibiliChannel.hpp"
#include "providers/kick/KickApi.hpp"
#include "providers/kick/KickChannel.hpp"
#include "providers/kick/KickChatServer.hpp"
#include "providers/twitch/api/Helix.hpp"
#include "providers/twitch/TwitchIrcServer.hpp"
#include "providers/youtube/YouTubeApi.hpp"
#include "providers/youtube/YouTubeChannel.hpp"
#include "providers/youtube/YouTubeChatServer.hpp"
#include "singletons/WindowManager.hpp"
#include "util/Helpers.hpp"
#include "util/MultiChannel.hpp"
#include "widgets/Notebook.hpp"
#include "widgets/splits/Split.hpp"
#include "widgets/splits/SplitContainer.hpp"
#include "widgets/splits/SplitInput.hpp"
#include "widgets/Window.hpp"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace chatterino {

namespace {

constexpr int CHECK_EVERY_MS = 60 * 1000;
constexpr int FIRST_CHECK_MS = 15 * 1000;
/// Wait for a few boxes to be ticked before looking
constexpr int CHANGED_CHECK_MS = 2000;
/// A tab only closes after this many checks in a row say the channel is
/// offline, so a stream that drops for a moment doesn't lose its tab
constexpr int OFFLINE_CHECKS = 2;

constexpr std::array PLATFORMS{Platform::Twitch, Platform::YouTube,
                               Platform::Kick, Platform::Bilibili};

/// What a check found out about a channel
struct LiveInfo {
    bool live = false;
    /// The channel's ID, for Twitch and YouTube
    QString channelID;
    QString streamID;
    QString displayName;
    QString title;
    QUrl url;
    /// Other names a tab of this channel may have
    QStringList otherNames;
};

struct State {
    /// Whether any check has come back since Terrino started
    bool known = false;
    bool live = false;
    int offlineChecks = 0;
    /// A tab only opens once per stream, and not again if it's closed
    bool tabHandled = false;
    /// The stream ended, but its tab couldn't be closed yet
    bool closePending = false;
    bool checking = false;
    /// Of the current stream's message in the /live tab
    QString messageID;
};

using Key = std::pair<Platform, QString>;

std::map<Key, State> &states()
{
    static std::map<Key, State> instance;
    return instance;
}

Key keyFor(Platform platform, const QString &name)
{
    // YouTube's channel IDs are case sensitive
    return {platform, platform == Platform::YouTube ? name : name.toLower()};
}

std::optional<LiveChannel> findRow(Platform platform, const QString &name)
{
    const auto key = keyFor(platform, name);
    for (const auto &row :
         getApp()->getNotifications()->channels(platform).raw())
    {
        if (keyFor(platform, row.name) == key)
        {
            return row;
        }
    }
    return std::nullopt;
}

bool isWatched(Platform platform, const LiveChannel &row)
{
    // Twitch notifications have their own check in NotificationController
    return row.openTab || row.openInBrowser || row.closeTab ||
           (row.notify && platform != Platform::Twitch);
}

bool showsChannel(const Channel &channel, Platform platform,
                  const QStringList &names)
{
    const auto isNamed = [&names](const QString &name) {
        return names.contains(name, Qt::CaseInsensitive);
    };
    switch (platform)
    {
        case Platform::Twitch:
            return channel.getType() == Channel::Type::Twitch &&
                   isNamed(channel.getName());
        case Platform::Kick: {
            // Kick has "_" in names, but "-" in links
            const auto *kick = dynamic_cast<const KickChannel *>(&channel);
            return kick != nullptr &&
                   (isNamed(kick->getName()) || isNamed(kick->slug()));
        }
        case Platform::YouTube: {
            const auto *youtube =
                dynamic_cast<const YouTubeChannel *>(&channel);
            return youtube != nullptr &&
                   (names.contains(youtube->getName()) ||
                    (!youtube->channelID().isEmpty() &&
                     names.contains(QStringLiteral("channel:") +
                                    youtube->channelID())));
        }
        case Platform::Bilibili:
            return channel.getType() == Channel::Type::Bilibili &&
                   isNamed(channel.getName());
    }
    return false;
}

/// In any window, on its own or as part of a merged chat
bool isOpen(Platform platform, const QStringList &names)
{
    bool open = false;
    for (auto *window : getApp()->getWindows()->windows())
    {
        if (window == nullptr)
        {
            continue;
        }
        window->getNotebook().forEachSplit([&](Split *split) {
            const auto channel = split->getChannel();
            if (open || channel == nullptr)
            {
                return;
            }
            if (const auto *multi =
                    dynamic_cast<const MultiChannel *>(channel.get()))
            {
                open = std::ranges::any_of(
                    multi->channels(), [&](const auto &child) {
                        return showsChannel(*child.channel, platform, names);
                    });
                return;
            }
            open = showsChannel(*channel, platform, names);
        });
    }
    return open;
}

/// Closes tabs in the main window that only show this channel. Tabs that also
/// show other chats and the last tab are left alone.
/// Returns false if a tab stayed open because of an unsent message in it.
bool closeTabs(Platform platform, const QStringList &names)
{
    bool done = true;
    auto &notebook = getApp()->getWindows()->getMainWindow().getNotebook();
    for (int i = notebook.getPageCount() - 1; i >= 0; --i)
    {
        auto *page = dynamic_cast<SplitContainer *>(notebook.getPageAt(i));
        if (page == nullptr || notebook.getPageCount() <= 1)
        {
            continue;
        }
        const auto splits = page->getSplits();
        const bool onlyThisChannel =
            !splits.empty() && std::ranges::all_of(splits, [&](Split *split) {
                const auto channel = split->getChannel();
                return channel != nullptr &&
                       showsChannel(*channel, platform, names);
            });
        if (!onlyThisChannel)
        {
            continue;
        }
        if (std::ranges::any_of(splits, [](Split *split) {
                return !split->getInput().getInputText().trimmed().isEmpty();
            }))
        {
            done = false;
            continue;
        }
        notebook.removePage(page);
    }
    return done;
}

ChannelPtr getChannel(Platform platform, const QString &name)
{
    switch (platform)
    {
        case Platform::Twitch:
            return getApp()->getTwitch()->getOrAddChannel(name);
        case Platform::YouTube:
            return getApp()->getYouTubeChatServer()->getOrCreate(name);
        case Platform::Kick:
            return getApp()->getKickChatServer()->getOrCreate(name);
        case Platform::Bilibili:
            return BilibiliChannel::getOrCreate(name);
    }
    return Channel::getEmpty();
}

void openTab(Platform platform, const LiveChannel &row)
{
    auto &notebook = getApp()->getWindows()->getMainWindow().getNotebook();
    auto *page = notebook.addPage(row.switchToTab);
    if (page == nullptr)
    {
        return;
    }
    auto *split = page->appendNewSplit(false);
    if (split == nullptr)
    {
        return;
    }
    split->setChannel(getChannel(platform, row.name));
    if (row.switchToTab)
    {
        notebook.select(page);
    }
}

/// The ID that live messages in the /live tab are found by
QString notificationID(Platform platform, const QString &name,
                       const LiveInfo &info)
{
    switch (platform)
    {
        case Platform::Twitch:
            return info.channelID;
        case Platform::YouTube:
            // Same as in YouTubeChannel
            return QStringLiteral(":youtube:") + name;
        case Platform::Kick:
            return QStringLiteral(":kick:") + name;
        case Platform::Bilibili:
            return QStringLiteral(":bilibili:") + name;
    }
    return {};
}

void notify(Platform platform, const LiveChannel &row, const LiveInfo &info,
            bool isInitialUpdate)
{
    getApp()->getNotifications()->notifyChannelLive({
        .channelId = notificationID(platform, row.name, info),
        .streamId = info.streamID,
        .channelName = row.name,
        .displayName = info.displayName.isEmpty() ? row.name : info.displayName,
        .title = info.title,
        .isInitialUpdate = isInitialUpdate,
        .platform = platform,
        // Twitch notifications make their own link
        .url = platform == Platform::Twitch ? QUrl{} : info.url,
        .resolvedChannelId =
            platform == Platform::YouTube ? info.channelID : QString{},
    });
}

void applyCheck(Platform platform, const QString &name, const LiveInfo &info)
{
    const auto row = findRow(platform, name);
    if (!row || !isWatched(platform, *row))
    {
        return;
    }
    auto &state = states()[keyFor(platform, name)];
    const auto names = QStringList{row->name} + info.otherNames;

    if (info.live)
    {
        const bool isInitialUpdate = !state.known;
        const bool wentLive = state.known && !state.live;
        state.known = true;
        state.live = true;
        state.offlineChecks = 0;
        state.closePending = false;
        state.messageID = notificationID(platform, row->name, info);

        // Before opening the tab: the tab's channel would otherwise announce
        // itself as already live. The same stream is only announced once.
        if (row->notify && (isInitialUpdate || wentLive))
        {
            notify(platform, *row, info, isInitialUpdate);
        }
        if (!row->openTab)
        {
            state.tabHandled = false;
        }
        else if (!state.tabHandled)
        {
            state.tabHandled = true;
            if (!isOpen(platform, names))
            {
                openTab(platform, *row);
            }
        }
        // Not for channels that were live already, or every start of Terrino
        // would open the browser for each of them
        if (row->openInBrowser && wentLive)
        {
            QDesktopServices::openUrl(info.url);
        }
        return;
    }

    state.known = true;
    if (state.live)
    {
        if (++state.offlineChecks < OFFLINE_CHECKS)
        {
            return;
        }
        state.live = false;
        state.offlineChecks = 0;
        state.tabHandled = false;
        state.closePending = true;
        getApp()->getNotifications()->notifyTwitchChannelOffline(
            state.messageID);
    }
    if (state.closePending)
    {
        state.closePending = row->closeTab && !closeTabs(platform, names);
    }
}

void finishCheck(Platform platform, const QString &name,
                 const std::optional<LiveInfo> &info)
{
    if (auto it = states().find(keyFor(platform, name)); it != states().end())
    {
        it->second.checking = false;
    }
    if (info)
    {
        applyCheck(platform, name, *info);
    }
}

void checkTwitch(const QStringList &names)
{
    // Twitch looks up at most 100 channels at once
    for (const auto &batch : splitListIntoBatches(names))
    {
        getHelix()->fetchStreams(
            {}, batch,
            [batch](const std::vector<HelixStream> &streams) {
                for (const auto &name : batch)
                {
                    LiveInfo info{
                        .url = QUrl(QStringLiteral("https://www.twitch.tv/") +
                                    name),
                    };
                    const auto it =
                        std::ranges::find_if(streams, [&](const auto &stream) {
                            return stream.userLogin.compare(
                                       name, Qt::CaseInsensitive) == 0;
                        });
                    if (it != streams.end())
                    {
                        info.live = true;
                        info.channelID = it->userId;
                        info.streamID = it->id;
                        info.displayName = it->userName;
                        info.title = it->title;
                    }
                    finishCheck(Platform::Twitch, name, info);
                }
            },
            [batch] {
                // Try again next time
                for (const auto &name : batch)
                {
                    finishCheck(Platform::Twitch, name, std::nullopt);
                }
            },
            [] {});
    }
}

void checkYouTube(const QString &name)
{
    YouTubeApi::probeLiveSource(
        name, [name](const ExpectedStr<YouTubeLiveProbe> &result) {
            if (!result)
            {
                qCDebug(chatterinoNotification)
                    << "Failed to check YouTube channel" << name
                    << result.error();
                finishCheck(Platform::YouTube, name, std::nullopt);
                return;
            }
            LiveInfo info{
                .live = result->isLive,
                .channelID = result->channelID,
                .streamID = result->videoID,
                .displayName = result->displayName,
                .title = result->title,
                .url = QUrl(QStringLiteral("https://www.youtube.com/watch?v=") +
                            result->videoID),
            };
            if (!info.channelID.isEmpty())
            {
                info.otherNames.push_back(QStringLiteral("channel:") +
                                          info.channelID);
            }
            finishCheck(Platform::YouTube, name, info);
        });
}

LiveInfo kickInfo(bool live, const QString &slug, const QString &displayName,
                  const QString &title)
{
    return {
        .live = live,
        .displayName = displayName,
        .title = title,
        .url = QUrl(QStringLiteral("https://kick.com/") + slug),
        .otherNames = {slug},
    };
}

void checkKick(const QString &name)
{
    KickApi::privateChannelInfo(name, [name](const auto &result) {
        if (result && result->isLive)
        {
            finishCheck(Platform::Kick, name,
                        kickInfo(*result->isLive, result->slug,
                                 result->user.username, result->streamTitle));
            return;
        }
        if (!getApp()->getAccounts()->kick.isLoggedIn())
        {
            qCDebug(chatterinoNotification)
                << "Failed to check Kick channel" << name;
            finishCheck(Platform::Kick, name, std::nullopt);
            return;
        }
        // Kick's website sometimes refuses; its API needs a login
        auto slug = name;
        slug.replace(u'_', u'-');
        getKickApi()->getChannelByName(slug, [name](const auto &result) {
            if (!result || result->slug.isEmpty())
            {
                finishCheck(Platform::Kick, name, std::nullopt);
                return;
            }
            finishCheck(Platform::Kick, name,
                        kickInfo(result->stream.isLive, result->slug, name,
                                 result->streamTitle));
        });
    });
}

void checkBilibili(const QString &name)
{
    BilibiliChannel::fetchLiveStatus(name, [name](const auto &status) {
        if (!status)
        {
            qCDebug(chatterinoNotification)
                << "Failed to check Bilibili room" << name;
            finishCheck(Platform::Bilibili, name, std::nullopt);
            return;
        }
        LiveInfo info{
            .live = status->live,
            .displayName = status->streamerName,
            .title = status->title,
            .url = QUrl(QStringLiteral("https://live.bilibili.com/") + name),
        };
        for (const auto id : {status->roomID, status->shortID})
        {
            if (id > 0)
            {
                info.otherNames.push_back(QString::number(id));
            }
        }
        finishCheck(Platform::Bilibili, name, info);
    });
}

/// The time between two lookups, for platforms that take one per channel
int spacingMs(Platform platform)
{
    // YouTube has no small answer: each lookup loads a whole page
    return platform == Platform::YouTube ? 1000 : 250;
}

/// changedOnly: only look up channels that a change in the settings gave
/// something to do
void check(Platform platform, bool changedOnly)
{
    QStringList names;
    std::set<Key> watched;
    for (const auto &row :
         getApp()->getNotifications()->channels(platform).raw())
    {
        const auto key = keyFor(platform, row.name);
        if (!isWatched(platform, row) || !watched.insert(key).second)
        {
            continue;
        }
        auto &state = states()[key];
        if (state.checking ||
            (changedOnly && state.known &&
             !(state.live && row.openTab && !state.tabHandled)))
        {
            continue;
        }
        state.checking = true;
        names.push_back(row.name);
    }
    std::erase_if(states(), [&](const auto &entry) {
        return entry.first.first == platform && !watched.contains(entry.first);
    });

    if (platform == Platform::Twitch)
    {
        checkTwitch(names);
        return;
    }
    int delay = 0;
    for (const auto &name : names)
    {
        QTimer::singleShot(delay, qApp, [platform, name] {
            switch (platform)
            {
                case Platform::YouTube:
                    checkYouTube(name);
                    break;
                case Platform::Kick:
                    checkKick(name);
                    break;
                case Platform::Bilibili:
                    checkBilibili(name);
                    break;
                case Platform::Twitch:
                    break;
            }
        });
        delay += spacingMs(platform);
    }
}

}  // namespace

void startAutoOpenTabs()
{
    auto *timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, qApp, [round = 0]() mutable {
        ++round;
        for (const auto platform : PLATFORMS)
        {
            // YouTube every other time, see spacingMs
            if (platform != Platform::YouTube || round % 2 == 0)
            {
                check(platform, false);
            }
        }
    });
    timer->start(CHECK_EVERY_MS);
    QTimer::singleShot(FIRST_CHECK_MS, qApp, [] {
        for (const auto platform : PLATFORMS)
        {
            check(platform, false);
        }
    });

    for (const auto platform : PLATFORMS)
    {
        auto *changed = new QTimer(qApp);
        changed->setSingleShot(true);
        changed->setInterval(CHANGED_CHECK_MS);
        QObject::connect(changed, &QTimer::timeout, qApp, [platform] {
            check(platform, true);
        });
        std::ignore = getApp()
                          ->getNotifications()
                          ->channels(platform)
                          .delayedItemsChanged.connect([changed] {
                              changed->start();
                          });
    }
}

}  // namespace chatterino
