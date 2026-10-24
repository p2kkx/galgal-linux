#pragma once

#include <QString>
#include <QVector>

class FaceRepository;

// Groups faces into persons by cosine similarity of their embeddings. Faces of different embedding versions never mix.
class FaceClustering
{
public:
    explicit FaceClustering(FaceRepository &repo, double threshold = 0.363);

    // Puts the face into the most similar person (cosine ≥ threshold) of the same version, else into a new one, and
    // updates that person's representative (normalised mean of its members). 0 for empty or zero embeddings (nothing stored).
    qint64 assign(qint64 faceId, const QVector<float> &embedding, const QString &version);
    // Redistributes all faces per version; every new cluster takes over the person it overlaps most (names stay).
    void recluster();

private:
    void updateRepresentative(qint64 personId, const QString &version);

    FaceRepository &m_repo;
    double m_threshold;
};
