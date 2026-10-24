#include "FaceClustering.h"

#include <QHash>
#include <QSet>
#include <algorithm>

#include "AnalysisSteps.h"
#include "FaceRepository.h"

namespace {
// float noise must not push a vector that sits exactly on the threshold below it
constexpr double kEpsilon = 1e-6;
}

FaceClustering::FaceClustering(FaceRepository &repo, double threshold)
    : m_repo(repo)
    , m_threshold(threshold)
{
}

qint64 FaceClustering::assign(qint64 faceId, const QVector<float> &embedding, const QString &version)
{
    QVector<float> e = embedding;
    if (!FaceMath::l2Normalize(e)) {
        return 0;
    }
    qint64 best = 0;
    double bestSim = -2;
    for (const PersonInfo &p : m_repo.persons()) {
        if (p.embeddingVersion != version || p.embedding.isEmpty()) {
            continue;
        }
        const double sim = FaceMath::cosine(e, FaceMath::fromBytes(p.embedding));
        if (sim > bestSim) {
            bestSim = sim;
            best = p.id;
        }
    }
    if (best == 0 || bestSim + kEpsilon < m_threshold) {
        best = m_repo.createPerson(version);
        m_repo.setPersonEmbedding(best, FaceMath::toBytes(e), version);
    }
    m_repo.assignFace(faceId, best);
    updateRepresentative(best, version);
    return best;
}

void FaceClustering::updateRepresentative(qint64 personId, const QString &version)
{
    QVector<float> sum;
    for (const FaceRecord &f : m_repo.facesOfPerson(personId)) {
        const QVector<float> v = FaceMath::fromBytes(f.embedding);
        if (f.version != version || v.isEmpty()) {
            continue;
        }
        if (sum.isEmpty()) {
            sum = v;
        } else if (sum.size() == v.size()) {
            for (qsizetype i = 0; i < v.size(); ++i) {
                sum[i] += v[i];
            }
        }
    }
    if (FaceMath::l2Normalize(sum)) {
        m_repo.setPersonEmbedding(personId, FaceMath::toBytes(sum), version);
    }
}

void FaceClustering::recluster()
{
    for (const QString &version : m_repo.embeddingVersions()) {
        struct Cluster {
            QVector<float> sum, centroid;
            QList<qint64> faceIds;
        };
        QList<Cluster> clusters;
        QHash<qint64, qint64> oldPerson; // face → person before
        for (const FaceRecord &f : m_repo.allFaces(version)) {
            QVector<float> e = FaceMath::fromBytes(f.embedding);
            if (!FaceMath::l2Normalize(e)) {
                continue;
            }
            oldPerson.insert(f.id, f.personId);
            int best = -1;
            double bestSim = -2;
            for (int i = 0; i < clusters.size(); ++i) {
                const double sim = FaceMath::cosine(e, clusters[i].centroid);
                if (sim > bestSim) {
                    bestSim = sim;
                    best = i;
                }
            }
            if (best < 0 || bestSim + kEpsilon < m_threshold) {
                clusters.append({e, e, {f.id}});
                continue;
            }
            Cluster &c = clusters[best];
            for (qsizetype i = 0; i < e.size(); ++i) {
                c.sum[i] += e[i];
            }
            c.centroid = c.sum;
            FaceMath::l2Normalize(c.centroid);
            c.faceIds << f.id;
        }
        // each cluster takes over the old person it shares most faces with; named people win ties, then the lowest id
        QSet<qint64> claimed;
        QList<qint64> order(clusters.size());
        for (int i = 0; i < clusters.size(); ++i) {
            order[i] = i;
        }
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return clusters[a].faceIds.size() > clusters[b].faceIds.size(); });
        for (const qint64 ci : std::as_const(order)) {
            Cluster &c = clusters[ci];
            QHash<qint64, int> overlap;
            for (const qint64 fid : std::as_const(c.faceIds)) {
                const qint64 p = oldPerson.value(fid);
                if (p > 0 && !claimed.contains(p)) {
                    overlap[p]++;
                }
            }
            qint64 owner = 0;
            int bestCount = 0;
            bool bestNamed = false;
            for (auto it = overlap.cbegin(); it != overlap.cend(); ++it) {
                const bool named = m_repo.person(it.key()) && !m_repo.person(it.key())->name.isEmpty();
                const bool better = it.value() > bestCount || (it.value() == bestCount && ((named && !bestNamed) || (named == bestNamed && it.key() < owner)));
                if (better) {
                    owner = it.key();
                    bestCount = it.value();
                    bestNamed = named;
                }
            }
            if (owner == 0) {
                owner = m_repo.createPerson(version);
            }
            claimed.insert(owner);
            for (const qint64 fid : std::as_const(c.faceIds)) {
                m_repo.assignFace(fid, owner);
            }
            m_repo.setPersonEmbedding(owner, FaceMath::toBytes(c.centroid), version);
        }
    }
    m_repo.removeOrphanPersons();
}
