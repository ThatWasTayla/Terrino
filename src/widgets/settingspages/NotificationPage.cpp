// SPDX-FileCopyrightText: 2018 Contributors to Chatterino <https://chatterino.com>
//
// SPDX-License-Identifier: MIT

#include "widgets/settingspages/NotificationPage.hpp"

#include "Application.hpp"
#include "controllers/notifications/NotificationController.hpp"
#include "controllers/notifications/NotificationModel.hpp"
#include "singletons/Settings.hpp"
#include "singletons/Toasts.hpp"
#include "util/LayoutCreator.hpp"
#include "widgets/helper/EditableModelView.hpp"

#include <QCheckBox>
#include <QFileDialog>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableView>

#include <array>

namespace chatterino {

namespace {

struct ChannelTab {
    Platform platform;
    QString title;
    QString placeholder;
    QString example;
};

const std::array CHANNEL_TABS{
    ChannelTab{Platform::Twitch, "Twitch channels", "Twitch name or link",
               "a Twitch name, like \"xqc\", or a link to the channel"},
    ChannelTab{Platform::YouTube, "YouTube channels", "YouTube handle or link",
               "a YouTube handle, like \"@name\", or a link to the channel"},
    ChannelTab{Platform::Kick, "Kick channels", "Kick name or link",
               "a Kick name or a link to the channel"},
    ChannelTab{Platform::Bilibili, "Bilibili channels", "Room number or link",
               "a room number, like \"21452505\", or a live.bilibili.com link"},
};

/// The channels of one platform, with a checkmark per channel and setting
void addChannelTable(QVBoxLayout *layout, const ChannelTab &info)
{
    using Column = NotificationModel::Column;

    auto *intro = new QLabel(
        "Tick what should happen for each channel when it goes live or "
        "offline. Hover over a column's name for details.");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *model =
        getApp()->getNotifications()->createModel(nullptr, info.platform);
    auto *view = new EditableModelView(model);
    layout->addWidget(view);
    view->setTitles({"Channel", "Notify", "Open tab", "Switch to tab",
                     "Open in browser", "Close tab when offline"});

    const auto setTip = [model](int column, const QString &tip) {
        model->setHeaderData(column, Qt::Horizontal, tip, Qt::ToolTipRole);
    };
    setTip(Column::Notify, "Notify you in the ways picked in the Options tab.");
    setTip(Column::OpenTab,
           "Open a tab for the channel when it goes live, unless it's already "
           "open.");
    setTip(Column::SwitchToTab,
           "Go to the tab right away when \"Open tab\" opens it.");
    setTip(Column::OpenInBrowser,
           "Open the stream in your browser when it goes live.");
    setTip(Column::CloseTab,
           "Close the channel's tab a few minutes after the stream ends. "
           "Tabs that also show other chats, popped-out windows, your last "
           "tab and tabs with an unsent message stay open.");

    auto *header = view->getTableView()->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(Column::Name, QHeaderView::Stretch);

    auto *error = new QLabel("That isn't " + info.example + ".");
    error->setWordWrap(true);
    error->hide();
    layout->insertWidget(1, error);

    auto *input = new QLineEdit;
    input->setPlaceholderText(info.placeholder);
    input->setMinimumWidth(180);
    view->addWidgetBeforeButtons(input);

    const auto add = [input, error, platform = info.platform] {
        if (input->text().trimmed().isEmpty())
        {
            input->setFocus();
            return;
        }
        const auto name =
            NotificationController::normalizeName(input->text(), platform);
        error->setVisible(name.isEmpty());
        if (!name.isEmpty())
        {
            getApp()->getNotifications()->addChannelNotification(name,
                                                                 platform);
            input->clear();
        }
    };
    QObject::connect(input, &QLineEdit::returnPressed, view, add);
    QObject::connect(input, &QLineEdit::textEdited, error, &QWidget::hide);
    std::ignore = view->addButtonPressed.connect(add);
}

}  // namespace

NotificationPage::NotificationPage()
{
    LayoutCreator<NotificationPage> layoutCreator(this);
    auto layout = layoutCreator.emplace<QVBoxLayout>().withoutMargin();
    {
        auto tabs = layout.emplace<QTabWidget>();
        {
            auto settings = tabs.appendTab(new QVBoxLayout, "Options");
            {
                settings
                    .emplace<QLabel>(
                        "How to notify you when a channel ticked under "
                        "\"Notify\" in the other tabs goes live:")
                    ->setWordWrap(true);

                settings.append(this->createCheckBox(
                    "Flash taskbar", getSettings()->notificationFlashTaskbar));
                settings.append(
                    this->createCheckBox("Play sound for selected channels",
                                         getSettings()->notificationPlaySound));
                settings.append(this->createCheckBox(
                    "Play sound for any channel going live",
                    getSettings()->notificationOnAnyChannel));

                settings.append(this->createCheckBox(
                    "Suppress live notifications on startup",
                    getSettings()->suppressInitialLiveNotification));
#if defined(Q_OS_WIN) || defined(CHATTERINO_WITH_LIBNOTIFY)
                settings.append(this->createCheckBox(
                    "Show notification", getSettings()->notificationToast));
#endif
#ifdef Q_OS_WIN
                settings.append(this->createCheckBox(
                    "Create start menu shortcut (requires "
                    "restart)",
                    getSettings()->createShortcutForToasts,
                    "When enabled, a shortcut will be created inside your "
                    "start menu folder if needed by live notifications."
                    "\n(On portable mode, this is disabled by "
                    "default)"));
#endif
#if defined(Q_OS_WIN) || defined(CHATTERINO_WITH_LIBNOTIFY)
                auto openIn = settings.emplace<QHBoxLayout>().withoutMargin();
                {
                    openIn
                        .emplace<QLabel>(
                            "Action when clicking on a notification:  ")
                        ->setSizePolicy(QSizePolicy::Maximum,
                                        QSizePolicy::Preferred);

                    openIn.append(this->createToastReactionComboBox())
                        ->setSizePolicy(QSizePolicy::Maximum,
                                        QSizePolicy::Preferred);
                }
                openIn->setContentsMargins(40, 0, 0, 0);
                openIn->setSizeConstraint(QLayout::SetMaximumSize);
#endif
                auto customSound =
                    layout.emplace<QHBoxLayout>().withoutMargin();
                {
                    customSound.append(this->createCheckBox(
                        "Custom sound",
                        getSettings()->notificationCustomSound));
                    auto selectFile = customSound.emplace<QPushButton>(
                        "Select custom sound file");
                    QObject::connect(
                        selectFile.getElement(), &QPushButton::clicked, this,
                        [this] {
                            auto fileName = QFileDialog::getOpenFileName(
                                this, tr("Open Sound"), "",
                                tr("Audio Files (*.mp3 *.wav)"));
                            if (!fileName.isEmpty())
                            {
                                getSettings()->notificationPathSound = fileName;
                            }
                        });
                }

                settings->addStretch(1);
            }
            for (const auto &info : CHANNEL_TABS)
            {
                auto channels = tabs.appendTab(new QVBoxLayout, info.title);
                addChannelTable(channels.getElement(), info);
            }
        }
    }
}

QComboBox *NotificationPage::createToastReactionComboBox()
{
    QComboBox *toastReactionOptions = new QComboBox();

    for (int i = 0; i <= static_cast<int>(ToastReaction::OpenInCustomPlayer);
         i++)
    {
        toastReactionOptions->insertItem(
            i, Toasts::findStringFromReaction(static_cast<ToastReaction>(i)));
    }

    pajlada::Settings::Setting<int> setting = getSettings()->openFromToast;
    setting.connect(
        [toastReactionOptions](const int &index, auto) {
            toastReactionOptions->setCurrentIndex(index);
        },
        this->managedConnections_);

    QObject::connect(toastReactionOptions,
                     QOverload<int>::of(&QComboBox::currentIndexChanged),
                     [](const int &newValue) {
                         getSettings()->openFromToast.setValue(newValue);
                     });

    return toastReactionOptions;
}
}
