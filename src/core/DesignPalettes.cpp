#include "DesignPalettes.h"

int DesignPalettes::clampStyle(int style)
{
    return style >= 0 && style <= 2 ? style : 0;
}

bool DesignPalettes::isCustom(int style)
{
    return clampStyle(style) > 0;
}

QStringList DesignPalettes::colorRoles()
{
    return {QStringLiteral("background"), QStringLiteral("alternateBackground"), QStringLiteral("card"),     QStringLiteral("text"),
            QStringLiteral("disabledText"), QStringLiteral("highlight"),        QStringLiteral("highlightedText"), QStringLiteral("link"),
            QStringLiteral("positive"),     QStringLiteral("negative"),         QStringLiteral("neutral"),  QStringLiteral("border")};
}

QMap<QString, QColor> DesignPalettes::palette(int style)
{
    switch (clampStyle(style)) {
    case 1: // soft light: cool grey surfaces, white cards, indigo accent
        return {{QStringLiteral("background"), QColor(0xf4f6fb)},
                {QStringLiteral("alternateBackground"), QColor(0xe9edf6)},
                {QStringLiteral("card"), QColor(0xffffff)},
                {QStringLiteral("text"), QColor(0x1b1f2a)},
                {QStringLiteral("disabledText"), QColor(0x5b6270)},
                {QStringLiteral("highlight"), QColor(0x4f46d8)},
                {QStringLiteral("highlightedText"), QColor(0xffffff)},
                {QStringLiteral("link"), QColor(0x3b4fc4)},
                {QStringLiteral("positive"), QColor(0x1b7f56)},
                {QStringLiteral("negative"), QColor(0xb42e22)},
                {QStringLiteral("neutral"), QColor(0x9a6412)},
                {QStringLiteral("border"), QColor(0xd5dae8)}};
    case 2: // deep dark: blue-black surfaces, lifted cards, lavender accent
        return {{QStringLiteral("background"), QColor(0x12141b)},
                {QStringLiteral("alternateBackground"), QColor(0x1a1d27)},
                {QStringLiteral("card"), QColor(0x1f2330)},
                {QStringLiteral("text"), QColor(0xe8eaf2)},
                {QStringLiteral("disabledText"), QColor(0x9aa1b6)},
                {QStringLiteral("highlight"), QColor(0x8f91ff)},
                {QStringLiteral("highlightedText"), QColor(0x0f1118)},
                {QStringLiteral("link"), QColor(0x9db8ff)},
                {QStringLiteral("positive"), QColor(0x4cc38a)},
                {QStringLiteral("negative"), QColor(0xff7b7b)},
                {QStringLiteral("neutral"), QColor(0xf0b24b)},
                {QStringLiteral("border"), QColor(0x2c3142)}};
    default:
        return {};
    }
}

int DesignPalettes::cornerRadius(int style)
{
    return isCustom(style) ? 12 : 0;
}
