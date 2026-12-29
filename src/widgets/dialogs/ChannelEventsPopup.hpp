// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#pragma once

#include "common/Channel.hpp"
#include "widgets/DraggablePopup.hpp"

#include <pajlada/signals/scoped-connection.hpp>
#include <pajlada/signals/signal.hpp>
#include <pajlada/signals/signalholder.hpp>
#include <QSet>
#include <QString>

#include <memory>
#include <utility>
#include <vector>

class QMenu;
class QTimer;

namespace chatterino {

class ChannelView;
class Split;
struct Message;
using MessagePtr = std::shared_ptr<const Message>;

namespace activityfeed {
class Feed;
}  // namespace activityfeed

enum class ChannelEventsKind {
    Activity,
    ModActions,
    /// The channel's stream: the split shows the player
    Stream,
};

/// A channel's activity (subs, bits, raids, follows, ...) or mod
/// actions, as Twitch-style cards that can be filtered by category. Shown in
/// the activity / mod actions windows and in splits.
class ChannelEventsChannel final : public Channel
{
public:
    static std::shared_ptr<ChannelEventsChannel> create(ChannelEventsKind kind,
                                                        ChannelPtr source);
    ChannelEventsChannel(ChannelEventsKind kind, ChannelPtr source);
    ~ChannelEventsChannel() override;

    ChannelEventsKind kind() const;
    const ChannelPtr &source() const;

    const QString &getDisplayName() const override;
    const QString &getLocalizedName() const override;

    /// The categories this channel can filter: (id, "icon  name")
    std::vector<std::pair<QString, QString>> filterOptions() const;
    bool isCategoryHidden(const QString &id) const;
    void setCategoryHidden(const QString &id, bool hidden);
    void showAllCategories();
    int hiddenCategoryCount() const;
    /// Adds "Show everything" and a check box per category to a menu
    void addFilterActions(QMenu *menu);

    /// Fires when the categories shown change (from any window or split)
    pajlada::Signals::NoArgSignal filterChanged;

private:
    void setUp();
    void setUpActivity();
    void setUpModActions();
    void pollFollowers();

    void addEvent(const MessagePtr &message, const QString &category,
                  bool inOrder = true);
    void replaceEvent(const MessagePtr &previous,
                      const MessagePtr &replacement);
    void orderEvents();
    void refilter();
    void addEmptyNotice();
    MessagePtr makeCard(const MessagePtr &message,
                        const QString &category) const;

    ChannelEventsKind kind_;
    ChannelPtr source_;
    QString title_;
    std::shared_ptr<activityfeed::Feed> feed_;

    struct Event {
        MessagePtr message;
        QString category;
        MessagePtr card;
        /// Whether it is already in the order it happened (chat and live
        /// events), or has to be placed by its time
        bool inOrder = true;
    };
    std::vector<Event> events_;
    bool emptyNoticeShown_ = false;

    QSet<QString> seenFollowers_;
    std::unique_ptr<QTimer> followTimer_;
    bool followersLoaded_ = false;
    bool followErrorShown_ = false;

    pajlada::Signals::SignalHolder signalHolder_;
    std::vector<std::unique_ptr<pajlada::Signals::ScopedConnection>>
        connections_;
};

/// Twitch-style activity and mod actions windows
class ChannelEventsPopup final : public DraggablePopup
{
public:
    using Kind = ChannelEventsKind;

    /// Opens the window, or brings it to the front if it's already open
    static void showPopup(Kind kind, const ChannelPtr &channel, Split *split);

    /// The same list as a panel for the Mod View window
    static QWidget *createPanel(Kind kind, const ChannelPtr &channel,
                                Split *split, QWidget *parent);

    /// Twitch, YouTube, Kick and TikTok channels
    static bool supportsChannel(const ChannelPtr &channel);

    /// Bans, timeouts, deletions, chat mode changes and other mod actions
    static bool isModerationMessage(const MessagePtr &message);

private:
    ChannelEventsPopup(Kind kind, ChannelPtr channel, Split *split);

    std::shared_ptr<ChannelEventsChannel> events_;
    ChannelView *view_ = nullptr;
    pajlada::Signals::SignalHolder signalHolder_;
};

}  // namespace chatterino
