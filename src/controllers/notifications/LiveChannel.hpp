// SPDX-FileCopyrightText: 2026 Terrino contributors
//
// SPDX-License-Identifier: MIT

#pragma once

#include "util/RapidjsonHelpers.hpp"
#include "util/RapidJsonSerializeQString.hpp"

#include <pajlada/serialize.hpp>
#include <QString>

namespace chatterino {

/// A row in one of the channel tables under Settings > Live Notifications
struct LiveChannel {
    QString name;
    /// Show the notifications picked in the Options tab when it goes live
    bool notify = true;
    /// Open a tab when it goes live
    bool openTab = false;
    /// Also select the tab that was opened
    bool switchToTab = false;
    /// Open the stream in the default browser when it goes live
    bool openInBrowser = false;
    /// Close its tab when it goes offline
    bool closeTab = false;

    bool operator==(const LiveChannel &) const = default;
};

}  // namespace chatterino

namespace pajlada {

template <>
struct Serialize<chatterino::LiveChannel> {
    static rapidjson::Value get(const chatterino::LiveChannel &value,
                                rapidjson::Document::AllocatorType &a)
    {
        rapidjson::Value ret(rapidjson::kObjectType);
        chatterino::rj::set(ret, "name", value.name, a);
        chatterino::rj::set(ret, "notify", value.notify, a);
        chatterino::rj::set(ret, "openTab", value.openTab, a);
        chatterino::rj::set(ret, "switchToTab", value.switchToTab, a);
        chatterino::rj::set(ret, "openInBrowser", value.openInBrowser, a);
        chatterino::rj::set(ret, "closeTab", value.closeTab, a);
        return ret;
    }
};

template <>
struct Deserialize<chatterino::LiveChannel> {
    static chatterino::LiveChannel get(const rapidjson::Value &value,
                                       bool *error)
    {
        chatterino::LiveChannel channel;
        if (!value.IsObject())
        {
            PAJLADA_REPORT_ERROR(error);
            return channel;
        }
        chatterino::rj::getSafe(value, "name", channel.name);
        chatterino::rj::getSafe(value, "notify", channel.notify);
        chatterino::rj::getSafe(value, "openTab", channel.openTab);
        chatterino::rj::getSafe(value, "switchToTab", channel.switchToTab);
        chatterino::rj::getSafe(value, "openInBrowser", channel.openInBrowser);
        chatterino::rj::getSafe(value, "closeTab", channel.closeTab);
        return channel;
    }
};

}  // namespace pajlada
