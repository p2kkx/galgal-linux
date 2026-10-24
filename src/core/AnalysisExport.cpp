#include "AnalysisExport.h"

#include "FaceRepository.h"
#include "MediaRepository.h"
#include "TagRepository.h"
#include "XmpTags.h"

namespace {
void count(AnalysisExport::Counts &c, XmpWriteResult r)
{
    switch (r) {
    case XmpWriteResult::Ok:
        ++c.written;
        break;
    case XmpWriteResult::Unsupported:
        ++c.skipped;
        break;
    case XmpWriteResult::ReadOnly:
    case XmpWriteResult::Failed:
        ++c.failed;
        break;
    }
}
}

AnalysisExport::Counts AnalysisExport::writeNow(bool tags, bool faces, std::atomic_bool *cancel)
{
    Counts c;
    if (!tags && !faces) {
        return c;
    }
    TagRepository tagRepo;
    FaceRepository faceRepo;
    for (const MediaRecord &r : MediaRepository().list(SortMode::Name, MediaFilter{})) {
        if (cancel && cancel->load()) {
            break;
        }
        if (r.source == 1 || r.type != MediaType::Photo) {
            continue; // cloud-only: no local file
        }
        if (tags) {
            QList<XmpGalgalTag> autos;
            for (const MediaTag &t : tagRepo.tagsOf(r.id)) {
                if (t.source == TagSource::Auto && t.confidence) {
                    autos.append({t.name, t.confidence, t.appVersion});
                }
            }
            if (!autos.isEmpty()) {
                count(c, XmpTags::writeAuto(r.path, autos, QString()));
            }
        }
        if (faces) {
            QList<FaceRegion> named;
            for (const FaceRecord &f : faceRepo.facesOf(r.id)) {
                const auto p = f.personId > 0 ? faceRepo.person(f.personId) : std::nullopt;
                if (p && !p->name.isEmpty()) {
                    named.append({p->name, f.box});
                }
            }
            if (!named.isEmpty()) {
                count(c, XmpTags::writeFaceNames(r.path, named));
            }
        }
    }
    return c;
}
