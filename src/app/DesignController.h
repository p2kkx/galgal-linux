#pragma once

#include <QColor>
#include <QObject>

// The chosen look (System / Modern light / Modern dark) for QML: palette colours, corner radius.
class DesignController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(bool custom READ custom NOTIFY styleChanged)
    Q_PROPERTY(int radius READ radius NOTIFY styleChanged)

public:
    explicit DesignController(QObject *parent = nullptr)
        : QObject(parent)
    {
    }
    int style() const { return m_style; }
    void setStyle(int style);
    bool custom() const;
    int radius() const;
    // The colour of a role of the current palette (colorRoles()); an invalid colour for System.
    Q_INVOKABLE QColor color(const QString &role) const;

Q_SIGNALS:
    void styleChanged();

private:
    int m_style = 0;
};
