// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#include "controllers/highlights/FilterHighlights.hpp"

#include "Application.hpp"
#include "common/Channel.hpp"
#include "controllers/filters/FilterRecord.hpp"
#include "controllers/filters/lang/Filter.hpp"
#include "controllers/highlights/HighlightChannelScope.hpp"
#include "controllers/highlights/HighlightController.hpp"
#include "controllers/highlights/HighlightPhrase.hpp"
#include "messages/Message.hpp"
#include "providers/twitch/AccountAgeCache.hpp"
#include "providers/twitch/LiveUserCache.hpp"
#include "providers/twitch/TwitchIrcServer.hpp"
#include "singletons/Settings.hpp"
#include "singletons/WindowManager.hpp"

#include <chrono>
#include <deque>
#include <utility>
#include <vector>

namespace chatterino {

namespace {

using Clock = std::chrono::steady_clock;

constexpr size_t MAX_WAITING = 500;
constexpr auto MAX_WAIT = std::chrono::seconds(60);

struct Compiled {
    HighlightPhrase phrase;
    FilterRecordPtr filter;
    bool usesAccountAge = false;
    bool usesLive = false;
};

/// A message whose author's account age isn't known yet
struct Waiting {
    std::weak_ptr<Channel> channel;
    std::weak_ptr<const Message> message;
    Clock::time_point since;
};

std::deque<Waiting> &waitingMessages()
{
    static std::deque<Waiting> items;
    return items;
}

void checkWaitingMessages();

const std::vector<Compiled> &compiledFilters()
{
    static std::vector<Compiled> items;
    static bool dirty = true;
    static bool connected = false;
    if (!connected)
    {
        connected = true;
        // Lives as long as the app; settings outlive every channel
        std::ignore =
            getSettings()->highlightedFilters.delayedItemsChanged.connect([] {
                dirty = true;
            });
        std::ignore = AccountAgeCache::instance().updated.connect([] {
            checkWaitingMessages();
        });
        std::ignore = LiveUserCache::instance().updated.connect([] {
            checkWaitingMessages();
        });
    }
    if (dirty)
    {
        dirty = false;
        items.clear();
        for (const auto &phrase : *getSettings()->highlightedFilters.readOnly())
        {
            const auto &text = phrase.getPattern();
            auto filter = std::make_shared<FilterRecord>(
                QStringLiteral("highlight"), text);
            if (filter->valid())
            {
                items.push_back({
                    .phrase = phrase,
                    .filter = std::move(filter),
                    .usesAccountAge = text.contains(u"author.account_age") ||
                                      text.contains(u"author.new_account"),
                    .usesLive = text.contains(u"author.live"),
                });
            }
        }
    }
    return items;
}

/// Whether something about the sender is still being looked up
bool needsLookup(const Message &message, bool accountAge, bool live)
{
    return (accountAge &&
            AccountAgeCache::instance().ageDays(message.userID) < 0) ||
           (live && !LiveUserCache::instance().isKnown(message.loginName));
}

bool needsLookup(const Message &message)
{
    bool accountAge = false;
    bool live = false;
    for (const auto &item : compiledFilters())
    {
        accountAge |= item.usesAccountAge;
        live |= item.usesLive;
    }
    return needsLookup(message, accountAge, live);
}

/// Only real chats, not /mentions, /whispers, the AutoMod queue and so on
bool isChat(const Channel &channel)
{
    switch (channel.getType())
    {
        case Channel::Type::Twitch:
        case Channel::Type::Kick:
        case Channel::Type::YouTube:
        case Channel::Type::TikTok:
        case Channel::Type::Bilibili:
        case Channel::Type::X:
            return true;
        default:
            return false;
    }
}

std::optional<FilterHighlightResult> matchFilters(Channel *channel,
                                                  const MessagePtr &message,
                                                  bool mayWait)
{
    const auto &items = compiledFilters();
    if (items.empty() || !isChat(*channel) ||
        message->flags.hasAny({
            MessageFlag::Highlighted,
            MessageFlag::System,
            MessageFlag::Timeout,
            MessageFlag::Whisper,
        }))
    {
        return std::nullopt;
    }
    if (HighlightController::isOwnMessage(message->platform, message->loginName,
                                          message->userID) ||
        getSettings()->isBlacklistedUser(message->loginName))
    {
        return std::nullopt;
    }

    const auto channelName = normalizeHighlightChannelName(channel->getName());
    bool needsAccountAge = false;
    bool needsLive = false;
    for (const auto &item : items)
    {
        if (!item.phrase.getChannelScope().appliesToNormalized(
                message->platform, channelName))
        {
            continue;
        }
        if (!item.filter->filter(filters::RunContext(*message, channel)))
        {
            needsAccountAge |= item.usesAccountAge;
            needsLive |= item.usesLive;
            continue;
        }

        // The message is only shown on the GUI thread, where this runs too
        auto &mutableMessage = const_cast<Message &>(*message);
        mutableMessage.flags.set(MessageFlag::Highlighted);
        mutableMessage.highlightColor = item.phrase.getColor();

        FilterHighlightResult result;
        if (message->flags.hasAny({
                MessageFlag::DoNotTriggerNotification,
                MessageFlag::RecentMessage,
            }))
        {
            return result;
        }
        // Added to /mentions by triggerFilterHighlight, so the flag isn't set
        // here: some chats repost flagged messages themselves
        result.showInMentions = item.phrase.showInMentions();
        if (message->flags.has(MessageFlag::Similar) &&
            (getSettings()->hideSimilar ||
             !getSettings()->shownSimilarTriggerHighlights))
        {
            return result;
        }
        result.alert.windowAlert = item.phrase.hasAlert();
        result.alert.playSound = item.phrase.hasSound();
        if (item.phrase.hasCustomSound())
        {
            result.alert.customSound = item.phrase.getSoundUrl();
        }
        result.alert.isPing = item.phrase.showPingPopup(false);
        if (const auto color = item.phrase.getColor())
        {
            result.alert.pingColor = *color;
        }
        return result;
    }

    if (mayWait && needsLookup(*message, needsAccountAge, needsLive) &&
        message->platform == MessagePlatform::AnyOrTwitch &&
        !message->flags.has(MessageFlag::RecentMessage))
    {
        auto &waiting = waitingMessages();
        waiting.push_back({channel->weak_from_this(), message, Clock::now()});
        if (waiting.size() > MAX_WAITING)
        {
            waiting.pop_front();
        }
    }
    return std::nullopt;
}

void checkWaitingMessages()
{
    const auto now = Clock::now();
    bool matched = false;
    std::deque<Waiting> remaining;
    for (const auto &item : std::exchange(waitingMessages(), {}))
    {
        const auto channel = item.channel.lock();
        const auto message = item.message.lock();
        if (!channel || !message || now - item.since > MAX_WAIT)
        {
            continue;
        }
        if (message->flags.has(MessageFlag::Disabled))
        {
            continue;  // moderated in the meantime
        }
        if (const auto result = matchFilters(channel.get(), message, false))
        {
            matched = true;
            triggerFilterHighlight(channel.get(), message, *result);
        }
        else if (needsLookup(*message))
        {
            remaining.push_back(item);
        }
    }
    auto &waiting = waitingMessages();
    waiting.insert(waiting.begin(), remaining.begin(), remaining.end());

    if (matched)
    {
        if (auto *app = tryGetApp())
        {
            app->getWindows()->forceLayoutChannelViews();
        }
    }
}

}  // namespace

bool isValidHighlightFilter(const QString &text, QString *error)
{
    const auto setError = [&](const QString &message) {
        if (error != nullptr)
        {
            *error = message;
        }
    };
    const auto result = filters::Filter::fromString(text);
    if (const auto *failure = std::get_if<filters::FilterError>(&result))
    {
        setError(failure->message);
        return false;
    }
    if (std::get<filters::Filter>(result).returnType() != filters::Type::Bool)
    {
        setError("It has to be a yes or no question, for example "
                 "author.sub_length > 12 instead of author.sub_length");
        return false;
    }
    return true;
}

std::optional<FilterHighlightResult> applyFilterHighlights(
    Channel *channel, const MessagePtr &message)
{
    return matchFilters(channel, message, true);
}

void triggerFilterHighlight(Channel *channel, const MessagePtr &message,
                            const FilterHighlightResult &result)
{
    if (result.showInMentions)
    {
        if (auto *app = tryGetApp())
        {
            app->getTwitch()->getMentionsChannel()->addMessage(
                message, MessageContext::Repost);
        }
    }
    MessageBuilder::triggerHighlights(channel, message, result.alert);
}

}  // namespace chatterino
