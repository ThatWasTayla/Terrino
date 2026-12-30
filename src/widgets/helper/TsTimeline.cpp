// SPDX-FileCopyrightText: 2026 Terrino contributors
//
// SPDX-License-Identifier: MIT

#include "widgets/helper/TsTimeline.hpp"

#include <utility>

namespace {

constexpr qsizetype PACKET_SIZE = 188;
constexpr char SYNC_BYTE = 0x47;
/// Give up waiting for a time stamp after this much
constexpr qsizetype MAX_WAITING = PACKET_SIZE * 512;

// Time stamps count 1/90000 seconds in 33 bits
constexpr std::int64_t CLOCK = 90000;
constexpr std::int64_t WRAP = std::int64_t{1} << 33;
/// A bigger step than this between parts is a different clock
constexpr std::int64_t MAX_STEP = CLOCK * 3 / 2;
/// The step to use instead: about a frame, and a little room for the sound
/// starting just before the picture
constexpr std::int64_t JOIN_STEP = CLOCK / 20;

std::int64_t wrap(std::int64_t time)
{
    return ((time % WRAP) + WRAP) % WRAP;
}

/// How far `a` is after `b` (negative if before)
std::int64_t distance(std::int64_t a, std::int64_t b)
{
    const auto d = wrap(a - b);
    return d >= WRAP / 2 ? d - WRAP : d;
}

std::uint8_t byteAt(const char *data, qsizetype at)
{
    return static_cast<std::uint8_t>(data[at]);
}

std::int64_t readStamp(const char *p)
{
    return (std::int64_t{(byteAt(p, 0) >> 1) & 0x07} << 30) |
           (std::int64_t{byteAt(p, 1)} << 22) |
           (std::int64_t{byteAt(p, 2) >> 1} << 15) |
           (std::int64_t{byteAt(p, 3)} << 7) | (byteAt(p, 4) >> 1);
}

void writeStamp(char *p, std::int64_t time)
{
    // The bits in between are markers, which stay
    p[0] = static_cast<char>((byteAt(p, 0) & 0xF1) | ((time >> 29) & 0x0E));
    p[1] = static_cast<char>(time >> 22);
    p[2] = static_cast<char>((byteAt(p, 2) & 0x01) | ((time >> 14) & 0xFE));
    p[3] = static_cast<char>(time >> 7);
    p[4] = static_cast<char>((byteAt(p, 4) & 0x01) | ((time << 1) & 0xFE));
}

/// Where a packet's time stamps are, or -1
struct Stamps {
    qsizetype pcr = -1;
    qsizetype pts = -1;
    qsizetype dts = -1;
};

Stamps findStamps(const char *packet)
{
    Stamps found;
    const bool startsUnit = (byteAt(packet, 1) & 0x40) != 0;
    const auto control = byteAt(packet, 3);
    if ((control & 0xC0) != 0)
    {
        return found;  // scrambled
    }
    qsizetype payload = 4;
    if ((control & 0x20) != 0)
    {
        const auto length = byteAt(packet, 4);
        if (length >= 7 && (byteAt(packet, 5) & 0x10) != 0)
        {
            found.pcr = 6;
        }
        payload = 5 + length;
    }
    if ((control & 0x10) == 0 || !startsUnit || payload + 14 > PACKET_SIZE)
    {
        return found;
    }
    const char *pes = packet + payload;
    if (byteAt(pes, 0) != 0 || byteAt(pes, 1) != 0 || byteAt(pes, 2) != 1 ||
        (byteAt(pes, 6) & 0xC0) != 0x80)
    {
        return found;
    }
    const auto flags = byteAt(pes, 7) >> 6;
    if ((flags & 0x02) != 0 && byteAt(pes, 8) >= 5)
    {
        found.pts = payload + 9;
    }
    if (flags == 0x03 && byteAt(pes, 8) >= 10 && payload + 19 <= PACKET_SIZE)
    {
        found.dts = payload + 14;
    }
    return found;
}

}  // namespace

namespace chatterino {

void TsTimeline::reset()
{
    *this = {};
}

void TsTimeline::beginPart()
{
    this->mode_ = Mode::Start;
    this->pending_.clear();
}

QByteArray TsTimeline::feed(QByteArrayView data)
{
    if (this->mode_ == Mode::Raw)
    {
        return data.toByteArray();
    }
    this->pending_.append(data);
    if (this->pending_.isEmpty())
    {
        return {};
    }
    if (this->mode_ == Mode::Start)
    {
        this->mode_ = Mode::Waiting;
    }

    const auto whole =
        this->pending_.size() - (this->pending_.size() % PACKET_SIZE);
    for (qsizetype at = 0; at < this->pending_.size(); at += PACKET_SIZE)
    {
        if (this->pending_.at(at) != SYNC_BYTE)
        {
            this->mode_ = Mode::Raw;
            return std::exchange(this->pending_, {});
        }
    }

    if (this->mode_ == Mode::Waiting)
    {
        for (qsizetype at = 0; at < whole; at += PACKET_SIZE)
        {
            const char *packet = this->pending_.constData() + at;
            const auto stamps = findStamps(packet);
            const auto where = stamps.dts >= 0 ? stamps.dts : stamps.pts;
            if (where >= 0)
            {
                this->choose(readStamp(packet + where));
                this->mode_ = Mode::Running;
                break;
            }
        }
        if (this->mode_ == Mode::Waiting)
        {
            if (whole < MAX_WAITING)
            {
                return {};
            }
            this->mode_ = Mode::Running;
        }
    }

    auto ready = this->pending_.first(whole);
    this->pending_.remove(0, whole);
    for (qsizetype at = 0; at < whole; at += PACKET_SIZE)
    {
        this->rewrite(ready.data() + at);
    }
    return ready;
}

QByteArray TsTimeline::endPart()
{
    auto rest = std::exchange(this->pending_, {});
    if (this->mode_ == Mode::Running)
    {
        // Half a packet, from a download that was cut off
        return {};
    }
    return rest;
}

void TsTimeline::choose(std::int64_t firstTime)
{
    if (!this->latest_)
    {
        return;
    }
    const auto step = distance(firstTime + this->offset_, *this->latest_);
    if (step > MAX_STEP || step < -MAX_STEP)
    {
        this->offset_ = wrap(*this->latest_ + JOIN_STEP - firstTime);
    }
}

void TsTimeline::rewrite(char *packet)
{
    const auto stamps = findStamps(packet);
    const auto where = stamps.dts >= 0 ? stamps.dts : stamps.pts;
    if (where >= 0)
    {
        const auto time = wrap(readStamp(packet + where) + this->offset_);
        if (!this->latest_ || distance(time, *this->latest_) > 0)
        {
            this->latest_ = time;
        }
    }
    if (this->offset_ == 0)
    {
        return;
    }
    for (const auto at : {stamps.pts, stamps.dts})
    {
        if (at >= 0)
        {
            writeStamp(packet + at,
                       wrap(readStamp(packet + at) + this->offset_));
        }
    }
    if (stamps.pcr >= 0)
    {
        char *p = packet + stamps.pcr;
        const auto base = (std::int64_t{byteAt(p, 0)} << 25) |
                          (std::int64_t{byteAt(p, 1)} << 17) |
                          (std::int64_t{byteAt(p, 2)} << 9) |
                          (std::int64_t{byteAt(p, 3)} << 1) |
                          (byteAt(p, 4) >> 7);
        const auto time = wrap(base + this->offset_);
        p[0] = static_cast<char>(time >> 25);
        p[1] = static_cast<char>(time >> 17);
        p[2] = static_cast<char>(time >> 9);
        p[3] = static_cast<char>(time >> 1);
        p[4] = static_cast<char>((byteAt(p, 4) & 0x7F) | ((time & 1) << 7));
    }
}

}  // namespace chatterino
