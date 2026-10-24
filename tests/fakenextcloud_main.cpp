// Manual testing helper (not a test): serves a few pictures from an in-process fake Nextcloud.
// Usage: fakenextcloud_server  → prints the URL; user "alice", password "secret".
#include <QBuffer>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <cstdio>

#include "FakeNextcloud.h"

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    FakeNextcloud nc;
    for (int i = 0; i < 6; ++i) {
        QImage img(600, 400, QImage::Format_RGB32);
        img.fill(QColor::fromHsv(i * 55, 180, 200));
        QByteArray bytes;
        QBuffer b(&bytes);
        b.open(QIODevice::WriteOnly);
        img.save(&b, "JPEG", 85);
        nc.putFile(QStringLiteral("/Photos/%1/img%2.jpg").arg(i < 3 ? QStringLiteral("Holiday") : QStringLiteral("Family")).arg(i), bytes);
    }
    std::printf("%s\n", qPrintable(nc.url()));
    std::fflush(stdout);
    return app.exec();
}
