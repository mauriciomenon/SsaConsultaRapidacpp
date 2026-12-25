// Codes that a workflow result carries as text: why a file was not applied (import_reason, in
// ImportFileResult::reason) and which lock stopped the run (lock_failure, at the start of
// WorkflowResult::message). src/infra writes them and the presentation gives the text of the
// screen. Logs and the command line show the code itself, so a value never changes.
// Contract: docs/contracts/ssa-import.md.
#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace ssa::ports {

    namespace import_reason {

        inline constexpr const char* kHeaderNotRecognized = "header_not_recognized";
        inline constexpr const char* kDamagedWorkbook = "damaged_workbook";
        inline constexpr const char* kRequiredColumnsMissing = "required_columns_missing";
        inline constexpr const char* kAmbiguousHeaders = "ambiguous_headers";
        inline constexpr const char* kDuplicateConflict = "duplicate_conflict";
        inline constexpr const char* kNoValidRows = "no_valid_rows";
        inline constexpr const char* kSamRejected = "sam_rejected";
        // Reverted because another file broke the batch.
        inline constexpr const char* kBatchRejected = "batch_rejected";
        inline constexpr const char* kOperationFailed = "operation_failed";
        inline constexpr const char* kCanceled = "canceled";
        // Another program writes to the file now, or wrote to it during the read: the next run
        // reads it again.
        inline constexpr const char* kSourceInUse = "source_in_use";
        inline constexpr const char* kSourceChangedDuringRead = "source_changed_during_read";

        // Every reason above: a test asks the screen for a text for each one.
        inline constexpr std::array kAll{kHeaderNotRecognized,
                                         kDamagedWorkbook,
                                         kRequiredColumnsMissing,
                                         kAmbiguousHeaders,
                                         kDuplicateConflict,
                                         kNoValidRows,
                                         kSamRejected,
                                         kBatchRejected,
                                         kOperationFailed,
                                         kCanceled,
                                         kSourceInUse,
                                         kSourceChangedDuringRead};

    } // namespace import_reason

    namespace lock_failure {

        inline constexpr const char* kImportRunning = "import_already_running";
        inline constexpr const char* kImportLockUnavailable = "import_lock_failed";
        // The write lock of this program (every copy of it) on the database.
        inline constexpr const char* kDatabaseWriteLock = "database_write_lock_failed";
        // Its lock file cannot be created (permission or disk): nobody holds the database.
        inline constexpr const char* kDatabaseLockUnavailable = "database_lock_unavailable";
        // Another program writes to the database without the lock above.
        inline constexpr const char* kDatabaseBusy = "database_sqlite_busy";

        inline constexpr std::string_view kHolderKey = " holder_pid=";

        // The code, with the process that holds the lock when it is known.
        [[nodiscard]] inline std::string message(std::string code, const std::int64_t pid) {
            if (pid > 0) {
                code += kHolderKey;
                code += std::to_string(pid);
            }
            return code;
        }

        // The process that a message() names; 0 when it names none.
        [[nodiscard]] inline std::int64_t holderPid(const std::string_view text) {
            const auto key = text.find(kHolderKey);
            if (key == std::string_view::npos) {
                return 0;
            }
            const auto digits = text.substr(key + kHolderKey.size());
            std::int64_t pid = 0;
            std::from_chars(digits.data(), digits.data() + digits.size(), pid);
            return pid;
        }

    } // namespace lock_failure

} // namespace ssa::ports
