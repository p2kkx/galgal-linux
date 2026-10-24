#include "AnalysisPipeline.h"

#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <exception>

#include "AnalysisLog.h"
#include "AnalysisState.h"
#include "FaceClustering.h"
#include "FaceRepository.h"
#include "MetadataReader.h"
#include "OnlineFolderRepository.h"
#include "SearchIndex.h"
#include "TagRepository.h"

namespace {
constexpr qint64 kMaxPixels = 100'000'000; // anything bigger is a decompression bomb or not worth the memory
constexpr int kMaxEdge = 3000;
constexpr int kMinFacePixels = 16;

struct Job {
    MediaRecord row;
    bool faces = false, classify = false, ocr = false, gps = false;
    bool needsImage() const { return faces || classify || ocr; }
};
}

AnalysisPipeline::AnalysisPipeline(AnalysisSteps steps, AnalysisOptions options, AnalysisConditions conditions, FileProvider localFileFor, QObject *parent)
    : QObject(parent)
    , m_steps(steps)
    , m_options(std::move(options))
    , m_conditions(std::move(conditions))
    , m_fileFor(std::move(localFileFor))
{
}

AnalysisPipeline::Stats AnalysisPipeline::runOnce(std::atomic_bool *cancel)
{
    Stats stats;
    AnalysisState state;
    AnalysisLog log;
    FaceRepository faceRepo;
    FaceClustering clustering(faceRepo);
    TagRepository tags;
    MediaRepository media;
    SearchIndex index;

    const bool doFaces = m_options.faces && m_steps.detector && m_steps.embedder;
    const bool doClassify = m_options.tags && m_steps.classifier;
    const bool doOcr = m_options.ocr && m_steps.ocr;
    if (!doFaces && !doClassify && !doOcr && !m_options.cloudGps) {
        return stats;
    }

    // cloud rows count only inside folders that opted in
    QStringList mlPrefixes;
    OnlineFolderRepository folders;
    for (const QString &f : folders.mlEnabledFolders()) {
        const QString prefix = OnlineFolderRepository::rowPrefix(f);
        mlPrefixes << prefix + QLatin1Char('/');
    }
    auto inMlFolder = [&](const MediaRecord &r) {
        for (const QString &prefix : std::as_const(mlPrefixes)) {
            if (r.path.startsWith(prefix)) {
                return true;
            }
        }
        return false;
    };

    MediaFilter filter;
    filter.type = MediaType::Photo;
    QList<Job> jobs;
    for (const MediaRecord &r : media.list(SortMode::Name, filter)) {
        if (r.source == 1 && !inMlFolder(r)) {
            continue;
        }
        const qint64 stamp = mediaStamp(r);
        Job j;
        j.row = r;
        j.faces = doFaces && state.isDue(r.id, stamp, AnalysisState::Faces);
        j.classify = doClassify && state.isDue(r.id, stamp, AnalysisState::Classify);
        j.ocr = doOcr && state.isDue(r.id, stamp, AnalysisState::Ocr);
        j.gps = m_options.cloudGps && r.source == 1 && !r.lat && state.isDue(r.id, stamp, AnalysisState::Gps);
        if (j.faces || j.classify || j.ocr || j.gps) {
            jobs << j;
        }
    }

    const int total = jobs.size();
    int done = 0;
    for (int i = 0; i < jobs.size(); ++i) {
        if (cancel && cancel->load()) {
            break;
        }
        if (!m_conditions.allowed()) {
            stats.skipped += total - i;
            break;
        }
        const Job &job = jobs[i];
        const MediaRecord &row = job.row;
        const qint64 stamp = mediaStamp(row);
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        auto markAll = [&] {
            if (job.faces) {
                state.markDone(row.id, stamp, AnalysisState::Faces, now);
            }
            if (job.classify) {
                state.markDone(row.id, stamp, AnalysisState::Classify, now);
            }
            if (job.ocr) {
                state.markDone(row.id, stamp, AnalysisState::Ocr, now);
            }
            if (job.gps) {
                state.markDone(row.id, stamp, AnalysisState::Gps, now);
            }
        };
        auto fail = [&](const QString &what) {
            log.add(QStringLiteral("%1: %2").arg(row.name, what), row.id);
            markAll(); // not retried until the file changes
            ++stats.failed;
            Q_EMIT progress(++done, total);
        };

        QString file = row.path;
        if (row.source == 1) {
            const std::optional<QString> local = m_fileFor ? m_fileFor(row) : std::nullopt;
            if (!local || !QFileInfo::exists(*local)) {
                ++stats.skipped; // offline or not downloadable now: try again next run
                Q_EMIT progress(++done, total);
                continue;
            }
            file = *local;
        } else if (!QFileInfo::exists(file)) {
            fail(QStringLiteral("file not found"));
            continue;
        }

        QImage image;
        if (job.needsImage()) {
            QImageReader reader(file);
            reader.setAutoTransform(true);
            const QSize size = reader.size();
            if (!size.isValid()) {
                fail(QStringLiteral("cannot read image (%1)").arg(reader.errorString()));
                continue;
            }
            if (qint64(size.width()) * size.height() > kMaxPixels) {
                fail(QStringLiteral("image too large (%1×%2)").arg(size.width()).arg(size.height()));
                continue;
            }
            image = reader.read();
            if (image.isNull()) {
                fail(QStringLiteral("cannot decode image (%1)").arg(reader.errorString()));
                continue;
            }
            if (qMax(image.width(), image.height()) > kMaxEdge) {
                image = image.scaled(kMaxEdge, kMaxEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }

        bool failed = false;
        auto guard = [&](const char *step, AnalysisState::Step which, bool due, auto &&fn) {
            if (!due) {
                return;
            }
            try {
                fn();
            } catch (const std::exception &e) {
                log.add(QStringLiteral("%1: %2 failed: %3").arg(row.name, QString::fromLatin1(step), QString::fromUtf8(e.what())), row.id);
                failed = true;
            } catch (...) {
                log.add(QStringLiteral("%1: %2 failed").arg(row.name, QString::fromLatin1(step)), row.id);
                failed = true;
            }
            state.markDone(row.id, stamp, which, now);
        };

        guard("faces", AnalysisState::Faces, job.faces, [&] {
            faceRepo.clearFacesOf(row.id);
            const QString version = m_steps.embedder->version();
            for (const DetectedFace &d : m_steps.detector->detect(image)) {
                const QRectF px(d.box.x() * image.width(), d.box.y() * image.height(), d.box.width() * image.width(), d.box.height() * image.height());
                const QRectF grown = px.adjusted(-px.width() * 0.2, -px.height() * 0.2, px.width() * 0.2, px.height() * 0.2);
                const QRect crop = grown.toAlignedRect().intersected(image.rect());
                if (crop.width() < kMinFacePixels || crop.height() < kMinFacePixels) {
                    continue;
                }
                const auto emb = m_steps.embedder->embed(image.copy(crop));
                if (!emb) {
                    continue;
                }
                FaceRecord f;
                f.box = d.box;
                f.confidence = d.confidence;
                f.embedding = FaceMath::toBytes(*emb);
                f.version = version;
                const QList<qint64> ids = faceRepo.addFaces(row.id, {f});
                if (!ids.isEmpty() && ids[0] > 0) {
                    clustering.assign(ids[0], *emb, version);
                }
            }
        });
        guard("tags", AnalysisState::Classify, job.classify, [&] {
            QList<MediaTag> out;
            for (const auto &r : m_steps.classifier->classify(image, m_options.maxTags)) {
                if (r.second < m_options.minTagConfidence || out.size() >= m_options.maxTags) {
                    continue;
                }
                MediaTag t;
                t.name = r.first;
                t.source = TagSource::Auto;
                t.confidence = r.second;
                t.appVersion = m_options.classifierModel;
                out << t;
            }
            tags.replaceAuto(row.id, out);
        });
        guard("ocr", AnalysisState::Ocr, job.ocr, [&] { state.setOcrText(row.id, m_steps.ocr->recognize(image)); });
        guard("gps", AnalysisState::Gps, job.gps, [&] {
            const ImageMetadata meta = MetadataReader::read(file);
            if (meta.lat && meta.lon) {
                media.updateGps(row.id, meta.lat, meta.lon);
            }
        });

        index.reindexMedia(row.id);
        if (failed) {
            ++stats.failed;
        } else {
            ++stats.processed;
        }
        Q_EMIT progress(++done, total);
    }
    faceRepo.removeOrphanPersons();
    return stats;
}
