// SPDX-FileCopyrightText: 2026 Terrino contributors
//
// SPDX-License-Identifier: MIT

#include "controllers/highlights/NewAccountHighlight.hpp"

#include "Application.hpp"
#include "controllers/highlights/HighlightController.hpp"
#include "messages/Message.hpp"
#include "messages/MessageBuilder.hpp"
#include "providers/colors/ColorProvider.hpp"
#include "providers/twitch/AccountAgeCache.hpp"
#include "providers/twitch/TwitchChannel.hpp"
#include "providers/twitch/TwitchIrcServer.hpp"
#include "singletons/Settings.hpp"
#include "singletons/StreamerMode.hpp"

#include <chrono>
#include <deque>
#include <tuple>
#include <utility>

namespace chatterino {

namespace {

using Clock = std::chrono::steady_clock;

constexpr size_t MAX_WAITING = 500;
constexpr auto MAX_WAIT = std::chrono::seconds(60);

/// A message whose author's account age isn't known yet. Kept by ID, because
/// messages can be replaced by a changed copy in the meantime.
struct Waiting {
    std::weak_ptr<Channel> channel;
    QString messageID;
    Clock::time_point since;
};

std::deque<Waiting> &waitingMessages()
{
    static std::deque<Waiting> items;
    return items;
}

void alertNow(Channel &channel, const MessagePtr &message)
{
    const auto *settings = getSettings();
    // Don't bring back on stream what streamer mode hides from the chat
    if (message->flags.has(MessageFlag::RestrictedMessage) &&
        getApp()->getStreamerMode()->shouldHideRestrictedUsers())
    {
        return;
    }

    if (settings->showNewAccountInMentions)
    {
        // Other highlights may have put it there already
        const auto mentions = getApp()->getTwitch()->getMentionsChannel();
        if (!mentions->findMessageByID(message->id))
        {
            mentions->addMessage(message, MessageContext::Repost);
        }
    }

    if (message->flags.has(MessageFlag::Similar) &&
        (settings->hideSimilar || !settings->shownSimilarTriggerHighlights))
    {
        return;
    }
    MessageBuilder::triggerHighlights(
        &channel, message,
        HighlightAlert{
            .customSound =
                QUrl(settings->newAccountHighlightSoundUrl.getValue()),
            .playSound = settings->enableNewAccountHighlightSound,
            .windowAlert = settings->enableNewAccountHighlightTaskbar,
            .isPing = settings->pingNewAccountHighlight,
            .pingColor = *ColorProvider::instance().color(
                ColorType::NewAccountHighlight),
        });
}

void checkWaitingMessages()
{
    const auto now = Clock::now();
    std::deque<Waiting> remaining;
    for (auto &item : std::exchange(waitingMessages(), {}))
    {
        const auto channel = item.channel.lock();
        if (!channel || now - item.since > MAX_WAIT)
        {
            continue;
        }
        const auto message = channel->findMessageByID(item.messageID);
        if (!message || message->flags.has(MessageFlag::Disabled))
        {
            continue;  // gone or moderated in the meantime
        }
        if (message->isFromNewAccount())
        {
            if (getSettings()->enableNewAccountHighlight)
            {
                alertNow(*channel, message);
            }
        }
        else if (!AccountAgeCache::instance().isKnown(message->userID))
        {
            remaining.push_back(std::move(item));
        }
    }
    auto &waiting = waitingMessages();
    waiting.insert(waiting.begin(), remaining.begin(), remaining.end());
}

}  // namespace

void alertForNewAccount(TwitchChannel &channel, const MessagePtr &message)
{
    if (!message->checkAccountAge ||
        !getSettings()->enableNewAccountHighlight ||
        message->flags.hasAny({
            MessageFlag::RecentMessage,
            MessageFlag::DoNotTriggerNotification,
        }) ||
        HighlightController::isOwnMessage(message->platform, message->loginName,
                                          message->userID) ||
        getSettings()->isBlacklistedUser(message->loginName))
    {
        return;
    }

    if (AccountAgeCache::instance().isKnown(message->userID))
    {
        if (message->isFromNewAccount())
        {
            alertNow(channel, message);
        }
        return;
    }

    static bool connected = false;
    if (!connected)
    {
        connected = true;
        // Lives as long as the app
        std::ignore = AccountAgeCache::instance().updated.connect([] {
            checkWaitingMessages();
        });
    }
    auto &waiting = waitingMessages();
    waiting.push_back({channel.weak_from_this(), message->id, Clock::now()});
    if (waiting.size() > MAX_WAITING)
    {
        waiting.pop_front();
    }
}

}  // namespace chatterino
