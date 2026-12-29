// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#pragma once

#include "messages/MessageBuilder.hpp"

#include <memory>
#include <optional>

namespace chatterino {

class Channel;
struct Message;
using MessagePtr = std::shared_ptr<const Message>;

/// Highlights whose rule is a filter (like author.subbed or
/// author.new_account) instead of words. Settings > Highlights > Filters.

/// What to alert with when a filter highlight matched
struct FilterHighlightResult {
    HighlightAlert alert;
    bool showInMentions = false;
};

/// Runs on a message just before it's added to its channel. Marks the message
/// as highlighted if a filter matches.
///
/// Filters about the age of the author's account can only match once Twitch has
/// answered, so the message is checked again then.
std::optional<FilterHighlightResult> applyFilterHighlights(
    Channel *channel, const MessagePtr &message);

/// Plays the sounds, shows the popups and so on for a matched message
void triggerFilterHighlight(Channel *channel, const MessagePtr &message,
                            const FilterHighlightResult &result);

/// Whether a filter's text can be used; fills `error` when it can't
bool isValidHighlightFilter(const QString &text, QString *error = nullptr);

}  // namespace chatterino
