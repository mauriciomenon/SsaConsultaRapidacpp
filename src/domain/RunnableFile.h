// Domain rule of the files the program never opens itself: a program, script, installer or
// launcher runs when the system opens it. OpenPath refuses them and the SAM downloads list offers
// only their folder. Contract: docs/contracts/external-commands.md (OpenPath).
#pragma once

#include "domain/AsciiText.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace ssa::domain {

    // Lower case, without the dot. The first two lines are the owner's list (2026-11-30); the
    // rest are other Windows, Linux and macOS launchers and installers, and (review
    // 2026-11-30) Windows types that run or mount when opened: libraries, disk images,
    // cabinets, setup and shell files.
    inline constexpr auto kRunnableFileExtensions = std::to_array<std::string_view>(
        {"exe",       "msi",         "bat",        "cmd",        "ps1",
         "vbs",       "js",          "scr",        "com",        "sh",
         "appimage",  "deb",         "dmg",        "pkg",        "msp",
         "msix",      "msixbundle",  "appx",       "appxbundle", "appinstaller",
         "hta",       "jse",         "vbe",        "wsf",        "wsh",
         "lnk",       "pif",         "cpl",        "msc",        "scf",
         "url",       "reg",         "jar",        "chm",        "py",
         "pyw",       "run",         "rpm",        "desktop",    "command",
         "app",       "dll",         "iso",        "img",        "vhd",
         "vhdx",      "cab",         "psm1",       "psd1",       "ps1xml",
         "inf",       "diagcab",     "library-ms", "website",    "settingcontent-ms",
         "appref-ms", "application", "gadget",     "sct",        "wsc",
         "xll",       "xbap"});

    // fileName is the last path component, UTF-8. Case does not matter.
    [[nodiscard]] inline bool isRunnableFileName(std::string_view fileName) {
        // Windows drops trailing dots and spaces, so "a.exe. " opens as "a.exe".
        while (!fileName.empty() && (fileName.back() == '.' || fileName.back() == ' ')) {
            fileName.remove_suffix(1);
        }
#ifdef _WIN32
        // A colon names an NTFS stream ("a.txt:b.exe"); no Windows file name holds one. On
        // Linux and macOS it is an ordinary character ("relatorio_14:30.pdf").
        if (fileName.find(':') != std::string_view::npos) {
            return true;
        }
#endif
        const auto dot = fileName.rfind('.');
        if (dot == std::string_view::npos) {
            return false;
        }
        std::string extension;
        for (const char value : fileName.substr(dot + 1)) {
            extension.push_back(ascii::toLower(value));
        }
        return std::ranges::find(kRunnableFileExtensions, std::string_view{extension}) !=
               kRunnableFileExtensions.end();
    }

} // namespace ssa::domain
