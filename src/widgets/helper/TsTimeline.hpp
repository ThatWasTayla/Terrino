// SPDX-FileCopyrightText: 2026 Terrino contributors
//
// SPDX-License-Identifier: MIT

#pragma once

#include <QByteArray>
#include <QByteArrayView>

#include <cstdint>
#include <optional>

namespace chatterino {

/// Keeps the time stamps of an MPEG-TS stream running on evenly when it's put
/// together from parts.
///
/// Twitch's ads have their own clock, often hours away from the stream's. The
/// player copes with that by starting over, but a recording would get an
/// hours-long gap. Parts that follow on from each other are left exactly as
/// they are, and so is anything that isn't MPEG-TS.
class TsTimeline
{
public:
    /// Forgets everything, for a new connection
    void reset();
    /// The next bytes belong to a new part
    void beginPart();
    /// Takes the next bytes of the part and returns what's ready to be sent
    QByteArray feed(QByteArrayView data);
    /// Returns what's left at the end of the part
    QByteArray endPart();

private:
    enum class Mode : std::uint8_t {
        /// Nothing seen of the part yet
        Start,
        /// Holding packets back until the first time stamp
        Waiting,
        Running,
        /// Not MPEG-TS: passed on as it is
        Raw,
    };

    void choose(std::int64_t firstTime);
    void rewrite(char *packet);

    Mode mode_ = Mode::Start;
    QByteArray pending_;
    /// Added to every time stamp, in 1/90000 seconds
    std::int64_t offset_ = 0;
    /// The latest time stamp sent
    std::optional<std::int64_t> latest_;
};

}  // namespace chatterino
