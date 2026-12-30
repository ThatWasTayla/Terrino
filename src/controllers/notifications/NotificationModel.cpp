// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "controllers/notifications/NotificationModel.hpp"

#include "controllers/notifications/NotificationController.hpp"
#include "util/StandardItemHelper.hpp"

namespace chatterino {

namespace {

/// The name as it's saved, next to the one that's shown
constexpr int SAVED_NAME_ROLE = Qt::UserRole;

QString shownName(const QString &name, Platform platform)
{
    // "handle:@name" is only how it's saved
    if (platform == Platform::YouTube &&
        name.startsWith(QStringLiteral("handle:@")))
    {
        return name.sliced(7);
    }
    return name;
}

}  // namespace

NotificationModel::NotificationModel(QObject *parent, Platform platform)
    : SignalVectorModel<LiveChannel>(Column::COUNT, parent)
    , platform_(platform)
{
}

LiveChannel NotificationModel::getItemFromRow(std::vector<QStandardItem *> &row,
                                              const LiveChannel & /*original*/)
{
    const auto checked = [&row](Column column) {
        return row[column]->checkState() == Qt::Checked;
    };

    LiveChannel channel{
        .name = row[Column::Name]->data(SAVED_NAME_ROLE).toString(),
        .notify = checked(Column::Notify),
        .openTab = checked(Column::OpenTab),
        .switchToTab = checked(Column::SwitchToTab),
        .openInBrowser = checked(Column::OpenInBrowser),
        .closeTab = checked(Column::CloseTab),
    };

    const auto typed = row[Column::Name]->data(Qt::DisplayRole).toString();
    if (typed != shownName(channel.name, this->platform_))
    {
        // Something that isn't a channel puts the old name back
        const auto name =
            NotificationController::normalizeName(typed, this->platform_);
        if (!name.isEmpty())
        {
            channel.name = name;
        }
        row[Column::Name]->setData(channel.name, SAVED_NAME_ROLE);
        row[Column::Name]->setData(shownName(channel.name, this->platform_),
                                   Qt::EditRole);
    }
    return channel;
}

void NotificationModel::getRowFromItem(const LiveChannel &item,
                                       std::vector<QStandardItem *> &row)
{
    row[Column::Name]->setData(item.name, SAVED_NAME_ROLE);
    setStringItem(row[Column::Name], shownName(item.name, this->platform_));
    setBoolItem(row[Column::Notify], item.notify);
    setBoolItem(row[Column::OpenTab], item.openTab);
    setBoolItem(row[Column::SwitchToTab], item.switchToTab);
    setBoolItem(row[Column::OpenInBrowser], item.openInBrowser);
    setBoolItem(row[Column::CloseTab], item.closeTab);
}

}
