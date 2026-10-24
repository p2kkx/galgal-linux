#pragma once

#include <QColor>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QRect>
#include <optional>

enum class EditPreset { Original, Warm, Cool, Vivid, BlackWhite, Sepia };

struct Stroke {
    QColor color;
    double width = 1;
    QList<QPointF> points;
    bool operator==(const Stroke &) const = default;
};

// All coordinates are source pixels of the upright loaded image.
struct EditState {
    QRect crop;      // null = whole image
    int rotation = 0; // 0/90/180/270 clockwise, applied last
    double brightness = 0, contrast = 0, saturation = 0; // -1 … 1
    EditPreset preset = EditPreset::Original;
    QList<Stroke> strokes;
    QList<QRect> pixelate;
    bool operator==(const EditState &) const = default;
};

// Edit pipeline (fixed order): pixelate → preset → brightness/contrast/saturation → pen → crop → rotation.
class ImageEditor
{
public:
    explicit ImageEditor(const QImage &upright);

    // Loads in full resolution with EXIF/XMP orientation applied; nullopt (and a readable `error`) if the file is
    // unreadable or too large to edit.
    static std::optional<QImage> loadUpright(const QString &path, QString *error);

    const QImage &source() const { return m_source; }
    const EditState &state() const { return m_undo.last(); }
    // New undo step; clears redo; identical states are ignored.
    void commit(const EditState &state);
    bool canUndo() const { return m_undo.size() > 1; }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void undo();
    void redo();
    // maxEdge 0 = original resolution; otherwise the longer edge of the result is at most maxEdge.
    QImage render(int maxEdge = 0) const;

private:
    QImage m_source;
    QList<EditState> m_undo; // m_undo.last() is the current state
    QList<EditState> m_redo;
};
