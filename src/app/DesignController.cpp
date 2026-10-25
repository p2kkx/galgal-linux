#include "DesignController.h"

#include "DesignPalettes.h"

void DesignController::setStyle(int style)
{
    style = DesignPalettes::clampStyle(style);
    if (style != m_style) {
        m_style = style;
        Q_EMIT styleChanged();
    }
}

bool DesignController::custom() const
{
    return DesignPalettes::isCustom(m_style);
}

int DesignController::radius() const
{
    return DesignPalettes::cornerRadius(m_style);
}

QColor DesignController::color(const QString &role) const
{
    return DesignPalettes::palette(m_style).value(role);
}
