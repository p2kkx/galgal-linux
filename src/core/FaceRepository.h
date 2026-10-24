#pragma once

#include <QByteArray>
#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <optional>

struct FaceRecord {
    qint64 id = 0, mediaId = 0, personId = 0; // personId 0 = not assigned
    QRectF box;                               // fractions of the upright picture (0…1)
    double confidence = 0;
    QByteArray embedding;                     // float32 vector, L2 normalised
    QString version;                          // embedding model + version, vectors of different versions never mix
};

struct PersonInfo {
    qint64 id = 0;
    QString name; // empty = unknown
    int faceCount = 0;
    int imageCount = 0;
    qint64 coverFaceId = 0, coverMediaId = 0; // the biggest, most confident face (ties: the lowest id)
    QByteArray embedding;                     // representative vector (see FaceClustering)
    QString embeddingVersion;
};

// Faces and the persons they belong to. A person is a cluster of faces; the name is optional.
class FaceRepository
{
public:
    struct RenameResult {
        enum Kind { Renamed, WouldMerge, Invalid } kind = Invalid;
        qint64 otherId = 0; // WouldMerge: the person that already has this name (case ignored)
    };

    QList<qint64> addFaces(qint64 mediaId, const QList<FaceRecord> &faces);
    QList<FaceRecord> facesOf(qint64 mediaId) const;
    void clearFacesOf(qint64 mediaId); // persons that lose their last face stay until removeOrphanPersons()

    qint64 createPerson(const QString &embeddingVersion);
    void assignFace(qint64 faceId, qint64 personId);
    void setPersonEmbedding(qint64 personId, const QByteArray &embedding, const QString &version);
    QList<FaceRecord> facesOfPerson(qint64 personId) const;
    QList<FaceRecord> allFaces(const QString &version) const; // with an embedding of exactly this version, by id
    QStringList embeddingVersions() const;

    QList<PersonInfo> persons() const; // named ones first (ignoring case), then unknown ones by id
    std::optional<PersonInfo> person(qint64 personId) const;
    QStringList personNamesOf(qint64 mediaId) const;
    QList<qint64> mediaOfPerson(qint64 personId) const;

    // Trims; empty = Invalid; a name another person already has (case ignored) = WouldMerge and nothing is renamed.
    RenameResult rename(qint64 personId, const QString &name);
    // Moves every face of `from` to `into` (which keeps its name) and removes `from`. No-op for the same or a missing person.
    void merge(qint64 from, qint64 into);
    int removeOrphanPersons();
};
