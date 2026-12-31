// SPDX-FileCopyrightText: 2026 Terrino contributors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <memory>

namespace chatterino {

class TwitchChannel;
struct Message;
using MessagePtr = std::shared_ptr<const Message>;

/// The "New Accounts" row in Settings > Highlights. The colour is drawn from
/// Message::isFromNewAccount; this does the rest: /mentions, sound, taskbar and
/// ping popup.
///
/// Call it once for each message, after it's added to its channel. If the
/// account's age is still being looked up, the alert follows when it's known,
/// unless that takes over a minute. Loaded chat history never alerts.
void alertForNewAccount(TwitchChannel &channel, const MessagePtr &message);

}  // namespace chatterino
