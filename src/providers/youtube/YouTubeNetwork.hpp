// SPDX-FileCopyrightText: 2026 Contributors to Solrino
//
// SPDX-License-Identifier: MIT
//
// From Chillerino

#pragma once

class QNetworkAccessManager;

namespace chatterino::youtube {

/// The connection used to load YouTube's pages (finding a
/// channel's live stream, and its live chat page). It's kept apart from the
/// rest of Terrino so it can be reset on its own.
QNetworkAccessManager *pageNetwork();

/// Drops kept-open connections and YouTube's cookies, the same clean slate
/// as restarting Terrino. Called when YouTube doesn't answer: a connection
/// left over from before the PC slept or the network changed can otherwise
/// make every later attempt time out.
void resetPageNetwork();

/// Same, for another connection manager (a live chat session's own)
void resetNetwork(QNetworkAccessManager &network);

}  // namespace chatterino::youtube
