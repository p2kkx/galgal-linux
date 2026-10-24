#pragma once

#include <memory>

#include "AnalysisSteps.h"

// nullptr when Tesseract is not built in or the language data cannot be loaded.
std::unique_ptr<OcrEngine> createOcrEngine(const QString &languages = QStringLiteral("deu+eng"));
