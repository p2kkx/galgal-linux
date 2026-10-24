#pragma once

#include <atomic>

// "Write now": the automatic results (AUTO tags with confidence, face names) go into the files themselves, so that other
// programs and the phone app see them. Only local pictures in formats that can carry XMP; never on its own, only on request.
namespace AnalysisExport {
struct Counts {
    int written = 0; // files changed
    int skipped = 0; // nothing to write, or a format without XMP (counted once per kind)
    int failed = 0;  // folder or file not writable, or the write failed
};
// OCR text has no standard XMP field and stays in the database.
Counts writeNow(bool tags, bool faces, std::atomic_bool *cancel = nullptr);
}
