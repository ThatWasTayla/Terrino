// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#include "providers/twitch/LiveUserCache.hpp"

#include "providers/twitch/api/Helix.hpp"

#include <QDateTime>
#include <QTimer>

namespace {

constexpr qint64 RECHECK_MS = 3 * 60 * 1000;
// Helix returns 20 streams per page by default
constexpr int BATCH_SIZE = 20;
// At most this many requests at once; the rest wait for the next round
constexpr int BATCHES_PER_ROUND = 3;
constexpr int ROUND_DELAY_MS = 1500;
// In very fast chats more people talk than we can ask about. Whoever waited
// longest has scrolled away, and is asked about when they show up again
constexpr int MAX_PENDING = 10 * BATCH_SIZE * BATCHES_PER_ROUND;

}  // namespace

namespace chatterino {

LiveUserCache &LiveUserCache::instance()
{
    static LiveUserCache cache;
    return cache;
}

bool LiveUserCache::isLive(const QString &login)
{
    if (login.isEmpty())
    {
        return false;
    }
    const auto key = login.toLower();
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const auto it = this->known_.constFind(key);
    if (it == this->known_.cend() || now - it->checkedAt > RECHECK_MS)
    {
        this->queue(key);
    }
    return it != this->known_.cend() && it->live;
}

bool LiveUserCache::isKnown(const QString &login) const
{
    return this->known_.contains(login.toLower());
}

void LiveUserCache::queue(const QString &login)
{
    if (this->pendingSet_.contains(login) || this->asking_.contains(login))
    {
        return;
    }
    this->pending_.append(login);
    this->pendingSet_.insert(login);
    if (this->pending_.size() > MAX_PENDING)
    {
        this->pendingSet_.remove(this->pending_.takeFirst());
    }
    if (!this->scheduled_)
    {
        this->scheduled_ = true;
        QTimer::singleShot(ROUND_DELAY_MS, [this] {
            this->scheduled_ = false;
            this->fetch();
        });
    }
}

void LiveUserCache::fetch()
{
    for (int round = 0; round < BATCHES_PER_ROUND && !this->pending_.isEmpty();
         ++round)
    {
        const auto batch = this->pending_.mid(0, BATCH_SIZE);
        this->pending_.remove(0, batch.size());
        for (const auto &login : batch)
        {
            this->pendingSet_.remove(login);
            this->asking_.insert(login);
        }
        getHelix()->fetchStreams(
            {}, batch,
            [this, batch](const std::vector<HelixStream> &streams) {
                const auto now = QDateTime::currentMSecsSinceEpoch();
                QSet<QString> liveNow;
                for (const auto &stream : streams)
                {
                    if (stream.type.isEmpty() || stream.type == u"live")
                    {
                        liveNow.insert(stream.userLogin.toLower());
                    }
                }
                bool changed = false;
                for (const auto &login : batch)
                {
                    const auto before = this->known_.constFind(login);
                    const bool live = liveNow.contains(login);
                    changed = changed || before == this->known_.cend() ||
                              before->live != live;
                    this->known_.insert(login, {live, now});
                }
                if (changed)
                {
                    this->updated.invoke();
                }
            },
            [this, batch] {
                // Try again later rather than straight away
                const auto now = QDateTime::currentMSecsSinceEpoch();
                for (const auto &login : batch)
                {
                    this->known_[login].checkedAt = now;
                }
            },
            [this, batch] {
                for (const auto &login : batch)
                {
                    this->asking_.remove(login);
                }
            });
    }

    // More than one round's worth waiting: do the rest a bit later
    if (!this->pending_.isEmpty() && !this->scheduled_)
    {
        this->scheduled_ = true;
        QTimer::singleShot(ROUND_DELAY_MS, [this] {
            this->scheduled_ = false;
            this->fetch();
        });
    }
}

}  // namespace chatterino
