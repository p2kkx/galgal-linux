#pragma once

#include <QQuickImageProvider>

// image://editor/<revision>: the editor's current preview. Synchronous on purpose: the editor state lives on the GUI
// thread and is not protected against concurrent changes.
class EditorImageProvider : public QQuickImageProvider
{
public:
    EditorImageProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
