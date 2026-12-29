#pragma once

class QString;

namespace chatterino {

struct CommandContext;

}

namespace chatterino::commands {

QString doYouTubeBan(const CommandContext &ctx);

QString doYouTubeTimeout(const CommandContext &ctx);

QString doYouTubeUnban(const CommandContext &ctx);

QString doYouTubeDelete(const CommandContext &ctx);

/// /monitor and /unmonitor on YouTube, kept on this computer
QString doYouTubeMonitor(const CommandContext &ctx, bool monitored);
}
