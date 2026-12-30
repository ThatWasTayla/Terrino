#pragma once

namespace chatterino {

/// From Chillerino (https://github.com/chillychain/Chillerino).
/// Opens and closes tabs as the channels in Settings > Live Notifications go
/// live and offline, and notifies for the platforms that don't do so
/// themselves. Call once at startup.
void startAutoOpenTabs();

}  // namespace chatterino
