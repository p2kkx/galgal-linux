#pragma once

#include <QObject>

// QML bridge for kids mode: fullscreen kiosk without actions; it ends only through the key combination plus a confirmation.
class KidsModeController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged) // the setting: shows the menu entry
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    explicit KidsModeController(QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on); // switching it off ends an active kids mode
    bool active() const { return m_active; }

    Q_INVOKABLE bool enter();       // false unless enabled in the settings
    Q_INVOKABLE void requestExit(); // key combination: asks (exitConfirmationRequested), changes nothing yet
    Q_INVOKABLE void confirmExit();
    Q_INVOKABLE void cancelExit() {}

Q_SIGNALS:
    void enabledChanged();
    void activeChanged();
    void exitConfirmationRequested();

private:
    void setActive(bool on);
    bool m_enabled = false, m_active = false;
};
