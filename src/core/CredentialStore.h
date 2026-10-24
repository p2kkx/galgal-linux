#pragma once

#include <QString>
#include <memory>

// Secrets (the Nextcloud app password) live only here: never in KConfig, the database or logs.
class CredentialStore
{
public:
    virtual ~CredentialStore() = default;
    virtual QString password(const QString &key) = 0; // empty if missing
    virtual bool setPassword(const QString &key, const QString &value) = 0;
    virtual bool remove(const QString &key) = 0;

    // KWallet / Secret Service through QtKeychain. Blocking, call it from a thread with an event loop.
    static std::unique_ptr<CredentialStore> keychain();
};
