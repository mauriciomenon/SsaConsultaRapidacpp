// Implementation of OpenPathPolicy: canonicalization of the roots and of the path, and the
// containment check.

#include "platform/OpenPathPolicy.h"

#include "domain/RunnableFile.h"

#include <algorithm>
#include <cctype>
#include <cwctype>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <wchar.h>
#endif

namespace ssa::platform {

    namespace {

        bool containsControlCharacter(const std::filesystem::path& value) {
#ifdef _WIN32
            return std::ranges::any_of(value.native(),
                                       [](const wchar_t ch) { return std::iswcntrl(ch) != 0; });
#else
            return std::ranges::any_of(value.native(), [](const char ch) {
                return std::iscntrl(static_cast<unsigned char>(ch)) != 0;
            });
#endif
        }

        bool samePathComponent(const std::filesystem::path& left,
                               const std::filesystem::path& right) {
#ifdef _WIN32
            const auto& leftValue = left.native();
            const auto& rightValue = right.native();
            return _wcsicmp(leftValue.c_str(), rightValue.c_str()) == 0;
#else
            return left == right;
#endif
        }

        bool sameNativePrefix(const std::filesystem::path::string_type& path,
                              const std::filesystem::path::string_type& root) {
            if (path.size() < root.size()) {
                return false;
            }
#ifdef _WIN32
            return _wcsnicmp(path.c_str(), root.c_str(), root.size()) == 0;
#else
            return path.starts_with(root);
#endif
        }

        bool isNativeSeparator(const std::filesystem::path::value_type value) {
            return value == std::filesystem::path::preferred_separator
#ifdef _WIN32
                   || value == L'/' || value == L'\\'
#endif
                ;
        }

        bool samePathRoot(const std::filesystem::path& path, const std::filesystem::path& root) {
            return samePathComponent(path.root_name(), root.root_name()) &&
                   samePathComponent(path.root_directory(), root.root_directory());
        }

        bool pathIsWithinRoot(const std::filesystem::path& path,
                              const std::filesystem::path& root) {
            if (!samePathRoot(path, root)) {
                return false;
            }

            const auto& pathValue = path.native();
            const auto& rootValue = root.native();
            if (!sameNativePrefix(pathValue, rootValue)) {
                return false;
            }
            return pathValue.size() == rootValue.size() ||
                   isNativeSeparator(pathValue[rootValue.size()]);
        }

    } // namespace

    OpenPathPolicy::OpenPathPolicy(std::vector<std::filesystem::path> allowedRoots) {
        canonicalAllowedRoots_.reserve(allowedRoots.size());
        for (auto& root : allowedRoots) {
            if (!root.is_absolute()) {
                ++rejectedAllowedRoots_;
                continue;
            }
            auto canonicalRoot = canonicalizePath(root);
            if (canonicalRoot && !canonicalRoot->empty() &&
                *canonicalRoot != canonicalRoot->root_path()) {
                canonicalAllowedRoots_.push_back(std::move(*canonicalRoot));
            } else {
                ++rejectedAllowedRoots_;
            }
        }
        canonicalAllowedRoots_.shrink_to_fit();
    }

    std::optional<std::filesystem::path>
    OpenPathPolicy::canonicalizePath(const std::filesystem::path& path) {
        std::error_code error;
        auto normalized = std::filesystem::weakly_canonical(path, error);
        if (!error) {
            return normalized;
        }
        return std::nullopt;
    }

    ports::ExternalCommandResult
    OpenPathPolicy::validate(const std::filesystem::path& rawPath) const {
        if (rawPath.empty()) {
            return {ports::ExternalCommandStatus::Rejected, "path is empty"};
        }
        if (containsControlCharacter(rawPath)) {
            return {ports::ExternalCommandStatus::Rejected,
                    "path contains illegal control characters"};
        }
        if (!rawPath.is_absolute()) {
            return {ports::ExternalCommandStatus::Rejected, "path must be absolute"};
        }
        const auto path = canonicalizePath(rawPath);
        if (!path) {
            return {ports::ExternalCommandStatus::Rejected, "path cannot be resolved"};
        }
        if (canonicalAllowedRoots_.empty()) {
            if (rejectedAllowedRoots_ > 0) {
                return {ports::ExternalCommandStatus::Rejected,
                        "open path policy has no valid allowed roots"};
            }
            return {ports::ExternalCommandStatus::Rejected,
                    "open path policy has no allowed roots"};
        }
        const bool allowed = std::ranges::any_of(canonicalAllowedRoots_, [&path](const auto& root) {
            return pathIsWithinRoot(*path, root);
        });
        if (!allowed) {
            return {ports::ExternalCommandStatus::Rejected, "path is outside allowed roots"};
        }
        // The resolved name, so a link or a trailing dot cannot hide the program behind it.
        const auto name = path->filename().u8string();
        if (domain::isRunnableFileName({reinterpret_cast<const char*>(name.data()), name.size()})) {
            return {ports::ExternalCommandStatus::Rejected,
                    "path is a program or script and is never opened"};
        }
        return {ports::ExternalCommandStatus::Succeeded, {}};
    }

} // namespace ssa::platform
