// Implementation of OpenPathPolicy: canonicalization of the roots and of the path, and the
// containment check.

#include "platform/OpenPathPolicy.h"

#include "domain/AsciiText.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cwctype>
#include <string>
#include <string_view>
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

#ifdef __APPLE__
        // Folders LaunchServices runs or installs instead of showing them (any case).
        bool isMacBundleFolder(const std::filesystem::path& path) {
            constexpr std::array<std::string_view, 11> kBundleExtensions{
                "app",     "appex",  "action", "workflow", "prefpane", "saver",
                "service", "bundle", "plugin", "kext",     "xpc"};
            std::string extension;
            for (const char value : path.extension().string()) {
                if (value != '.') {
                    extension.push_back(domain::ascii::toLower(value));
                }
            }
            return std::ranges::find(kBundleExtensions, std::string_view{extension}) !=
                   kBundleExtensions.end();
        }
#endif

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

        // Lower case, without the dot (owner 2026-11-30).
        constexpr auto kOpenableFileExtensions = std::to_array<std::string_view>(
            {"pdf", "xls", "xlsx", "docx", "pptx", "csv",  "txt",   "png", "jpg",  "jpeg",
             "gif", "bmp", "tif",  "tiff", "htm",  "html", "mhtml", "xml", "json", "zip"});

        // fileName is the last path component, UTF-8. Case does not matter.
        bool isOpenableFileName(std::string_view fileName) {
            // Windows drops trailing dots and spaces, so "a.exe. " opens as "a.exe".
            while (!fileName.empty() && (fileName.back() == '.' || fileName.back() == ' ')) {
                fileName.remove_suffix(1);
            }
#ifdef _WIN32
            // A colon names an NTFS stream ("a.txt:b.exe"); no Windows file name holds one. On
            // Linux and macOS it is an ordinary character ("relatorio_14:30.pdf").
            if (fileName.find(':') != std::string_view::npos) {
                return false;
            }
#endif
            const auto dot = fileName.rfind('.');
            if (dot == std::string_view::npos) {
                return false;
            }
            std::string extension;
            for (const char value : fileName.substr(dot + 1)) {
                extension.push_back(domain::ascii::toLower(value));
            }
            return std::ranges::find(kOpenableFileExtensions, std::string_view{extension}) !=
                   kOpenableFileExtensions.end();
        }

        constexpr const char* kInvalidPath = "Caminho inv\xC3\xA1lido";
        constexpr const char* kOutsideRoots = "O caminho est\xC3\xA1 fora das pastas permitidas";
        constexpr const char* kTypeNotOpened = "O programa n\xC3\xA3o abre esse tipo de arquivo";

        ports::ExternalCommandResult rejected(const char* message, const char* diagnostic) {
            return {ports::ExternalCommandStatus::Rejected, message, diagnostic};
        }

    } // namespace

    bool isOpenableFile(const std::filesystem::path& path) {
        const auto name = path.filename().u8string();
        const bool openableName =
            isOpenableFileName({reinterpret_cast<const char*>(name.data()), name.size()});
#ifdef _WIN32
        return openableName;
#else
        // Linux and macOS run a file by its execute permission, whatever its name. A path it
        // cannot read is judged by its name.
        std::error_code error;
        const auto status = std::filesystem::status(path, error);
        constexpr auto anyExecute = std::filesystem::perms::owner_exec |
                                    std::filesystem::perms::group_exec |
                                    std::filesystem::perms::others_exec;
        const bool runs = !error && std::filesystem::is_regular_file(status) &&
                          (status.permissions() & anyExecute) != std::filesystem::perms::none;
        return openableName && !runs;
#endif
    }

    OpenPathPolicy::OpenPathPolicy(std::vector<std::filesystem::path> allowedRoots)
        : allowedRoots_(std::move(allowedRoots)) {}

    std::optional<std::filesystem::path>
    OpenPathPolicy::canonicalAllowedRoot(const std::filesystem::path& root) {
        if (!root.is_absolute()) {
            return std::nullopt;
        }
        auto canonicalRoot = canonicalizePath(root);
        if (canonicalRoot &&
            (canonicalRoot->empty() || *canonicalRoot == canonicalRoot->root_path())) {
            return std::nullopt;
        }
        return canonicalRoot;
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

    ports::ExternalCommandResult OpenPathPolicy::validate(const std::filesystem::path& rawPath,
                                                          std::filesystem::path* resolved) const {
        if (rawPath.empty()) {
            return rejected(kInvalidPath, "path is empty");
        }
        if (containsControlCharacter(rawPath)) {
            return rejected(kInvalidPath, "path contains illegal control characters");
        }
        if (!rawPath.is_absolute()) {
            return rejected(kInvalidPath, "path must be absolute");
        }
        const auto path = canonicalizePath(rawPath);
        if (!path) {
            return rejected(kInvalidPath, "path cannot be resolved");
        }
        bool anyValidRoot = false;
        const bool allowed = std::ranges::any_of(allowedRoots_, [&](const auto& allowedRoot) {
            const auto root = canonicalAllowedRoot(allowedRoot);
            anyValidRoot = anyValidRoot || root.has_value();
            return root && pathIsWithinRoot(*path, *root);
        });
        if (!anyValidRoot) {
            return rejected(kOutsideRoots, allowedRoots_.empty()
                                               ? "open path policy has no allowed roots"
                                               : "open path policy has no valid allowed roots");
        }
        if (!allowed) {
            return rejected(kOutsideRoots, "path is outside allowed roots");
        }
        // A folder opens in the file manager, never runs (review 2026-11-30: "Abrir pasta" of a
        // folder named like "x.app" was refused). A file is checked by its resolved name, so a
        // link or a trailing dot cannot hide the program behind it.
        std::error_code statusError; // a path it cannot read is judged by its name, as before
        const auto status = std::filesystem::status(*path, statusError);
        const bool folder = std::filesystem::is_directory(status);
#ifdef __APPLE__
        // Audit 2026-12-01 (E1): macOS runs a bundle folder (x.app and the like) on open.
        if (folder && isMacBundleFolder(*path)) {
            return rejected(kTypeNotOpened, "a macOS application bundle is never opened");
        }
#endif
        if (!folder && !isOpenableFile(*path)) {
            return rejected(kTypeNotOpened, "path is not a document type the program opens");
        }
        if (resolved != nullptr) {
            *resolved = *path;
        }
        return {};
    }

} // namespace ssa::platform
