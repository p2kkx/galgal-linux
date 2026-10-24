#include "CredentialStore.h"

#include <QEventLoop>
#include <qt6keychain/keychain.h>

namespace {

const QString kService = QStringLiteral("galgal-linux");

class KeychainStore : public CredentialStore
{
public:
    QString password(const QString &key) override
    {
        QKeychain::ReadPasswordJob job(kService);
        job.setAutoDelete(false);
        job.setKey(key);
        return run(job) ? job.textData() : QString();
    }
    bool setPassword(const QString &key, const QString &value) override
    {
        QKeychain::WritePasswordJob job(kService);
        job.setAutoDelete(false);
        job.setKey(key);
        job.setTextData(value);
        return run(job);
    }
    bool remove(const QString &key) override
    {
        QKeychain::DeletePasswordJob job(kService);
        job.setAutoDelete(false);
        job.setKey(key);
        return run(job);
    }

private:
    static bool run(QKeychain::Job &job)
    {
        QEventLoop loop;
        QObject::connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
        job.start();
        loop.exec();
        return job.error() == QKeychain::NoError;
    }
};

}

std::unique_ptr<CredentialStore> CredentialStore::keychain()
{
    return std::make_unique<KeychainStore>();
}
