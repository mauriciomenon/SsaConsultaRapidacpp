// Implementation of ImportFileConsolidator: identity-checked, OS-specific moves and removals
// anchored to the input folder.

#include "infra/import/ImportFileConsolidator.h"

#include "infra/import/CancelableFileCopy.h"
#include "infra/import/ImportPathValidation.h"
#include "qt/FilesystemPath.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QFile>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#include <winternl.h>
#elif defined(__APPLE__) || defined(__linux__)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <linux/fs.h>
#include <sys/syscall.h>
#endif
#endif

namespace ssa::infra::importing {

    namespace {

        constexpr std::size_t kMaxDiagnosticBytes = 4'096;

        void appendDiagnostic(std::string& destination, const std::string_view diagnostic) {
            if (diagnostic.empty() || destination.size() >= kMaxDiagnosticBytes) {
                return;
            }
            if (!destination.empty()) {
                destination += "; ";
            }
            destination.append(diagnostic.substr(
                0, (std::min)(diagnostic.size(), kMaxDiagnosticBytes - destination.size())));
        }

        enum class DirectoryEntryState {
            Missing,
            RegularFile,
            Invalid,
            Error,
        };

#ifdef _WIN32
        class DirectoryHandle final {
          public:
            DirectoryHandle(const std::filesystem::path& path, std::error_code& error)
                : handle_(CreateFileW(path.c_str(), FILE_LIST_DIRECTORY | FILE_TRAVERSE,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr, OPEN_EXISTING,
                                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                                      nullptr)) {
                if (handle_ == INVALID_HANDLE_VALUE) {
                    error = {static_cast<int>(GetLastError()), std::system_category()};
                    return;
                }
                FILE_ATTRIBUTE_TAG_INFO attributes{};
                if (GetFileInformationByHandleEx(handle_, FileAttributeTagInfo, &attributes,
                                                 sizeof(attributes)) == 0) {
                    const auto nativeError = GetLastError();
                    CloseHandle(handle_);
                    handle_ = INVALID_HANDLE_VALUE;
                    error = {static_cast<int>(nativeError), std::system_category()};
                    return;
                }
                if ((attributes.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
                    (attributes.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                    CloseHandle(handle_);
                    handle_ = INVALID_HANDLE_VALUE;
                    error = {static_cast<int>(ERROR_CANT_ACCESS_FILE), std::system_category()};
                    return;
                }
                error.clear();
            }

            ~DirectoryHandle() {
                if (handle_ != INVALID_HANDLE_VALUE) {
                    CloseHandle(handle_);
                }
            }

            DirectoryHandle(const DirectoryHandle&) = delete;
            DirectoryHandle& operator=(const DirectoryHandle&) = delete;

            [[nodiscard]] HANDLE native() const noexcept {
                return handle_;
            }

            [[nodiscard]] bool valid() const noexcept {
                return handle_ != INVALID_HANDLE_VALUE;
            }

          private:
            HANDLE handle_ = INVALID_HANDLE_VALUE;
        };

        std::wstring finalHandlePath(const HANDLE handle, std::error_code& error) {
            const DWORD required = GetFinalPathNameByHandleW(
                handle, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (required == 0) {
                error = {static_cast<int>(GetLastError()), std::system_category()};
                return {};
            }
            std::wstring path(required, L'\0');
            const DWORD written = GetFinalPathNameByHandleW(handle, path.data(), required,
                                                            FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (written == 0 || written >= required) {
                error = {static_cast<int>(GetLastError()), std::system_category()};
                return {};
            }
            path.resize(written);
            error.clear();
            return path;
        }

        bool directoryIsDirectChild(const DirectoryHandle& parent, const DirectoryHandle& child,
                                    const std::filesystem::path&, std::error_code& error) {
            std::error_code parentError;
            const auto parentPath = finalHandlePath(parent.native(), parentError);
            std::error_code childError;
            const auto childPath = finalHandlePath(child.native(), childError);
            if (parentError || childError) {
                error = parentError ? parentError : childError;
                return false;
            }
            if (CompareStringOrdinal(std::filesystem::path{childPath}.parent_path().c_str(), -1,
                                     std::filesystem::path{parentPath}.c_str(), -1,
                                     TRUE) != CSTR_EQUAL) {
                error = std::make_error_code(std::errc::permission_denied);
                return false;
            }
            error.clear();
            return true;
        }

        DirectoryEntryState directoryEntryState(const DirectoryHandle& directory,
                                                const std::filesystem::path& filename,
                                                std::error_code& error) {
            std::array<std::byte, std::size_t{64} * 1024> buffer{};
            auto infoClass = FileIdBothDirectoryRestartInfo;
            const auto& nativeFilename = filename.native();
            for (;;) {
                if (GetFileInformationByHandleEx(directory.native(), infoClass, buffer.data(),
                                                 static_cast<DWORD>(buffer.size())) == 0) {
                    const auto nativeError = GetLastError();
                    if (nativeError == ERROR_NO_MORE_FILES) {
                        error.clear();
                        return DirectoryEntryState::Missing;
                    }
                    error = {static_cast<int>(nativeError), std::system_category()};
                    return DirectoryEntryState::Error;
                }
                auto* entry = reinterpret_cast<FILE_ID_BOTH_DIR_INFO*>(buffer.data());
                for (;;) {
                    const int matches = CompareStringOrdinal(
                        entry->FileName, static_cast<int>(entry->FileNameLength / sizeof(wchar_t)),
                        nativeFilename.c_str(), static_cast<int>(nativeFilename.size()), TRUE);
                    if (matches == CSTR_EQUAL) {
                        error.clear();
                        const DWORD rejected =
                            FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT;
                        return (entry->FileAttributes & rejected) == 0
                                   ? DirectoryEntryState::RegularFile
                                   : DirectoryEntryState::Invalid;
                    }
                    if (entry->NextEntryOffset == 0) {
                        break;
                    }
                    entry = reinterpret_cast<FILE_ID_BOTH_DIR_INFO*>(
                        reinterpret_cast<std::byte*>(entry) + entry->NextEntryOffset);
                }
                infoClass = FileIdBothDirectoryInfo;
            }
        }

        // Closes the source handle on every return, also when a step in between throws (review
        // 2026-12-13: the handle was closed by hand on eight paths).
        struct HandleCloser {
            void operator()(const HANDLE handle) const noexcept {
                CloseHandle(handle);
            }
        };
        using OwnedHandle = std::unique_ptr<void, HandleCloser>;

        // A regular file opened for DELETE whose parent is the anchored directory, or an empty
        // handle with `error` set.
        OwnedHandle openAnchoredSource(const DirectoryHandle& sourceDirectory,
                                       const std::filesystem::path& source,
                                       std::error_code& error) {
            const HANDLE opened =
                CreateFileW(source.c_str(), DELETE | FILE_READ_ATTRIBUTES,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            if (opened == INVALID_HANDLE_VALUE) {
                error = {static_cast<int>(GetLastError()), std::system_category()};
                return {};
            }
            OwnedHandle sourceHandle{opened};
            FILE_ATTRIBUTE_TAG_INFO attributes{};
            if (GetFileInformationByHandleEx(sourceHandle.get(), FileAttributeTagInfo, &attributes,
                                             sizeof(attributes)) == 0) {
                error = {static_cast<int>(GetLastError()), std::system_category()};
                return {};
            }
            if ((attributes.FileAttributes &
                 (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
                error = std::make_error_code(std::errc::permission_denied);
                return {};
            }
            std::error_code parentError;
            const auto sourceParent = finalHandlePath(sourceDirectory.native(), parentError);
            std::error_code sourceError;
            const auto openedSource = finalHandlePath(sourceHandle.get(), sourceError);
            if (parentError || sourceError ||
                CompareStringOrdinal(std::filesystem::path{openedSource}.parent_path().c_str(), -1,
                                     std::filesystem::path{sourceParent}.c_str(), -1,
                                     TRUE) != CSTR_EQUAL) {
                error = parentError   ? parentError
                        : sourceError ? sourceError
                                      : std::make_error_code(std::errc::permission_denied);
                return {};
            }
            error.clear();
            return sourceHandle;
        }

        // `expectedFile` is the "volume:index" part of the planned identity (empty = no check).
        // P63: it is checked on the very handle that deletes, so a workbook swapped in at the
        // path after the identity check is never removed.
        bool removeAnchored(const DirectoryHandle& sourceDirectory,
                            const std::filesystem::path& source,
                            const std::string_view expectedFile, std::error_code& error) {
            const auto sourceHandle = openAnchoredSource(sourceDirectory, source, error);
            if (!sourceHandle) {
                return false;
            }
            if (!expectedFile.empty()) {
                BY_HANDLE_FILE_INFORMATION information{};
                if (GetFileInformationByHandle(sourceHandle.get(), &information) == 0) {
                    error = {static_cast<int>(GetLastError()), std::system_category()};
                    return false;
                }
                const auto index = (static_cast<std::uint64_t>(information.nFileIndexHigh) << 32) |
                                   information.nFileIndexLow;
                if (std::to_string(information.dwVolumeSerialNumber) + ':' +
                        std::to_string(index) !=
                    expectedFile) {
                    error = std::make_error_code(std::errc::operation_not_permitted);
                    return false;
                }
            }
            FILE_DISPOSITION_INFO disposition{TRUE};
            const bool removed = SetFileInformationByHandle(sourceHandle.get(), FileDispositionInfo,
                                                            &disposition, sizeof(disposition)) != 0;
            if (!removed) {
                error = {static_cast<int>(GetLastError()), std::system_category()};
            }
            // The file goes when the handle closes, at the return.
            return removed;
        }

        bool renameNoReplace(const DirectoryHandle& sourceDirectory,
                             const DirectoryHandle& destinationDirectory,
                             const std::filesystem::path& source,
                             const std::filesystem::path& destination, std::error_code& error) {
            const auto sourceHandle = openAnchoredSource(sourceDirectory, source, error);
            if (!sourceHandle) {
                return false;
            }
            // Relative to the anchored handle: a junction swapped in at the path cannot redirect
            // it.
            const std::wstring destinationName = destination.filename().native();
            const auto nameBytes = static_cast<DWORD>(destinationName.size() * sizeof(wchar_t));
            std::vector<std::byte> buffer(offsetof(FILE_RENAME_INFO, FileName) + nameBytes +
                                          sizeof(wchar_t));
            auto* rename = reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
            rename->ReplaceIfExists = FALSE;
            rename->RootDirectory = destinationDirectory.native();
            rename->FileNameLength = nameBytes;
            std::memcpy(rename->FileName, destinationName.data(), nameBytes);
            // Win32 SetFileInformationByHandle rejects RootDirectory (ERROR_INVALID_PARAMETER);
            // the native call takes it. FILE_RENAME_INFO matches FILE_RENAME_INFORMATION.
            using SetInformationFile = LONG(NTAPI*)(HANDLE, IO_STATUS_BLOCK*, void*, ULONG, int);
            using StatusToError = ULONG(NTAPI*)(LONG);
            const auto ntdll = GetModuleHandleW(L"ntdll.dll");
            const auto setInformation = reinterpret_cast<SetInformationFile>(
                reinterpret_cast<void*>(GetProcAddress(ntdll, "NtSetInformationFile")));
            const auto statusToError = reinterpret_cast<StatusToError>(
                reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlNtStatusToDosError")));
            if (setInformation == nullptr || statusToError == nullptr) {
                error = {static_cast<int>(ERROR_PROC_NOT_FOUND), std::system_category()};
                return false;
            }
            constexpr int kFileRenameInformation = 10;
            IO_STATUS_BLOCK status{};
            const LONG result =
                setInformation(sourceHandle.get(), &status, rename,
                               static_cast<ULONG>(buffer.size()), kFileRenameInformation);
            const bool renamed = result >= 0;
            if (!renamed) {
                const auto nativeError = statusToError(result);
                error =
                    nativeError == ERROR_FILE_EXISTS || nativeError == ERROR_ALREADY_EXISTS
                        ? std::make_error_code(std::errc::file_exists)
                        : std::error_code{static_cast<int>(nativeError), std::system_category()};
            } else {
                error.clear();
            }
            return renamed;
        }
#else
        class DirectoryHandle final {
          public:
            DirectoryHandle(const std::filesystem::path& path, std::error_code& error)
                : descriptor_(open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW)) {
                if (descriptor_ < 0) {
                    error = {errno, std::generic_category()};
                } else {
                    error.clear();
                }
            }

            ~DirectoryHandle() {
                if (descriptor_ >= 0) {
                    close(descriptor_);
                }
            }

            DirectoryHandle(const DirectoryHandle&) = delete;
            DirectoryHandle& operator=(const DirectoryHandle&) = delete;

            [[nodiscard]] int native() const noexcept {
                return descriptor_;
            }

            [[nodiscard]] bool valid() const noexcept {
                return descriptor_ >= 0;
            }

          private:
            int descriptor_ = -1;
        };

        bool directoryIsDirectChild(const DirectoryHandle& parent, const DirectoryHandle& child,
                                    const std::filesystem::path& filename, std::error_code& error) {
            struct stat childStatus{};
            if (fstat(child.native(), &childStatus) != 0) {
                error = {errno, std::generic_category()};
                return false;
            }
            struct stat anchoredStatus{};
            if (fstatat(parent.native(), filename.c_str(), &anchoredStatus, AT_SYMLINK_NOFOLLOW) !=
                0) {
                error = {errno, std::generic_category()};
                return false;
            }
            if (!S_ISDIR(anchoredStatus.st_mode) || childStatus.st_dev != anchoredStatus.st_dev ||
                childStatus.st_ino != anchoredStatus.st_ino) {
                error = std::make_error_code(std::errc::permission_denied);
                return false;
            }
            error.clear();
            return true;
        }

        DirectoryEntryState directoryEntryState(const DirectoryHandle& directory,
                                                const std::filesystem::path& filename,
                                                std::error_code& error) {
            struct stat status{};
            if (fstatat(directory.native(), filename.c_str(), &status, AT_SYMLINK_NOFOLLOW) == 0) {
                error.clear();
                return S_ISREG(status.st_mode) ? DirectoryEntryState::RegularFile
                                               : DirectoryEntryState::Invalid;
            }
            if (errno == ENOENT) {
                error.clear();
                return DirectoryEntryState::Missing;
            }
            error = {errno, std::generic_category()};
            return DirectoryEntryState::Error;
        }

        bool renameNoReplace(const DirectoryHandle& sourceDirectory,
                             const DirectoryHandle& destinationDirectory,
                             const std::filesystem::path& source,
                             const std::filesystem::path& destination, std::error_code& error) {
#if defined(__APPLE__)
            const int result = renameatx_np(sourceDirectory.native(), source.filename().c_str(),
                                            destinationDirectory.native(),
                                            destination.filename().c_str(), RENAME_EXCL);
#elif defined(__linux__)
            const int result = static_cast<int>(syscall(
                SYS_renameat2, sourceDirectory.native(), source.filename().c_str(),
                destinationDirectory.native(), destination.filename().c_str(), RENAME_NOREPLACE));
#else
#error "Atomic anchored no-replace rename is not implemented for this platform"
#endif
            if (result == 0) {
                error.clear();
                return true;
            }
            error = {errno, std::generic_category()};
            return false;
        }

        // P63: POSIX cannot unlink by descriptor, so the entry is first renamed aside (atomic) and
        // the renamed file is checked; a workbook swapped in at the original path is renamed back,
        // never unlinked. Windows checks and deletes on one handle.
        // shortcut: between fstatat and unlinkat a process that lists the folder and replaces the
        // random aside name could still lose its file; no sync client or exporter writes that
        // name (Codex review 2026-11-16). Upgrade to a private staging folder if that ever matters.
        bool removeAnchored(const DirectoryHandle& sourceDirectory,
                            const std::filesystem::path& source,
                            const std::string_view expectedFile, std::error_code& error) {
            const auto unlinkName = [&](const std::filesystem::path& name) {
                if (unlinkat(sourceDirectory.native(), name.c_str(), 0) == 0) {
                    error.clear();
                    return true;
                }
                error = {errno, std::generic_category()};
                return false;
            };
            if (expectedFile.empty()) {
                return unlinkName(source.filename());
            }
            std::random_device entropy;
            const auto token = (static_cast<std::uint64_t>(entropy()) << 32U) |
                               static_cast<std::uint64_t>(entropy());
            std::array<char, 16> hex{};
            const auto written = std::to_chars(hex.data(), hex.data() + hex.size(), token, 16).ptr;
            const std::filesystem::path aside = "." + source.filename().string() +
                                                ".ssa-removing-" + std::string{hex.data(), written};
            if (!renameNoReplace(sourceDirectory, sourceDirectory, source, aside, error)) {
                return false;
            }
            struct stat status{};
            if (fstatat(sourceDirectory.native(), aside.c_str(), &status, AT_SYMLINK_NOFOLLOW) !=
                0) {
                error = {errno, std::generic_category()};
            } else if (std::to_string(static_cast<std::uintmax_t>(status.st_dev)) + ':' +
                           std::to_string(static_cast<std::uintmax_t>(status.st_ino)) !=
                       expectedFile) {
                error = std::make_error_code(std::errc::operation_not_permitted);
            } else if (unlinkName(aside)) {
                return true;
            }
            std::error_code restoreError;
            if (!renameNoReplace(sourceDirectory, sourceDirectory, aside, source, restoreError)) {
                qWarning().noquote() << "Arquivo mantido com nome provisorio:"
                                     << qt::toQString(source.parent_path() / aside) << "("
                                     << QString::fromStdString(restoreError.message()) << ")";
            }
            return false;
        }
#endif

        bool prepareDirectory(const std::filesystem::path& directory, std::string& message) {
            std::error_code error;
            const auto status = std::filesystem::symlink_status(directory, error);
            if (!error && std::filesystem::is_symlink(status)) {
                message = "consolidation destination is a symlink";
                return false;
            }
            error.clear();
            std::filesystem::create_directories(directory, error);
            if (error) {
                message = "cannot create consolidation directory: " + error.message();
                return false;
            }
            return true;
        }

        void markAllFailed(ImportConsolidationResult& result, const ImportConsolidationPlan& plan,
                           const std::size_t moveCount) {
            result.failed = moveCount;
            for (std::size_t index = 0; index < plan.entries.size(); ++index) {
                result.entries[index].failed = plan.entries[index].moves.size();
            }
        }

        // Python remove_source_if_already_archived: the identity of `archived` when it holds the
        // same bytes as the source (size, then SHA-256); nullopt otherwise. A read failure logs
        // and falls back to name__N, which removes nothing.
        std::optional<std::string> identicalArchivedCopy(const std::filesystem::path& source,
                                                         const FileIdentitySnapshot& sourceSnapshot,
                                                         const std::filesystem::path& archived) {
            std::error_code error;
            const auto archivedSnapshot = inspectFileIdentity(archived, error);
            if (archivedSnapshot && archivedSnapshot->size != sourceSnapshot.size) {
                return std::nullopt;
            }
            const auto digest = [](const std::filesystem::path& path) -> std::optional<QByteArray> {
                QFile file(qt::toQString(path));
                QCryptographicHash hash(QCryptographicHash::Sha256);
                if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
                    return std::nullopt;
                }
                return hash.result();
            };
            const auto sourceDigest = archivedSnapshot ? digest(source) : std::nullopt;
            const auto archivedDigest = sourceDigest ? digest(archived) : std::nullopt;
            if (!archivedDigest) {
                qWarning().noquote()
                    << "Falha ao comparar arquivo ja arquivado; usando destino unico:"
                    << qt::toQString(source) << "==" << qt::toQString(archived)
                    << (error ? QString::fromStdString(error.message()) : QString{});
                return std::nullopt;
            }
            if (*sourceDigest != *archivedDigest) {
                return std::nullopt;
            }
            return archivedSnapshot->value;
        }

    } // namespace

    std::filesystem::path consolidationDestinationCandidate(const std::filesystem::path& directory,
                                                            const std::filesystem::path& filename,
                                                            const std::size_t attempt) {
        if (attempt == 0) {
            return directory / filename;
        }
        auto candidate = filename.stem();
        candidate += "__" + std::to_string(attempt);
        candidate += filename.extension();
        return directory / candidate;
    }

    ImportFileConsolidator::ImportFileConsolidator(std::filesystem::path inputFolder)
        : inputFolder_(std::move(inputFolder)) {}

    ImportConsolidationPlan
    ImportFileConsolidator::plan(const std::vector<ImportManifestEntry>& manifest,
                                 const std::stop_token& stopToken) const {
        ImportConsolidationPlan plan;
        plan.entries.resize(manifest.size());
        const auto inputDirectory = std::filesystem::absolute(inputFolder_).lexically_normal();
        const auto processedDirectory = inputDirectory / "processadas";
        const auto noSurvivorDirectory = processedDirectory / "nosurvivor";
        std::set<std::filesystem::path> reservedDestinations;
        for (std::size_t entryIndex = 0; entryIndex < manifest.size(); ++entryIndex) {
            const auto& manifestEntry = manifest[entryIndex];
            auto& planEntry = plan.entries[entryIndex];
            if (!manifestEntry.destinationFilename.empty() && manifestEntry.sources.size() > 1) {
                plan.error = "consolidation filename accepts at most one source";
                return plan;
            }
            const auto& destinationDirectory =
                manifestEntry.hasValidRows ? processedDirectory : noSurvivorDirectory;
            std::error_code directoryError;
            const auto directoryStatus =
                std::filesystem::symlink_status(destinationDirectory, directoryError);
            const bool inspectExisting = !directoryError &&
                                         std::filesystem::is_directory(directoryStatus) &&
                                         !std::filesystem::is_symlink(directoryStatus);
            for (std::size_t sourceIndex = 0; sourceIndex < manifestEntry.sources.size();
                 ++sourceIndex) {
                const auto& source = manifestEntry.sources[sourceIndex];
                if (stopToken.stop_requested()) {
                    plan.canceled = true;
                    plan.error = "consolidation planning canceled";
                    return plan;
                }
                const auto normalizedSource = std::filesystem::absolute(source).lexically_normal();
                std::error_code identityError;
                const auto sourceSnapshot = inspectFileIdentity(normalizedSource, identityError);
                if (!sourceSnapshot) {
                    plan.error =
                        "cannot inspect consolidation source identity: " + identityError.message();
                    return plan;
                }
                // Moving a file replaced after it was read would archive rows never imported.
                if (sourceIndex < manifestEntry.sourceSnapshots.size()) {
                    const auto& found = manifestEntry.sourceSnapshots[sourceIndex];
                    const auto modified =
                        std::filesystem::last_write_time(normalizedSource, identityError);
                    if (identityError || sourceSnapshot->value != found.identity ||
                        sourceSnapshot->size != found.size || modified != found.modified) {
                        plan.error = "consolidation source changed after it was read: " +
                                     qt::toUtf8(normalizedSource.filename());
                        return plan;
                    }
                }
                const auto destinationFilename = manifestEntry.destinationFilename.empty()
                                                     ? normalizedSource.filename()
                                                     : manifestEntry.destinationFilename;
                if (!isSafeImportFilename(destinationFilename)) {
                    plan.error = "unsafe consolidation destination filename";
                    return plan;
                }
                bool destinationSelected = false;
                for (std::size_t attempt = 0; attempt < kMaxConsolidationDestinationAttempts;
                     ++attempt) {
                    auto candidate = consolidationDestinationCandidate(
                        destinationDirectory, destinationFilename, attempt);
                    if (reservedDestinations.contains(candidate)) {
                        continue;
                    }
                    if (inspectExisting) {
                        std::error_code candidateError;
                        const auto candidateStatus =
                            std::filesystem::symlink_status(candidate, candidateError);
                        if (candidateError &&
                            candidateError != std::errc::no_such_file_or_directory) {
                            plan.error = "cannot inspect consolidation destination: " +
                                         candidateError.message();
                            return plan;
                        }
                        if (!candidateError && std::filesystem::exists(candidateStatus)) {
                            auto archived =
                                attempt == 0 && std::filesystem::is_regular_file(candidateStatus)
                                    ? identicalArchivedCopy(normalizedSource, *sourceSnapshot,
                                                            candidate)
                                    : std::nullopt;
                            if (!archived) {
                                continue;
                            }
                            planEntry.moves.push_back({normalizedSource, std::move(candidate),
                                                       manifestEntry.hasValidRows,
                                                       sourceSnapshot->value, sourceSnapshot->size,
                                                       std::move(*archived)});
                            destinationSelected = true;
                            break;
                        }
                    }
                    reservedDestinations.insert(candidate);
                    planEntry.moves.push_back({normalizedSource, std::move(candidate),
                                               manifestEntry.hasValidRows, sourceSnapshot->value,
                                               sourceSnapshot->size});
                    destinationSelected = true;
                    break;
                }
                if (!destinationSelected) {
                    plan.error = "cannot allocate unique consolidation destination";
                    return plan;
                }
            }
        }
        return plan;
    }

    ImportConsolidationResult
    ImportFileConsolidator::consolidate(const std::vector<ImportManifestEntry>& manifest,
                                        const std::stop_token& stopToken) const {
        return consolidate(plan(manifest, stopToken), stopToken);
    }

    ImportConsolidationResult
    ImportFileConsolidator::consolidate(const ImportConsolidationPlan& consolidationPlan,
                                        const std::stop_token& stopToken) const {
        ImportConsolidationResult result;
        result.entries.resize(consolidationPlan.entries.size());
        std::size_t moveCount = 0;
        for (std::size_t index = 0; index < consolidationPlan.entries.size(); ++index) {
            const auto count = consolidationPlan.entries[index].moves.size();
            moveCount += count;
            result.entries[index].moves.resize(count);
        }
        if (consolidationPlan.canceled || stopToken.stop_requested()) {
            result.canceled = true;
            result.error = "consolidation canceled";
            return result;
        }
        if (!consolidationPlan.error.empty()) {
            markAllFailed(result, consolidationPlan, moveCount);
            result.error = consolidationPlan.error;
            return result;
        }
        std::string inputDiagnostic;
        const auto inputRejection = inputDirectoryRejectionReason(inputFolder_, inputDiagnostic);
        if (!inputRejection.empty()) {
            markAllFailed(result, consolidationPlan, moveCount);
            result.error = inputRejection;
            appendDiagnostic(result.error, inputDiagnostic);
            return result;
        }
        std::error_code inputPathError;
        const auto inputDirectory = std::filesystem::weakly_canonical(inputFolder_, inputPathError);
        if (inputPathError) {
            markAllFailed(result, consolidationPlan, moveCount);
            result.error = "cannot resolve consolidation input root: " + inputPathError.message();
            return result;
        }
        const auto processedDirectory = inputDirectory / "processadas";
        const auto noSurvivorDirectory = processedDirectory / "nosurvivor";
        for (const auto& entry : consolidationPlan.entries) {
            for (const auto& move : entry.moves) {
                const auto expectedDestination =
                    move.hasValidRows ? processedDirectory : noSurvivorDirectory;
                std::error_code sourcePathError;
                const auto sourceParent =
                    std::filesystem::weakly_canonical(move.source.parent_path(), sourcePathError);
                std::error_code destinationPathError;
                const auto destinationParent = std::filesystem::weakly_canonical(
                    move.destination.parent_path(), destinationPathError);
                if (sourcePathError || destinationPathError) {
                    markAllFailed(result, consolidationPlan, moveCount);
                    result.error = "cannot resolve consolidation journal paths: " +
                                   (sourcePathError ? sourcePathError.message()
                                                    : destinationPathError.message());
                    return result;
                }
                if (sourceParent != inputDirectory || destinationParent != expectedDestination) {
                    // The input folder moved since the journal was written: no row can finish.
                    markAllFailed(result, consolidationPlan, moveCount);
                    for (std::size_t index = 0; index < consolidationPlan.entries.size(); ++index) {
                        result.entries[index].moves.assign(
                            consolidationPlan.entries[index].moves.size(),
                            ImportConsolidationMoveResult{.failed = true, .stale = true});
                    }
                    result.error = "consolidation journal contains a path outside the input root";
                    return result;
                }
            }
        }
        if (moveCount == 0) {
            return result;
        }
        if (!prepareDirectory(processedDirectory, result.error) ||
            !prepareDirectory(noSurvivorDirectory, result.error)) {
            markAllFailed(result, consolidationPlan, moveCount);
            return result;
        }
        std::error_code inputHandleError;
        DirectoryHandle inputHandle(inputDirectory, inputHandleError);
        std::error_code processedHandleError;
        DirectoryHandle processedHandle(processedDirectory, processedHandleError);
        std::error_code noSurvivorHandleError;
        DirectoryHandle noSurvivorHandle(noSurvivorDirectory, noSurvivorHandleError);
        std::error_code processedRelationError;
        const bool processedAnchored =
            inputHandle.valid() && processedHandle.valid() &&
            directoryIsDirectChild(inputHandle, processedHandle, processedDirectory.filename(),
                                   processedRelationError);
        std::error_code noSurvivorRelationError;
        const bool noSurvivorAnchored =
            processedHandle.valid() && noSurvivorHandle.valid() &&
            directoryIsDirectChild(processedHandle, noSurvivorHandle,
                                   noSurvivorDirectory.filename(), noSurvivorRelationError);
        if (!inputHandle.valid() || !processedHandle.valid() || !noSurvivorHandle.valid() ||
            !processedAnchored || !noSurvivorAnchored) {
            const auto handleError = inputHandleError         ? inputHandleError
                                     : processedHandleError   ? processedHandleError
                                     : noSurvivorHandleError  ? noSurvivorHandleError
                                     : processedRelationError ? processedRelationError
                                                              : noSurvivorRelationError;
            markAllFailed(result, consolidationPlan, moveCount);
            result.error = "cannot anchor consolidation directories: " + handleError.message();
            return result;
        }
        for (std::size_t entryIndex = 0; entryIndex < consolidationPlan.entries.size();
             ++entryIndex) {
            const auto& entry = consolidationPlan.entries[entryIndex];
            auto& entryResult = result.entries[entryIndex];
            for (std::size_t moveIndex = 0; moveIndex < entry.moves.size(); ++moveIndex) {
                const auto& move = entry.moves[moveIndex];
                auto& moveResult = entryResult.moves[moveIndex];
                if (stopToken.stop_requested()) {
                    result.canceled = true;
                    result.error = "consolidation canceled";
                    return result;
                }
                const auto& destinationHandle =
                    move.hasValidRows ? processedHandle : noSurvivorHandle;
                std::error_code sourceError;
                const auto sourceState =
                    directoryEntryState(inputHandle, move.source.filename(), sourceError);
                if (sourceState == DirectoryEntryState::Error) {
                    result.error = "cannot inspect consolidation source: " + sourceError.message();
                    ++result.failed;
                    ++entryResult.failed;
                    moveResult.failed = true;
                    continue;
                }
                std::error_code destinationError;
                const auto destinationState = directoryEntryState(
                    destinationHandle, move.destination.filename(), destinationError);
                if (destinationState == DirectoryEntryState::Error) {
                    result.error =
                        "cannot inspect consolidation destination: " + destinationError.message();
                    ++result.failed;
                    ++entryResult.failed;
                    moveResult.failed = true;
                    continue;
                }
                const bool removeSource = !move.archivedIdentity.empty();
                if (!removeSource && sourceState == DirectoryEntryState::Missing &&
                    destinationState == DirectoryEntryState::RegularFile) {
                    if (move.sourceIdentity.empty() || !move.sourceSize) {
                        result.error =
                            "consolidation destination identity is unavailable for resume";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    std::error_code identityError;
                    const auto destinationSnapshot =
                        inspectFileIdentity(move.destination, identityError);
                    if (!destinationSnapshot) {
                        result.error = "cannot inspect consolidation destination identity: " +
                                       identityError.message();
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    if (destinationSnapshot->value != move.sourceIdentity) {
                        result.error = "consolidation destination identity does not match journal";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    if (destinationSnapshot->size != *move.sourceSize) {
                        result.error = "consolidation destination size does not match journal";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    moveResult.completed = true;
                    ++entryResult.completed;
                    if (!move.hasValidRows) {
                        ++result.noSurvivor;
                        ++entryResult.noSurvivor;
                    }
                    continue;
                }
                if (sourceState != DirectoryEntryState::RegularFile ||
                    destinationState != (removeSource ? DirectoryEntryState::RegularFile
                                                      : DirectoryEntryState::Missing)) {
                    result.error = "consolidation source and destination state is ambiguous";
                    ++result.failed;
                    ++entryResult.failed;
                    moveResult.failed = true;
                    moveResult.stale = !removeSource &&
                                       sourceState == DirectoryEntryState::Missing &&
                                       destinationState == DirectoryEntryState::Missing;
                    continue;
                }
                if (move.sourceIdentity.empty() != !move.sourceSize) {
                    result.error = "consolidation journal identity is incomplete";
                    ++result.failed;
                    ++entryResult.failed;
                    moveResult.failed = true;
                    continue;
                }
                if (!move.sourceIdentity.empty()) {
                    std::error_code identityError;
                    const auto sourceSnapshot = inspectFileIdentity(move.source, identityError);
                    if (!sourceSnapshot) {
                        result.error = "cannot inspect consolidation source identity: " +
                                       identityError.message();
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    if (sourceSnapshot->value != move.sourceIdentity) {
                        result.error = "consolidation source identity does not match journal";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        moveResult.stale = true;
                        continue;
                    }
                    if (sourceSnapshot->size != *move.sourceSize) {
                        result.error = "consolidation source size does not match journal";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        moveResult.stale = true;
                        continue;
                    }
                }
                if (removeSource) {
                    std::error_code archivedError;
                    const auto archived = inspectFileIdentity(move.destination, archivedError);
                    std::error_code removeError;
                    // The identity is "<file>@<modified time>"; the handle check uses <file>.
                    const auto expectedFile = std::string_view{move.sourceIdentity}.substr(
                        0, move.sourceIdentity.find('@'));
                    if (!archived || archived->value != move.archivedIdentity ||
                        !removeAnchored(inputHandle, move.source, expectedFile, removeError)) {
                        result.error = !archived ? "cannot inspect archived consolidation copy: " +
                                                       archivedError.message()
                                       : removeError
                                           ? "cannot remove archived consolidation source: " +
                                                 removeError.message()
                                           : "archived consolidation copy changed after planning";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    qInfo().noquote()
                        << "Arquivo identico ja arquivado; origem removida:"
                        << qt::toQString(move.source) << "==" << qt::toQString(move.destination);
                    moveResult.completed = true;
                    ++entryResult.completed;
                    if (!move.hasValidRows) {
                        ++result.noSurvivor;
                        ++entryResult.noSurvivor;
                    }
                    continue;
                }
                std::error_code renameError;
                if (!renameNoReplace(inputHandle, destinationHandle, move.source, move.destination,
                                     renameError)) {
                    result.error = "cannot move consolidated file: " + renameError.message();
                    ++result.failed;
                    ++entryResult.failed;
                    moveResult.failed = true;
                    continue;
                }
                if (!move.sourceIdentity.empty()) {
                    std::error_code identityError;
                    const auto destinationSnapshot =
                        inspectFileIdentity(move.destination, identityError);
                    if (!destinationSnapshot || destinationSnapshot->value != move.sourceIdentity) {
                        result.error = !destinationSnapshot
                                           ? "cannot verify moved consolidation identity: " +
                                                 identityError.message()
                                           : "moved consolidation identity does not match journal";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                    if (destinationSnapshot->size != *move.sourceSize) {
                        result.error = "moved consolidation size does not match journal";
                        ++result.failed;
                        ++entryResult.failed;
                        moveResult.failed = true;
                        continue;
                    }
                }
                moveResult.completed = true;
                moveResult.moved = true;
                ++entryResult.completed;
                ++result.moved;
                ++entryResult.moved;
                if (!move.hasValidRows) {
                    ++result.noSurvivor;
                    ++entryResult.noSurvivor;
                }
            }
        }
        return result;
    }

} // namespace ssa::infra::importing
