// Implementation of JsonUserPreferencesStore: load, setting an unreadable file aside and the
// key-by-key merge on save.

#include "infra/preferences/JsonUserPreferencesStore.h"

#include "domain/ColumnCatalog.h"
#include "infra/preferences/JsonPersistenceSupport.h"
#include "infra/preferences/UserPreferencesJsonCodec.h"
#include "qt/FilesystemPath.h"

#include <QDateTime>
#include <QJsonDocument>

#include <stdexcept>
#include <system_error>
#include <utility>

namespace ssa::infra::preferences {

    JsonUserPreferencesStore::JsonUserPreferencesStore(std::filesystem::path path)
        : path_(std::move(path)) {}

    ports::UserPreferencesSnapshot
    JsonUserPreferencesStore::load(const std::stop_token stopToken) const {
        json_persistence::throwIfCanceled(stopToken);
        ports::UserPreferencesSnapshot snapshot;
        snapshot.visibleColumns = domain::ColumnCatalog::defaultVisibleKeys();

        if (!std::filesystem::exists(path_)) {
            return snapshot;
        }

        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(
            json_persistence::readBounded(path_, "preferences file", stopToken), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            throw std::runtime_error("invalid preferences json: " + qt::toUtf8(path_));
        }
        auto loaded = UserPreferencesJsonCodec{}.snapshotFromDocument(document);
        const std::scoped_lock lock(baselineMutex_);
        // The file as read: a key this version migrated or bounded differs from it, so the next
        // save writes the migrated value too.
        baseline_ = document.object();
        return loaded;
    }

    std::optional<ports::SetAsidePreferencesFile>
    JsonUserPreferencesStore::setAsideUnreadable() const {
        if (!std::filesystem::exists(path_)) {
            return std::nullopt;
        }
        // Preferences written by a newer version are readable, just not by this build: they
        // stay in place and startup keeps failing (contract cmake/RunStartupFailureSmoke.cmake).
        const auto document =
            QJsonDocument::fromJson(json_persistence::readBounded(path_, "preferences file", {}));
        if (const auto version = document.object().value("schema_version");
            version.isDouble() &&
            version.toDouble() > ports::kCurrentUserPreferencesSchemaVersion) {
            return std::nullopt;
        }
        auto keptAs = path_;
        keptAs +=
            ".invalido-" +
            QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")).toStdString();
        // Throws when the move fails: the file must not be overwritten by the defaults.
        std::filesystem::rename(path_, keptAs);
        return ports::SetAsidePreferencesFile{path_, keptAs};
    }

    void JsonUserPreferencesStore::save(const ports::UserPreferencesSnapshot& snapshot,
                                        const std::stop_token stopToken) const {
        json_persistence::throwIfCanceled(stopToken);
        std::error_code error;
        std::filesystem::create_directories(path_.parent_path(), error);
        if (error) {
            throw std::runtime_error("cannot create preferences directory: " + error.message());
        }

        const auto written = UserPreferencesJsonCodec{}.documentFromSnapshot(snapshot).object();
        const std::scoped_lock lock(baselineMutex_);
        // Another window may have saved since this one read: keep the file and replace only the
        // keys this window changed. A missing or unreadable file gets the whole snapshot.
        QJsonObject merged = written;
        if (!baseline_.isEmpty() && std::filesystem::exists(path_)) {
            const auto current = QJsonDocument::fromJson(
                json_persistence::readBounded(path_, "preferences file", stopToken));
            if (current.isObject()) {
                merged = current.object();
                for (auto value = written.begin(); value != written.end(); ++value) {
                    if (baseline_.value(value.key()) != *value) {
                        merged.insert(value.key(), *value);
                    }
                }
            }
        }
        json_persistence::writeAtomically(path_,
                                          QJsonDocument(merged).toJson(QJsonDocument::Compact),
                                          "preferences file", stopToken);
        baseline_ = written;
    }

} // namespace ssa::infra::preferences
