// AtomicTextFileWriter: the text file writer of the reports and exports chosen in QML and of the
// chart image export. Moved from presentation/TextFileWriter.h (review 2026-12-13: the view
// models wrote the files themselves; persistence belongs to infra).
#pragma once

#include "ports/ITextFileWriter.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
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
            const auto size = static_cast<qint64>(utf8.size());
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                file.write(utf8.data(), size) == size && file.commit()) {
                return true;
            }
            // The screen only says that the file was not written (review 2026-12-24).
            qWarning().noquote() << "Text file not written:" << name << file.errorString();
            return false;
        }
    };

} // namespace ssa::infra::exporting
