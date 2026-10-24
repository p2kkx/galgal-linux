#pragma once

#include <QSqlDatabase>
#include <QString>

// One SQLite (WAL) connection per thread; the database file is chosen once via open().
class Database
{
public:
    static bool open(const QString &path);
    static int schemaVersion();
    static QSqlDatabase connection();
};
