// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#pragma once

#include <pajlada/signals/signal.hpp>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

namespace chatterino {

/// Whether Twitch users are live right now, for the author.live filter and the
/// live dot on names in chat.
///
/// Answers from what it knows, and looks up users it doesn't know (or hasn't
/// checked for a few minutes) in the background. Users count as not live until
/// their first check comes back.
class LiveUserCache
{
public:
    static LiveUserCache &instance();

    /// login is the Twitch login name (any case)
    bool isLive(const QString &login);
    /// Whether the user has been checked before
    bool isKnown(const QString &login) const;

    /// Fires when checks came back that may change what's shown
    pajlada::Signals::NoArgSignal updated;

private:
    struct Status {
        bool live = false;
        qint64 checkedAt = 0;
    };

    void queue(const QString &login);
    void fetch();

    QHash<QString, Status> known_;
    QStringList pending_;
    /// The same names, to look them up quickly while painting
    QSet<QString> pendingSet_;
    QSet<QString> asking_;
    bool scheduled_ = false;
};

}  // namespace chatterino
