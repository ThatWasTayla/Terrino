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

/// /mod and /unmod, for the channel owner
QString doYouTubeMod(const CommandContext &ctx, bool moderator);

/// /poll Question | Option 1 | Option 2
QString doYouTubePoll(const CommandContext &ctx);
QString doYouTubeEndPoll(const CommandContext &ctx);

/// /monitor and /unmonitor on YouTube, kept on this computer
QString doYouTubeMonitor(const CommandContext &ctx, bool monitored);
}
