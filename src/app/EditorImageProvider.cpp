#include "EditorImageProvider.h"

#include <algorithm>

#include "EditorController.h"

namespace {
constexpr int kDefaultPreviewEdge = 2048;
}

EditorImageProvider::EditorImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage EditorImageProvider::requestImage(const QString &, QSize *size, const QSize &requestedSize)
{
    const EditorController *editor = EditorController::current();
    if (!editor) {
        return {};
    }
    const int edge = requestedSize.isValid() && !requestedSize.isEmpty() ? std::max(requestedSize.width(), requestedSize.height()) : kDefaultPreviewEdge;
    const QImage image = editor->preview(edge);
    if (size) {
        *size = image.size();
    }
    return image;
}
