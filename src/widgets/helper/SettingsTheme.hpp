#pragma once

#include <QColor>
#include <QString>

namespace chatterino {

struct SettingsTheme {
    QColor background;
    QColor surface;
    QColor raisedSurface;
    QColor text;
    QColor mutedText;
    QColor accent;
    QColor selectionSurface;
    QString interfaceFontFamily;
    int interfaceFontSize;
};

inline const SettingsTheme &settingsTheme()
{
    static const SettingsTheme value{
        .background = QColor(QStringLiteral("#09070e")),
        .surface = QColor(QStringLiteral("#130e1c")),
        .raisedSurface = QColor(QStringLiteral("#21172f")),
        .text = QColor(QStringLiteral("#ece8f5")),
        .mutedText = QColor(QStringLiteral("#9f95b5")),
        .accent = QColor(QStringLiteral("#a366ff")),
        .selectionSurface = QColor(QStringLiteral("#2a1b42")),
        .interfaceFontFamily = QStringLiteral("Gabarito"),
        .interfaceFontSize = 10,
    };
    return value;
}

}
