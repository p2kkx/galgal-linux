#include "KidsModeController.h"

#include "KidsMode.h"

KidsModeController::KidsModeController(QObject *parent)
    : QObject(parent)
{
    KidsMode::setActive(false); // a new start never keeps anybody locked in
}

void KidsModeController::setActive(bool on)
{
    if (m_active == on) {
        return;
    }
    m_active = on;
    KidsMode::setActive(on);
    Q_EMIT activeChanged();
}

void KidsModeController::setEnabled(bool on)
{
    if (m_enabled == on) {
        return;
    }
    m_enabled = on;
    if (!on) {
        setActive(false);
    }
    Q_EMIT enabledChanged();
}

bool KidsModeController::enter()
{
    if (!m_enabled) {
        return false;
    }
    setActive(true);
    return true;
}

void KidsModeController::requestExit()
{
    if (m_active) {
        Q_EMIT exitConfirmationRequested();
    }
}

void KidsModeController::confirmExit()
{
    setActive(false);
}
