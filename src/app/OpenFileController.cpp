#include "OpenFileController.h"

#include "OpenFile.h"

QVariantMap OpenFileController::open(const QString &path)
{
    const auto o = OpenFile::prepare(path);
    return {{QStringLiteral("mediaId"), o.mediaId}, {QStringLiteral("known"), o.known}, {QStringLiteral("folder"), o.folder}, {QStringLiteral("error"), o.error}};
}

void OpenFileController::clearTemporary()
{
    OpenFile::clearExternal();
}
