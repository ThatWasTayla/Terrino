// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#pragma once

#include "common/SignalVectorModel.hpp"
#include "controllers/notifications/LiveChannel.hpp"

#include <QObject>

#include <cstdint>

namespace chatterino {

class NotificationController;
enum class Platform : uint8_t;

class NotificationModel : public SignalVectorModel<LiveChannel>
{
public:
    enum Column {
        Name,
        Notify,
        OpenTab,
        SwitchToTab,
        OpenInBrowser,
        CloseTab,
        COUNT,
    };

private:
    explicit NotificationModel(QObject *parent, Platform platform);
    Platform platform_;

protected:
    LiveChannel getItemFromRow(std::vector<QStandardItem *> &row,
                               const LiveChannel &original) override;

    void getRowFromItem(const LiveChannel &item,
                        std::vector<QStandardItem *> &row) override;

    friend class NotificationController;
};

}
