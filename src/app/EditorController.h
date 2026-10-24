#pragma once

#include <QImage>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QVariantList>
#include <memory>
#include <optional>

#include "ImageEditor.h"

// QML bridge for the photo editor. Coordinates handed in by QML are fractions (0…1): "source" fractions refer to the
// upright, uncropped, unrotated original; "view" fractions to what the canvas shows (rotated, cropped unless
// showFull is set for the crop tool). viewToSource() converts between them.
class EditorController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(qint64 mediaId READ mediaId NOTIFY loadedChanged)
    Q_PROPERTY(QString path READ path NOTIFY loadedChanged)
    Q_PROPERTY(bool canReplaceOriginal READ canReplaceOriginal NOTIFY loadedChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY stateChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY stateChanged)
    Q_PROPERTY(int revision READ revision NOTIFY stateChanged)
    Q_PROPERTY(int rotation READ rotation NOTIFY stateChanged)
    Q_PROPERTY(double brightness READ brightness NOTIFY stateChanged)
    Q_PROPERTY(double contrast READ contrast NOTIFY stateChanged)
    Q_PROPERTY(double saturation READ saturation NOTIFY stateChanged)
    Q_PROPERTY(int preset READ preset NOTIFY stateChanged)
    Q_PROPERTY(QSize sourceSize READ sourceSize NOTIFY loadedChanged)
    Q_PROPERTY(QSize outputSize READ outputSize NOTIFY stateChanged)
    Q_PROPERTY(bool showFull READ showFull WRITE setShowFull NOTIFY stateChanged)

public:
    explicit EditorController(QObject *parent = nullptr);
    ~EditorController() override;

    // The controller whose preview image://editor serves (the most recently created one).
    static EditorController *current() { return s_current; }

    bool loaded() const { return m_editor != nullptr; }
    bool busy() const { return m_loading || m_saving; }
    qint64 mediaId() const { return m_mediaId; }
    QString path() const { return m_path; }
    bool canReplaceOriginal() const;
    bool canUndo() const { return m_editor && !busy() && m_editor->canUndo(); }
    bool canRedo() const { return m_editor && !busy() && m_editor->canRedo(); }
    bool dirty() const { return m_editor && m_editor->state() != m_savedState; }
    int revision() const { return m_revision; }
    int rotation() const { return m_editor ? m_editor->state().rotation : 0; }
    double brightness() const { return m_editor ? m_editor->state().brightness : 0; }
    double contrast() const { return m_editor ? m_editor->state().contrast : 0; }
    double saturation() const { return m_editor ? m_editor->state().saturation : 0; }
    int preset() const { return m_editor ? static_cast<int>(m_editor->state().preset) : 0; }
    QSize sourceSize() const { return m_editor ? m_editor->source().size() : QSize(); }
    QSize outputSize() const;
    bool showFull() const { return m_showFull; }
    void setShowFull(bool on);
    const ImageEditor *editor() const { return m_editor.get(); }

    Q_INVOKABLE void load(qint64 mediaId);
    Q_INVOKABLE void setCrop(const QRectF &sourceFraction);
    Q_INVOKABLE void rotate(bool clockwise);
    // `gesture` ≠ 0: calls with the same id (one slider drag) change a single undo step.
    Q_INVOKABLE void setAdjust(double brightness, double contrast, double saturation, int gesture = 0);
    Q_INVOKABLE void setPreset(int preset);
    // points: source fractions; width: fraction of the longer source edge
    Q_INVOKABLE void addStroke(const QColor &color, double width, const QVariantList &points);
    Q_INVOKABLE void addPixelate(const QRectF &sourceFraction);
    // Shows a pixelated rectangle in the preview without touching the history (drag preview).
    Q_INVOKABLE void setPixelatePreview(const QRectF &sourceFraction);
    Q_INVOKABLE void clearPixelatePreview();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void save(bool replaceOriginal);

    Q_INVOKABLE QPointF viewToSource(const QPointF &view, bool ignoreCrop) const;
    Q_INVOKABLE QRectF viewToSourceRect(const QRectF &view, bool ignoreCrop) const;
    // The current crop as a rectangle of the full (rotated) view, for the crop tool's overlay.
    Q_INVOKABLE QRectF cropInView() const;

    // What image://editor shows.
    QImage preview(int maxEdge) const;

Q_SIGNALS:
    void loadedChanged();
    void busyChanged();
    void stateChanged();
    void saved(const QString &path);
    void failed(const QString &message);

private:
    void commit(const EditState &state);
    void changed();
    QRect toPixels(const QRectF &fraction) const;
    EditState previewState() const;

    static EditorController *s_current;

    std::shared_ptr<ImageEditor> m_editor;
    EditState m_savedState;
    QString m_path;
    qint64 m_mediaId = 0;
    int m_revision = 0;
    int m_loadToken = 0;
    int m_gesture = 0;
    bool m_loading = false;
    bool m_saving = false;
    bool m_showFull = false;
    std::optional<QRect> m_pixelatePreview;
};
