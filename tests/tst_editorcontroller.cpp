#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "Database.h"
#include "EditorController.h"
#include "ImageEditor.h"
#include "MediaRepository.h"

static QByteArray hash(const QString &p)
{
    QFile f(p);
    f.open(QIODevice::ReadOnly);
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1);
}

class tst_EditorController : public QObject
{
    Q_OBJECT
    QTemporaryDir work;
    int counter = 0;

    // 400x200 PNG registered in a fresh database
    qint64 addImage(const QString &name = "pic.png", const QByteArray &content = {})
    {
        const QString p = work.filePath(QString("%1_%2").arg(++counter).arg(name));
        if (content.isEmpty()) {
            QImage img(400, 200, QImage::Format_RGB32);
            img.fill(QColor(30, 120, 200));
            Q_ASSERT(img.save(p));
        } else {
            QFile f(p);
            f.open(QIODevice::WriteOnly);
            f.write(content);
        }
        MediaRecord r;
        r.path = p;
        r.folder = work.path();
        r.name = QFileInfo(p).fileName();
        r.type = MediaType::Photo;
        return MediaRepository().upsert(r);
    }
    static QString pathOf(qint64 id) { return MediaRepository().get(id)->path; }
    static void loadAndWait(EditorController &c, qint64 id)
    {
        c.load(id);
        QTRY_VERIFY_WITH_TIMEOUT(c.loaded(), 5000);
    }

private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("galgal-linux"); }
    void init() { QVERIFY(Database::open(work.filePath(QString("e%1.db").arg(++counter)))); }

    void loadFailureEmitsMessage()
    {
        EditorController c;
        QSignalSpy failed(&c, &EditorController::failed);
        c.load(addImage("broken.jpg", "garbage"));
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 5000);
        QVERIFY(!failed[0][0].toString().isEmpty());
        QVERIFY(!c.loaded());
        QVERIFY(!c.busy());
        c.load(424242); // unknown medium
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 2, 5000);
    }
    void fractionsMapToSourcePixels()
    {
        EditorController c;
        loadAndWait(c, addImage());
        QCOMPARE(c.sourceSize(), QSize(400, 200));
        c.setCrop(QRectF(0.25, 0.25, 0.5, 0.5));
        QCOMPARE(c.editor()->state().crop, QRect(100, 50, 200, 100));
        QCOMPARE(c.outputSize(), QSize(200, 100));
        c.addPixelate(QRectF(0, 0, 0.5, 0.5));
        QCOMPARE(c.editor()->state().pixelate, QList<QRect>{QRect(0, 0, 200, 100)});
        c.addStroke(QColor("#ff0000"), 0.01, {QPointF(0.5, 0.5), QPointF(1.0, 0.5)});
        const Stroke s = c.editor()->state().strokes[0];
        QCOMPARE(s.points, (QList<QPointF>{QPointF(200, 100), QPointF(400, 100)}));
        QCOMPARE(s.width, 4.0);
        QCOMPARE(s.color, QColor("#ff0000"));
        c.setPreset(5);
        QCOMPARE(c.editor()->state().preset, EditPreset::Sepia);
        QVERIFY(c.canUndo());
        QVERIFY(c.dirty());
    }
    void viewAndSourceCoordinates()
    {
        EditorController c;
        loadAndWait(c, addImage());
        c.setCrop(QRectF(0.5, 0, 0.5, 1)); // right half: 200x200
        QCOMPARE(c.viewToSource(QPointF(0, 0), false), QPointF(0.5, 0));
        QCOMPARE(c.viewToSource(QPointF(1, 1), false), QPointF(1, 1));
        QCOMPARE(c.viewToSource(QPointF(1, 1), true), QPointF(1, 1)); // crop ignored: full image
        QCOMPARE(c.viewToSource(QPointF(0.5, 0.5), true), QPointF(0.5, 0.5));
        c.rotate(true); // 90 clockwise: source top-left corner appears at the top-right
        QCOMPARE(c.viewToSource(QPointF(1, 0), true), QPointF(0, 0));
        QCOMPARE(c.viewToSource(QPointF(1, 1), true), QPointF(1, 0)); // bottom-right of the view = source top-right
        QCOMPARE(c.viewToSource(QPointF(0, 0), true), QPointF(0, 1));
        const QRectF cropView = c.cropInView();
        QCOMPARE(cropView, QRectF(0, 0.5, 1, 0.5)); // right half of the source = lower half of the turned view
        QCOMPARE(c.viewToSourceRect(cropView, true), QRectF(0.5, 0, 0.5, 1));
        c.rotate(false);
        c.rotate(false); // 270
        QCOMPARE(c.viewToSource(QPointF(0, 0), true), QPointF(1, 0));
        QCOMPARE(c.viewToSource(QPointF(1, 1), true), QPointF(0, 1));
    }
    void sliderDragCommitsOneUndoStep()
    {
        EditorController c;
        loadAndWait(c, addImage());
        c.setAdjust(0.1, 0, 0, 1);
        c.setAdjust(0.2, 0, 0, 1);
        c.setAdjust(0.3, 0.1, 0, 1);
        QCOMPARE(c.editor()->state().brightness, 0.3);
        c.setAdjust(0.5, 0.1, 0, 2); // next drag
        c.undo();
        QCOMPARE(c.editor()->state().brightness, 0.3);
        QCOMPARE(c.editor()->state().contrast, 0.1);
        c.undo();
        QCOMPARE(c.editor()->state().brightness, 0.0);
        QVERIFY(!c.canUndo());
    }
    void revisionBumpsOnEveryChange()
    {
        EditorController c;
        loadAndWait(c, addImage());
        const int r0 = c.revision();
        c.rotate(true);
        const int r1 = c.revision();
        QVERIFY(r1 > r0);
        c.undo();
        QVERIFY(c.revision() > r1);
        QCOMPARE(c.preview(100).size(), QSize(100, 50));
    }
    void saveReplaceWritesAndEmitsSaved()
    {
        EditorController c;
        const qint64 id = addImage();
        loadAndWait(c, id);
        c.setCrop(QRectF(0, 0, 0.5, 1));
        QVERIFY(c.dirty());
        QSignalSpy saved(&c, &EditorController::saved);
        QSignalSpy failed(&c, &EditorController::failed);
        c.save(true);
        QVERIFY(c.busy());
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 10000);
        QCOMPARE(failed.size(), 0);
        QCOMPARE(saved[0][0].toString(), pathOf(id));
        QCOMPARE(QImage(pathOf(id)).size(), QSize(200, 200));
        QVERIFY(!c.dirty());
        QVERIFY(!c.busy());
    }
    void saveCopyDoesNotTouchOriginal()
    {
        EditorController c;
        const qint64 id = addImage();
        const QByteArray original = hash(pathOf(id));
        loadAndWait(c, id);
        c.rotate(true);
        QSignalSpy saved(&c, &EditorController::saved);
        c.save(false);
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 10000);
        QVERIFY(saved[0][0].toString().contains("_edit"));
        QCOMPARE(QImage(saved[0][0].toString()).size(), QSize(200, 400));
        QCOMPARE(hash(pathOf(id)), original);
    }
    void undoAfterSaveStillWorks()
    {
        EditorController c;
        loadAndWait(c, addImage());
        c.setCrop(QRectF(0, 0, 0.5, 0.5));
        QSignalSpy saved(&c, &EditorController::saved);
        c.save(true);
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, 10000);
        QVERIFY(!c.dirty());
        QVERIFY(c.canUndo());
        c.undo();
        QVERIFY(c.dirty()); // differs from what is on disk now
        QCOMPARE(c.outputSize(), QSize(400, 200));
        c.redo();
        QVERIFY(!c.dirty());
    }
    void saveWithoutLoadFails()
    {
        EditorController c;
        QSignalSpy failed(&c, &EditorController::failed);
        c.save(true);
        QCOMPARE(failed.size(), 1);
    }
};

QTEST_GUILESS_MAIN(tst_EditorController)
#include "tst_editorcontroller.moc"
