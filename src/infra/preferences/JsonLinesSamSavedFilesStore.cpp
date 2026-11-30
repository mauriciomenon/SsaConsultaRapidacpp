// Implementation of JsonLinesSamSavedFilesStore: one compact JSON object per appended line.

#include "infra/preferences/JsonLinesSamSavedFilesStore.h"

#include "qt/FilesystemPath.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <stdexcept>
#include <utility>

namespace ssa::infra::preferences {

    JsonLinesSamSavedFilesStore::JsonLinesSamSavedFilesStore(std::filesystem::path file)
        : file_(std::move(file)) {}

    void JsonLinesSamSavedFilesStore::append(const ports::SamSavedFile& file) {
        const QJsonObject line{
            {"saved_at", QString::fromStdString(file.savedAt)},
            {"kind", QString::fromStdString(file.kind)},
            {"source_url", QString::fromStdString(file.sourceUrl)},
            {"file_path", QString::fromStdString(file.filePath)},
        };
        QFile output{ssa::qt::toQString(file_)};
        if (!output.open(QIODevice::WriteOnly | QIODevice::Append)) {
            throw std::runtime_error("cannot open " + ssa::qt::toUtf8(file_) + ": " +
                                     output.errorString().toStdString());
        }
        const QByteArray bytes = QJsonDocument{line}.toJson(QJsonDocument::Compact) + '\n';
        if (output.write(bytes) != bytes.size() || !output.flush()) {
            throw std::runtime_error("cannot write " + ssa::qt::toUtf8(file_) + ": " +
                                     output.errorString().toStdString());
        }
    }

} // namespace ssa::infra::preferences
