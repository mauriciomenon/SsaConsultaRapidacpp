// Implementation of JsonUserPreferencesStore: load, setting an unreadable file aside, the
// key-by-key merge on save, the backup copy and the reading of another preferences file.

#include "infra/preferences/JsonUserPreferencesStore.h"

#include "infra/preferences/JsonPersistenceSupport.h"
#include "infra/preferences/UserPreferencesJsonCodec.h"
#include "qt/FilesystemPath.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>

#include <stdexcept>
#include <system_error>
#include <utility>

namespace ssa::infra::preferences {

    namespace {

        // The entries of written that differ from baseline replace those of current and the ones
        // this window removed are removed; the entries another window changed meanwhile stay.
        // depth > 0 merges a changed object entry that many levels deeper instead of replacing it.
        QJsonObject mergeEntries(QJsonObject current, const QJsonObject& written,
                                 const QJsonObject& baseline, const int depth = 0) {
            for (auto entry = written.begin(); entry != written.end(); ++entry) {
                const auto before = baseline.value(entry.key());
                if (before == *entry) {
                    continue;
                }
                const auto onDisk = current.value(entry.key());
                if (depth > 0 && entry->isObject() && before.isObject() && onDisk.isObject()) {
                    current.insert(entry.key(), mergeEntries(onDisk.toObject(), entry->toObject(),
                                                             before.toObject(), depth - 1));
                } else {
                    current.insert(entry.key(), *entry);
                }
            }
            for (auto entry = baseline.begin(); entry != baseline.end(); ++entry) {
                if (!written.contains(entry.key())) {
                    current.remove(entry.key());
                }
            }
            return current;
        }

        // Saved filter names are unique (the app refuses a repeated one): the list merges by name.
        QJsonObject savedFiltersByName(const QJsonValue& value) {
            QJsonObject byName;
            const QJsonArray items = value.toArray(); // const: the loop never detaches it (clazy)
            for (const auto& item : items) {
                byName.insert(item.toObject().value(QLatin1StringView{"name"}).toString(), item);
            }
            return byName;
        }

        // Owner 2026-11-30: object values (column widths, column filters, SAM refresh, import
        // execution) and the saved filters merge one level deeper, so two windows that changed
        // different entries of the same key keep both. Keys this version does not write stay.
        QJsonObject mergeChanges(QJsonObject current, const QJsonObject& written,
                                 const QJsonObject& baseline) {
            for (auto value = written.begin(); value != written.end(); ++value) {
                const auto before = baseline.value(value.key());
                const auto onDisk = current.value(value.key());
                if (before == *value) {
                    continue;
                }
                if (value.key() == QLatin1StringView{"saved_filters"} && before.isArray() &&
                    onDisk.isArray()) {
                    const auto byName =
                        mergeEntries(savedFiltersByName(onDisk), savedFiltersByName(*value),
                                     savedFiltersByName(before));
                    // Over the limit the next load would refuse the file: fail this save instead.
                    if (byName.size() > static_cast<qsizetype>(ports::kMaxSavedFilterCount)) {
                        throw std::runtime_error("too many saved filters after merging the "
                                                 "preferences of another window");
                    }
                    QJsonArray filters;
                    for (const auto& item : byName) {
                        filters.append(item);
                    }
                    current.insert(value.key(), filters);
                } else if (value->isObject() && before.isObject() && onDisk.isObject()) {
                    // A user theme merges down to its colors: one the user edits keeps in the
                    // file the keys and colors this version did not read (PR #18 review).
                    const int depth = value.key() == QLatin1StringView{"user_themes"} ? 2 : 0;
                    current.insert(value.key(), mergeEntries(onDisk.toObject(), value->toObject(),
                                                             before.toObject(), depth));
                } else {
                    current.insert(value.key(), *value);
                }
            }
            return current;
        }

        QJsonDocument readDocument(const std::filesystem::path& path,
                                   const std::stop_token& stopToken) {
            QJsonParseError parseError;
            auto document = QJsonDocument::fromJson(
                json_persistence::readBounded(path, "preferences file", stopToken), &parseError);
            if (parseError.error != QJsonParseError::NoError) {
                throw std::runtime_error("invalid preferences json: " + qt::toUtf8(path));
            }
            return document;
        }

        // P146 (n): a lock another window holds and a lock file that cannot be created (no
        // permission, full disk) get their own message; both stop the read, merge or copy.
        void lockPreferencesFile(QLockFile& fileLock, const std::filesystem::path& path) {
            if (json_persistence::tryLockFile(fileLock)) {
                return;
            }
            if (fileLock.error() == QLockFile::LockFailedError) {
                throw std::runtime_error(
                    "Arquivo de prefer\xC3\xAAncias em uso por outra janela: " + qt::toUtf8(path));
            }
            throw std::runtime_error(
                "N\xC3\xA3o foi poss\xC3\xADvel criar a trava do arquivo de prefer\xC3\xAAncias: " +
                qt::toUtf8(path) + ".lock");
        }

    } // namespace

    JsonUserPreferencesStore::JsonUserPreferencesStore(std::filesystem::path path)
        : path_(std::move(path)) {}

    ports::UserPreferencesSnapshot
    JsonUserPreferencesStore::load(const std::stop_token stopToken) const {
        json_persistence::throwIfCanceled(stopToken);
        if (!std::filesystem::exists(path_)) {
            // This window starts from the defaults: a file another window writes later keeps
            // every key this window does not change.
            auto snapshot = ports::defaultUserPreferences();
            const std::scoped_lock lock(baselineMutex_);
            baseline_ = UserPreferencesJsonCodec{}.documentFromSnapshot(snapshot).object();
            return snapshot;
        }

        const auto document = readDocument(path_, stopToken);
        auto loaded = UserPreferencesJsonCodec{}.snapshotFromDocument(document);
        const std::scoped_lock lock(baselineMutex_);
        // The file as read: a key this version migrated or bounded differs from it, so the next
        // save writes the migrated value too.
        baseline_ = document.object();
        // Owner 2026-12-13: except the themes of the user. The baseline holds only the themes
        // read, so a save never takes out of the file one this version could not read (the
        // load names it in the ignored keys); before, the next save deleted it.
        if (baseline_.contains(QLatin1StringView{"user_themes"})) {
            baseline_.insert(QLatin1StringView{"user_themes"},
                             UserPreferencesJsonCodec{}.documentFromSnapshot(loaded).object().value(
                                 QLatin1StringView{"user_themes"}));
        }
        return loaded;
    }

    std::optional<ports::SetAsidePreferencesFile>
    JsonUserPreferencesStore::setAsideUnreadable() const {
        if (!std::filesystem::exists(path_)) {
            return std::nullopt;
        }
        // Preferences written by a newer version are readable, just not by this build: they
        // stay in place and startup keeps failing (contract cmake/RunStartupFailureSmoke.cmake).
        // A file over the size limit is not read for its version: no version writes one
        // (writeAtomically refuses it), and reading it would only fail and leave it in place.
        std::error_code sizeError;
        const auto size = std::filesystem::file_size(path_, sizeError);
        if (sizeError || std::cmp_less_equal(size, json_persistence::kMaxJsonFileBytes)) {
            const auto document = QJsonDocument::fromJson(
                json_persistence::readBounded(path_, "preferences file", {}));
            if (const auto version = document.object().value("schema_version");
                version.isDouble() &&
                version.toDouble() > ports::kCurrentUserPreferencesSchemaVersion) {
                return std::nullopt;
            }
        }
        auto keptAs = path_;
        keptAs +=
            ".invalido-" +
            QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")).toStdString();
        // Throws when the move fails: the file must not be overwritten by the defaults.
        std::filesystem::rename(path_, keptAs);
        return ports::SetAsidePreferencesFile{path_, keptAs};
    }

    std::optional<std::filesystem::path> JsonUserPreferencesStore::backup() const {
        if (!std::filesystem::exists(path_)) {
            return std::nullopt;
        }
        auto copy = path_;
        copy.replace_extension();
        copy +=
            ".backup-" +
            QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")).toStdString();
        copy += path_.extension();
        // The same locks as save(), so the copy never takes a file another window is writing.
        const std::scoped_lock lock(baselineMutex_);
        QLockFile fileLock(qt::toQString(path_) + QStringLiteral(".lock"));
        lockPreferencesFile(fileLock, path_);
        // Throws when the copy exists: a second copy in the same second never replaces the first.
        std::filesystem::copy_file(path_, copy);
        return copy;
    }

    ports::UserPreferencesSnapshot
    JsonUserPreferencesStore::loadFile(const std::filesystem::path& path) const {
        return UserPreferencesJsonCodec{}.snapshotFromDocument(readDocument(path, {}));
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
        // Owner 2026-11-30: two windows (two processes) can save at the same moment; the lock
        // file beside the preferences keeps each read, merge and write whole.
        QLockFile fileLock(qt::toQString(path_) + QStringLiteral(".lock"));
        // Another window holds it only while it reads, merges and writes (milliseconds).
        lockPreferencesFile(fileLock, path_);
        // Another window may have saved since this one read: keep the file and replace only
        // what this window changed. A missing file gets the whole snapshot; an unreadable one
        // is an error, never overwritten.
        QJsonObject merged = written;
        if (std::filesystem::exists(path_)) {
            QJsonParseError parseError;
            const auto current = QJsonDocument::fromJson(
                json_persistence::readBounded(path_, "preferences file", stopToken), &parseError);
            if (parseError.error != QJsonParseError::NoError || !current.isObject()) {
                throw std::runtime_error("invalid preferences json, not overwritten: " +
                                         qt::toUtf8(path_));
            }
            merged = mergeChanges(current.object(), written, baseline_);
        }
        json_persistence::writeAtomically(path_,
                                          QJsonDocument(merged).toJson(QJsonDocument::Compact),
                                          "preferences file", stopToken);
        // What this window wrote, not the merged file: with the merged file a later save of
        // this window would write its own old value back over another window's change
        // (2026-11-30, test "later saves of one window keep a value another window changed").
        baseline_ = written;
    }

} // namespace ssa::infra::preferences
