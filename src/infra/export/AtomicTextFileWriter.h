// AtomicTextFileWriter: the text file writer of the reports and exports chosen in QML and of the
// chart image export. Moved from presentation/TextFileWriter.h (review 2026-12-13: the view
// models wrote the files themselves; persistence belongs to infra).
#pragma once

#include "ports/ITextFileWriter.h"
#include "qt/FilesystemPath.h"

#include <QSaveFile>

namespace ssa::infra::exporting {

    class AtomicTextFileWriter final : public ports::ITextFileWriter {
      public:
        // Writes UTF-8 text through a temporary file, so a failed write never leaves a partial
        // file.
        [[nodiscard]] bool writeText(const std::filesystem::path& path,
                                     const std::string_view utf8) const override {
            const auto name = qt::toQString(path);
            if (name.trimmed().isEmpty()) {
                return false;
            }
            QSaveFile file(name);
            file.setDirectWriteFallback(false);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                return false;
            }
            const auto size = static_cast<qint64>(utf8.size());
            if (file.write(utf8.data(), size) != size) {
                file.cancelWriting();
                return false;
            }
            return file.commit();
        }
    };

} // namespace ssa::infra::exporting
