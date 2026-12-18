// logAsyncOperationError: writes the exception of a failed background operation to the Qt log,
// with the diagnostic text when it is a ports::OperationError. failureText: its text, never empty.
// publicErrorMessage: the text a user may read. isCancellation: a cancel, not a failure.
#pragma once

#include "ports/OperationError.h"

#include <QDebug>

#include <exception>
#include <string>
#include <system_error>

namespace ssa::presentation {

    // A background operation that a stop request ended throws std::system_error with
    // operation_canceled: the operation was canceled, nothing failed (P166 d, copy 40: the
    // background queries told the two apart in the same two catch blocks).
    [[nodiscard]] inline bool isCancellation(const std::exception_ptr& error) {
        try {
            // cppcheck-suppress missingReturn
            std::rethrow_exception(error);
        } catch (const std::system_error& exception) {
            return exception.code() == std::make_error_code(std::errc::operation_canceled);
        } catch (...) {
            return false;
        }
    }

    // The preferences coordinators decide failure by a non-empty text: an exception with an
    // empty what() would read as success (owner 2026-12-04, exception sweep F3).
    [[nodiscard]] inline std::string failureText(const std::exception& exception) {
        std::string text = exception.what();
        return text.empty() ? std::string{"erro sem descri\xC3\xA7\xC3\xA3o"} : text;
    }

    // The user-safe text of a ports::OperationError; `fallback` for any other exception or none.
    [[nodiscard]] inline QString publicErrorMessage(const std::exception_ptr& error,
                                                    const QString& fallback) {
        if (!error) {
            return fallback;
        }
        try {
            // std::rethrow_exception never returns, so every path returns in a catch; cppcheck
            // does not know it and reports a missing return.
            // cppcheck-suppress missingReturn
            std::rethrow_exception(error);
        } catch (const ports::OperationError& exception) {
            return QString::fromUtf8(exception.what());
        } catch (...) {
            return fallback;
        }
    }

    inline void logAsyncOperationError(const char* context, const std::exception_ptr& error) {
        if (!error) {
            return;
        }
        try {
            std::rethrow_exception(error);
        } catch (const ports::OperationError& exception) {
            qWarning().noquote() << context << QString::fromStdString(exception.diagnostic());
        } catch (const std::exception& exception) {
            qWarning().noquote() << context << exception.what();
        } catch (...) {
            qWarning().noquote() << context << "unknown exception";
        }
    }

} // namespace ssa::presentation
