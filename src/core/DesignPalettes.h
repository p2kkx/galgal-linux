#pragma once

#include <QColor>
#include <QMap>
#include <QString>
#include <QStringList>

// The selectable looks: 0 = System (the desktop theme decides), 1 = Modern light, 2 = Modern dark.
namespace DesignPalettes {
int clampStyle(int style); // anything unknown is "System"
bool isCustom(int style);
QStringList colorRoles();                  // background, alternateBackground, card, text, disabledText, highlight, highlightedText, link, positive, negative, neutral, border
QMap<QString, QColor> palette(int style);  // empty for System
int cornerRadius(int style);               // px of cards, buttons and tiles; 0 for System
}
