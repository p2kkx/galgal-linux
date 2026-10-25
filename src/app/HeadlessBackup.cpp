#include "HeadlessBackup.h"

#include <QNetworkInformation>
#include <QTextStream>

#include "AnalysisLock.h"
#include "BackupService.h"
#include "CredentialStore.h"
#include "Database.h"
#include "NextcloudAccount.h"
#include "PowerState.h"
#include "Settings.h"

int HeadlessBackup::run(const QString &dataDir)
{
    QTextStream out(stdout);
    auto lock = AnalysisLock::tryAcquire(dataDir, QStringLiteral("backup"));
    if (!lock) {
        out << "another backup is running\n";
        return BackupService::kExitBusy;
    }
    if (!Database::open(dataDir + QStringLiteral("/galgal.db"))) {
        out << "database cannot be opened\n";
        return 2;
    }
    const NextcloudAccount account{Settings::ncServer(), Settings::ncLoginName()};
    QString password;
    if (!account.server.isEmpty() && !account.loginName.isEmpty()) {
        password = CredentialStore::keychain()->password(account.credentialKey());
    }
    const auto factory = [account, password]() -> std::unique_ptr<WebDavClient> {
        if (password.isEmpty()) {
            return nullptr;
        }
        return std::make_unique<WebDavClient>(account, password);
    };
    AnalysisConditions conditions;
    conditions.onlyOnAc = Settings::backupOnlyOnAc();
    conditions.onlyUnmetered = true; // the pairs decide: only those with "unmetered only" wait
    conditions.onAcPower = [] { return PowerState::onAcPower(); };
    conditions.unmetered = [] {
        if (!QNetworkInformation::loadDefaultBackend()) {
            return true;
        }
        return QNetworkInformation::instance()->isMetered() == false;
    };
    const auto summary = BackupService::runAll(factory, conditions, nullptr);
    BackupService::linkUploaded();
    out << "uploaded " << summary.uploaded << ", skipped " << summary.skipped << ", failed " << summary.failed << "\n";
    return BackupService::exitCodeFor(summary);
}
