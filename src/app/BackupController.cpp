#include "KidsMode.h"
#include "BackupController.h"

#include <KLocalizedString>
#include <QCoreApplication>
#include <QDir>
#include <QNetworkInformation>
#include <QtConcurrent>

#include "BackupRepository.h"
#include "BackupService.h"
#include "PowerState.h"

BackupController::BackupController(const QString &dataDir, ClientFactory factory, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_unitDir(ServiceUnits::defaultUnitDir())
    , m_exe(QCoreApplication::applicationFilePath())
    , m_factory(std::move(factory))
    , m_runner(ServiceUnits::systemctlRunner())
{
    connect(&m_watcher, &QFutureWatcher<Result>::finished, this, [this] {
        const Result r = m_watcher.result();
        m_running = false;
        Q_EMIT runningChanged();
        Q_EMIT pairsChanged(); // last sync times
        Q_EMIT cloudDataChanged();
        Q_EMIT runFinished(r.outcome, r.uploaded, r.skipped, r.failed);
    });
    refreshService();
}

BackupController::~BackupController()
{
    m_cancel = true;
    m_watcher.waitForFinished();
}

QVariantList BackupController::pairs() const
{
    QVariantList out;
    for (const BackupPair &p : BackupRepository().pairs()) {
        out.append(QVariantMap{{QStringLiteral("id"), p.id},
                               {QStringLiteral("localPath"), p.localPath},
                               {QStringLiteral("remotePath"), p.remotePath},
                               {QStringLiteral("includeSub"), p.includeSub},
                               {QStringLiteral("unmeteredOnly"), p.unmeteredOnly},
                               {QStringLiteral("skipHidden"), p.skipHidden},
                               {QStringLiteral("excludedExt"), p.excludedExt},
                               {QStringLiteral("lastSyncMs"), p.lastSyncMs}});
    }
    return out;
}

QString BackupController::normalisedRemote(const QString &remote, QString *error)
{
    QStringList parts;
    for (const QString &seg : remote.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (seg == QLatin1String("..")) {
            *error = i18n("The Nextcloud folder must not go upwards.");
            return {};
        }
        if (seg != QLatin1String(".")) {
            parts << seg;
        }
    }
    if (parts.isEmpty()) {
        *error = i18n("Please choose a folder in Nextcloud, not the top level.");
        return {};
    }
    return QLatin1Char('/') + parts.join(QLatin1Char('/'));
}

QString BackupController::applyPair(qint64 id, const QString &localPath, const QString &remotePath, const QVariantMap &options)
{
    if (KidsMode::active()) {
        return i18n("Not available in kids mode.");
    }
    if (!QFileInfo(localPath).isDir()) {
        return i18n("The local folder does not exist.");
    }
    QString error;
    const QString remote = normalisedRemote(remotePath, &error);
    if (remote.isEmpty()) {
        return error;
    }
    BackupPair p;
    p.id = id;
    p.localPath = QDir::cleanPath(localPath);
    p.remotePath = remote;
    p.includeSub = options.value(QStringLiteral("includeSub"), true).toBool();
    p.unmeteredOnly = options.value(QStringLiteral("unmeteredOnly"), true).toBool();
    p.skipHidden = options.value(QStringLiteral("skipHidden"), true).toBool();
    p.excludedExt = options.value(QStringLiteral("excludedExt")).toString();
    BackupRepository repo;
    if (id > 0) {
        repo.updatePair(p);
    } else if (repo.addPair(p) == 0) {
        return i18n("The pair could not be saved.");
    }
    Q_EMIT pairsChanged();
    return {};
}

QString BackupController::addPair(const QString &localPath, const QString &remotePath, const QVariantMap &options)
{
    return applyPair(0, localPath, remotePath, options);
}

QString BackupController::updatePair(qint64 id, const QString &localPath, const QString &remotePath, const QVariantMap &options)
{
    return applyPair(id, localPath, remotePath, options);
}

void BackupController::removePair(qint64 id)
{
    if (KidsMode::active()) {
        return;
    }
    BackupRepository().removePair(id);
    Q_EMIT pairsChanged();
}

QVariantList BackupController::log(int limit) const
{
    QVariantList out;
    for (const BackupLogEntry &e : BackupRepository().logEntries(limit)) {
        out.append(QVariantMap{{QStringLiteral("time"), e.tsMs}, {QStringLiteral("file"), e.file}, {QStringLiteral("remotePath"), e.remotePath},
                               {QStringLiteral("ok"), e.ok}, {QStringLiteral("message"), e.message}});
    }
    return out;
}

void BackupController::setConditions(bool onlyOnAc, bool onlyUnmetered)
{
    m_onlyAc = onlyOnAc;
    m_onlyUnmetered = onlyUnmetered;
}

void BackupController::runNow()
{
    if (KidsMode::active()) {
        return;
    }
    if (m_running) {
        return;
    }
    m_running = true;
    m_cancel = false;
    Q_EMIT runningChanged();
    m_watcher.setFuture(QtConcurrent::run([this] {
        Result r;
        auto lock = AnalysisLock::tryAcquire(m_dataDir, QStringLiteral("backup"));
        if (!lock) {
            r.outcome = QStringLiteral("busy");
            return r;
        }
        // "Back up now" is the user's wish: only the explicit settings hold it back
        AnalysisConditions conditions;
        conditions.onlyOnAc = m_onlyAc;
        conditions.onlyUnmetered = m_onlyUnmetered;
        conditions.onAcPower = [] { return PowerState::onAcPower(); };
        conditions.unmetered = [] {
            if (!QNetworkInformation::loadDefaultBackend()) {
                return true;
            }
            return QNetworkInformation::instance()->isMetered() == false;
        };
        const auto s = BackupService::runAll(m_factory, conditions, &m_cancel);
        BackupService::linkUploaded();
        r.uploaded = s.uploaded;
        r.skipped = s.skipped;
        r.failed = s.failed;
        if (s.pairs == 0) {
            r.outcome = QStringLiteral("nothing");
        } else if (s.unauthorized) {
            r.outcome = QStringLiteral("unauthorized");
        } else if (s.offline) {
            r.outcome = QStringLiteral("offline");
        } else if (s.cancelled) {
            r.outcome = QStringLiteral("cancelled");
        } else if (s.paused && s.uploaded == 0 && s.skipped == 0) {
            r.outcome = QStringLiteral("paused");
        } else {
            r.outcome = QStringLiteral("done");
        }
        return r;
    }));
}

void BackupController::stop()
{
    m_cancel = true;
}

bool BackupController::setServiceEnabled(bool on, int intervalMinutes)
{
    bool ok = true;
    if (on) {
        ok = ServiceUnits::install(m_unitDir, {m_exe, intervalMinutes}, ServiceUnits::Kind::Backup) && ServiceUnits::enable(m_runner, ServiceUnits::Kind::Backup);
    } else {
        ServiceUnits::disable(m_runner, ServiceUnits::Kind::Backup);
        ok = ServiceUnits::remove(m_unitDir, ServiceUnits::Kind::Backup);
    }
    refreshService();
    return ok;
}

void BackupController::refreshService()
{
    m_service = ServiceUnits::status(m_unitDir, m_runner, ServiceUnits::Kind::Backup);
    Q_EMIT serviceChanged();
}
