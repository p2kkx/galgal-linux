#pragma once

#include <QHash>

#include "CredentialStore.h"

// Test double: nothing touches the real keychain.
class MemoryCredentialStore : public CredentialStore
{
public:
    QString password(const QString &key) override { return m_values.value(key); }
    bool setPassword(const QString &key, const QString &value) override
    {
        m_values.insert(key, value);
        return true;
    }
    bool remove(const QString &key) override { return m_values.remove(key) > 0; }
    QHash<QString, QString> m_values;
};
