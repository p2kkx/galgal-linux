#include "KidsMode.h"
#include "EditorController.h"

#include <KLocalizedString>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <cmath>

#include "EditSaver.h"
#include "MediaRepository.h"
#include "XmpTags.h"

EditorController *EditorController::s_current = nullptr;

EditorController::EditorController(QObject *parent)
    : QObject(parent)
{
    s_current = this;
}

EditorController::~EditorController()
{
    if (s_current == this) {
        s_current = nullptr;
    }
}

bool EditorController::canReplaceOriginal() const
{
    return !m_path.isEmpty() && XmpTags::supportsWriting(m_path); // same formats as EditSaver can write
}

QSize EditorController::outputSize() const
{
    if (!m_editor) {
        return {};
    }
    const EditState &s = m_editor->state();
    const QSize size = s.crop.isNull() ? m_editor->source().size() : s.crop.size();
    return s.rotation % 180 == 0 ? size : size.transposed();
}

void EditorController::setShowFull(bool on)
{
    if (on != m_showFull) {
        m_showFull = on;
        changed();
    }
}

void EditorController::changed()
{
    ++m_revision;
    Q_EMIT stateChanged();
}

void EditorController::commit(const EditState &state)
{
    if (!m_editor || busy()) {
        return;
    }
    m_gesture = 0;
    m_pixelatePreview.reset();
    m_editor->commit(state);
    changed();
}

QRect EditorController::toPixels(const QRectF &f) const
{
    const QSize s = m_editor->source().size();
    return QRect(int(std::lround(f.x() * s.width())), int(std::lround(f.y() * s.height())), int(std::lround(f.width() * s.width())),
                 int(std::lround(f.height() * s.height())));
}

void EditorController::load(qint64 mediaId)
{
    const auto record = MediaRepository().get(mediaId);
    if (!record) {
        Q_EMIT failed(i18n("The photo is no longer in the library."));
        return;
    }
    const int token = ++m_loadToken;
    m_loading = true;
    Q_EMIT busyChanged();
    const QString path = record->path;
    auto *watcher = new QFutureWatcher<QPair<std::optional<QImage>, QString>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, token, mediaId, path] {
        const auto result = watcher->result();
        watcher->deleteLater();
        if (token != m_loadToken) {
            return; // a newer load replaced this one
        }
        m_loading = false;
        Q_EMIT busyChanged();
        if (!result.first) {
            Q_EMIT failed(i18n("The photo cannot be edited: %1", result.second));
            return;
        }
        m_editor = std::make_shared<ImageEditor>(*result.first);
        m_savedState = EditState{};
        m_path = path;
        m_mediaId = mediaId;
        m_gesture = 0;
        m_pixelatePreview.reset();
        Q_EMIT loadedChanged();
        changed();
    });
    watcher->setFuture(QtConcurrent::run([path] {
        QString error;
        auto image = ImageEditor::loadUpright(path, &error);
        return QPair<std::optional<QImage>, QString>(std::move(image), error);
    }));
}

void EditorController::setCrop(const QRectF &sourceFraction)
{
    if (!m_editor) {
        return;
    }
    EditState s = m_editor->state();
    s.crop = toPixels(sourceFraction);
    commit(s);
}

void EditorController::rotate(bool clockwise)
{
    if (!m_editor) {
        return;
    }
    EditState s = m_editor->state();
    s.rotation += clockwise ? 90 : 270;
    commit(s);
}

void EditorController::setAdjust(double brightness, double contrast, double saturation, int gesture)
{
    if (!m_editor || busy()) {
        return;
    }
    EditState s = m_editor->state();
    s.brightness = brightness;
    s.contrast = contrast;
    s.saturation = saturation;
    if (gesture != 0 && gesture == m_gesture) {
        m_editor->amend(s);
    } else {
        const EditState before = m_editor->state();
        m_editor->commit(s);
        m_gesture = m_editor->state() != before ? gesture : 0; // only a real step can be amended by the next tick
    }
    changed();
}

void EditorController::setPreset(int preset)
{
    if (!m_editor || preset < 0 || preset > static_cast<int>(EditPreset::Sepia)) {
        return;
    }
    EditState s = m_editor->state();
    s.preset = static_cast<EditPreset>(preset);
    commit(s);
}

void EditorController::addStroke(const QColor &color, double width, const QVariantList &points)
{
    if (!m_editor || points.isEmpty()) {
        return;
    }
    const QSize src = m_editor->source().size();
    Stroke stroke;
    stroke.color = color;
    stroke.width = width * std::max(src.width(), src.height());
    for (const QVariant &p : points) {
        const QPointF f = p.toPointF();
        stroke.points.append(QPointF(f.x() * src.width(), f.y() * src.height()));
    }
    EditState s = m_editor->state();
    s.strokes.append(stroke);
    commit(s);
}

void EditorController::addPixelate(const QRectF &sourceFraction)
{
    if (!m_editor) {
        return;
    }
    const QRect r = toPixels(sourceFraction.normalized()) & m_editor->source().rect();
    if (r.isEmpty()) {
        return;
    }
    EditState s = m_editor->state();
    s.pixelate.append(r);
    commit(s);
}

void EditorController::setPixelatePreview(const QRectF &sourceFraction)
{
    if (!m_editor) {
        return;
    }
    m_pixelatePreview = toPixels(sourceFraction.normalized()) & m_editor->source().rect();
    changed();
}

void EditorController::clearPixelatePreview()
{
    if (m_pixelatePreview) {
        m_pixelatePreview.reset();
        changed();
    }
}

void EditorController::undo()
{
    if (canUndo()) {
        m_gesture = 0;
        m_editor->undo();
        changed();
    }
}

void EditorController::redo()
{
    if (canRedo()) {
        m_gesture = 0;
        m_editor->redo();
        changed();
    }
}

void EditorController::save(bool replaceOriginal)
{
    if (KidsMode::active()) {
        return;
    }
    if (!m_editor) {
        Q_EMIT failed(i18n("There is no photo to save."));
        return;
    }
    if (busy()) {
        return;
    }
    m_saving = true;
    Q_EMIT busyChanged();
    Q_EMIT stateChanged(); // canUndo/canRedo depend on busy
    const auto editor = m_editor;
    const EditState state = editor->state();
    const QString path = m_path;
    auto *watcher = new QFutureWatcher<SaveResult>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, state, editor] {
        const SaveResult r = watcher->result();
        watcher->deleteLater();
        m_saving = false;
        Q_EMIT busyChanged();
        Q_EMIT stateChanged();
        if (editor != m_editor) {
            return; // another photo was loaded meanwhile
        }
        switch (r.status) {
        case SaveResult::Ok:
            if (r.path == m_path) {
                m_savedState = state; // the original now contains this state
            }
            changed();
            Q_EMIT saved(r.path);
            break;
        case SaveResult::ReadOnly:
            Q_EMIT failed(i18n("The file is write-protected. Save a copy instead."));
            break;
        case SaveResult::Unsupported:
            Q_EMIT failed(i18n("This format cannot be replaced. Save a copy instead."));
            break;
        case SaveResult::Failed:
            Q_EMIT failed(i18n("Saving failed: %1", r.error));
            break;
        }
    });
    watcher->setFuture(QtConcurrent::run([editor, state, path, replaceOriginal] {
        return saveEdited(path, editor->renderState(state, 0), replaceOriginal ? SaveMode::ReplaceOriginal : SaveMode::SaveCopy);
    }));
}

QPointF EditorController::viewToSource(const QPointF &view, bool ignoreCrop) const
{
    if (!m_editor) {
        return view;
    }
    const EditState &s = m_editor->state();
    const double u = view.x(), v = view.y();
    double a = u, b = v; // fractions of the unrotated image
    switch (s.rotation) {
    case 90:
        a = v;
        b = 1 - u;
        break;
    case 180:
        a = 1 - u;
        b = 1 - v;
        break;
    case 270:
        a = 1 - v;
        b = u;
        break;
    default:
        break;
    }
    if (ignoreCrop || s.crop.isNull()) {
        return QPointF(a, b);
    }
    const QSize src = m_editor->source().size();
    return QPointF((s.crop.x() + a * s.crop.width()) / src.width(), (s.crop.y() + b * s.crop.height()) / src.height());
}

QRectF EditorController::viewToSourceRect(const QRectF &view, bool ignoreCrop) const
{
    return QRectF(viewToSource(view.topLeft(), ignoreCrop), viewToSource(view.bottomRight(), ignoreCrop)).normalized();
}

QRectF EditorController::cropInView() const
{
    if (!m_editor) {
        return QRectF(0, 0, 1, 1);
    }
    const EditState &s = m_editor->state();
    const QSize src = m_editor->source().size();
    const QRectF c = s.crop.isNull() ? QRectF(0, 0, 1, 1)
                                     : QRectF(double(s.crop.x()) / src.width(), double(s.crop.y()) / src.height(),
                                              double(s.crop.width()) / src.width(), double(s.crop.height()) / src.height());
    const auto forward = [&s](const QPointF &p) {
        switch (s.rotation) {
        case 90:
            return QPointF(1 - p.y(), p.x());
        case 180:
            return QPointF(1 - p.x(), 1 - p.y());
        case 270:
            return QPointF(p.y(), 1 - p.x());
        default:
            return p;
        }
    };
    return QRectF(forward(c.topLeft()), forward(c.bottomRight())).normalized();
}

EditState EditorController::previewState() const
{
    EditState s = m_editor->state();
    if (m_showFull) {
        s.crop = QRect();
    }
    if (m_pixelatePreview && !m_pixelatePreview->isEmpty()) {
        s.pixelate.append(*m_pixelatePreview);
    }
    return s;
}

QImage EditorController::preview(int maxEdge) const
{
    return m_editor ? m_editor->renderState(previewState(), maxEdge) : QImage();
}
