// Catch2 tests of startup and platform rules: project root, install guide, relaunch, SAM URL.
#include "platform/AppPaths.h"
#include "platform/DesktopApplicationLauncher.h"
#include "platform/DesktopExternalCommandPort.h"
#include "platform/LocalOpenCommandHandler.h"
#include "platform/OpenPathPolicy.h"
#include "platform/SamCommandHandler.h"
#include "platform/SamSite.h"
#include "platform/SamUrlBuilder.h"
#include "platform/StartupOptions.h"
#include "platform/Utf8ConsoleOutput.h"
#include "ports/IExternalCommandPort.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>

#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

    std::string processIdStamp() {
#ifdef _WIN32
        const auto pid = static_cast<unsigned long>(GetCurrentProcessId());
#else
        const auto pid = static_cast<unsigned long>(getpid());
#endif
        return std::to_string(pid);
    }

    std::string uniqueStamp() {
        static std::atomic<unsigned long> counter{0};
        const auto seq = counter.fetch_add(1, std::memory_order_relaxed);
        std::random_device rd;
        return processIdStamp() + "-" + std::to_string(seq) + "-" + std::to_string(rd());
    }

    class TemporaryDirectoryPair final {
      public:
        TemporaryDirectoryPair()
            : root{std::filesystem::temp_directory_path() /
                   ("ssa-open-policy-root-" + uniqueStamp())},
              outside{std::filesystem::temp_directory_path() /
                      ("ssa-open-policy-outside-" + uniqueStamp())} {
            std::filesystem::create_directories(root);
            std::filesystem::create_directories(outside);
        }

        ~TemporaryDirectoryPair() {
            // Best-effort cleanup; ignore errors so a parallel test removing a
            // sibling path does not abort this process via throwing destructor.
            std::error_code ec;
            std::filesystem::remove_all(root, ec);
            std::filesystem::remove_all(outside, ec);
        }

        TemporaryDirectoryPair(const TemporaryDirectoryPair&) = delete;
        TemporaryDirectoryPair& operator=(const TemporaryDirectoryPair&) = delete;

        std::filesystem::path root;
        std::filesystem::path outside;
    };

    void addStartupOptions(QCommandLineParser& parser) {
        parser.addOption(QCommandLineOption(QStringList{"project-root"}, "", "path"));
        parser.addOption(
            QCommandLineOption(QStringList{"db", "database", "database-path"}, "", "path"));
        parser.addOption(QCommandLineOption(QStringList{"config-dir"}, "", "path"));
        parser.addOption(QCommandLineOption(QStringList{"sam-url"}, "", "url"));
    }

    QString testDatabasePath() {
        return QDir::current().filePath("startup-options-test.db");
    }

    class CurrentDirectoryGuard final {
      public:
        explicit CurrentDirectoryGuard(QString nextPath) : previousPath_{QDir::currentPath()} {
            if (!QDir::setCurrent(nextPath)) {
                throw std::runtime_error("cannot change current directory for test");
            }
        }

        ~CurrentDirectoryGuard() {
            QDir::setCurrent(previousPath_);
        }

        CurrentDirectoryGuard(const CurrentDirectoryGuard&) = delete;
        CurrentDirectoryGuard& operator=(const CurrentDirectoryGuard&) = delete;

      private:
        QString previousPath_;
    };

} // namespace

TEST_CASE("startup options discover project root from current directory database") {
    REQUIRE(QCoreApplication::instance() == nullptr);

    const TemporaryDirectoryPair directories;
    const auto dataDirectory = directories.root / "data";
    std::filesystem::create_directories(dataDirectory);
    {
        std::ofstream database{dataDirectory / "ssas.db"};
    }
    const auto nestedDirectory = directories.root / "build" / "release";
    std::filesystem::create_directories(nestedDirectory);

    const CurrentDirectoryGuard currentDirectory{QString::fromStdString(nestedDirectory.string())};
    QCommandLineParser parser;
    addStartupOptions(parser);
    REQUIRE(parser.parse({"ssa_test"}));

    const ssa::platform::StartupOptions options = ssa::platform::StartupOptions::fromParser(parser);

    REQUIRE(options.projectRoot ==
            QString::fromStdString(std::filesystem::weakly_canonical(directories.root).string()));
    REQUIRE(options.databasePath ==
            QString::fromStdString(
                std::filesystem::weakly_canonical(dataDirectory / "ssas.db").string()));
}

TEST_CASE("installation guide is docs/instalacao.txt of a clone and the packaged copy otherwise") {
    // Owner 2026-11-12 (item 6): the guide is a user text, not the repository README.
    const auto repositoryGuide =
        std::filesystem::path{__FILE__}.parent_path().parent_path().parent_path() / "docs" /
        "instalacao.txt";
    REQUIRE(std::filesystem::is_regular_file(repositoryGuide));

    const TemporaryDirectoryPair directories;
    const ssa::platform::AppPaths paths{QString::fromStdString(directories.root.string()),
                                        QString::fromStdString(directories.root.string())};
    const auto applicationDirectory = directories.root / "app" / "bin";
#ifdef __APPLE__
    const auto packaged =
        applicationDirectory.parent_path() / "Resources" / "doc" / "instalacao.txt";
#else
    const auto packaged = applicationDirectory / "doc" / "instalacao.txt";
#endif
    REQUIRE(paths.installationGuidePath(applicationDirectory) == packaged);

    std::filesystem::create_directories(directories.root / "docs");
    {
        std::ofstream guide{directories.root / "docs" / "instalacao.txt"};
    }
    REQUIRE(paths.installationGuidePath(applicationDirectory) ==
            directories.root / "docs" / "instalacao.txt");
}

TEST_CASE("startup options reject non web SAM URL schemes") {
    QCommandLineParser parser;
    addStartupOptions(parser);
    REQUIRE(parser.parse({"ssa_test", "--project-root", QDir::currentPath(), "--db",
                          testDatabasePath(), "--sam-url", "file:///tmp/sam"}));

    REQUIRE_THROWS_AS(ssa::platform::StartupOptions::fromParser(parser), std::invalid_argument);
}

TEST_CASE("desktop launcher preserves operational arguments for a replacement") {
    ssa::platform::StartupOptions options;
    options.projectRoot = QStringLiteral("/project/root");
    options.configDir = QStringLiteral("/project/config");
    options.samBaseUrl = QStringLiteral("https://example.invalid/sam");
    const ssa::platform::DesktopApplicationLauncher launcher(options);
    const auto databasePath = ssa::qt::toFileSystemPath(QStringLiteral("/data/alternate.db"));

    const auto arguments = launcher.argumentsForDatabase(databasePath);

    REQUIRE(arguments ==
            QStringList{QStringLiteral("--project-root"), QStringLiteral("/project/root"),
                        QStringLiteral("--config-dir"), QStringLiteral("/project/config"),
                        QStringLiteral("--sam-url"), QStringLiteral("https://example.invalid/sam"),
                        QStringLiteral("--db"), QStringLiteral("/data/alternate.db")});
    REQUIRE_FALSE(arguments.contains(QStringLiteral("--smoke-exit-ms")));
    REQUIRE_FALSE(arguments.contains(QStringLiteral("--screenshot")));
}

TEST_CASE("desktop launcher relaunches a portable copy through its wrapper") {
    // Scan 2026-11-11 (Fable), owner decision E4: relaunching the extracted executable let the
    // first wrapper delete the tree the new instance was running from.
    const auto wrapperFile = std::filesystem::temp_directory_path() / "ssa_portable_wrapper.exe";
    {
        std::ofstream wrapper(wrapperFile);
    }
    const auto wrapper = ssa::qt::toQString(wrapperFile);
    const auto restore = qScopeGuard([&wrapperFile] {
        qunsetenv("SSA_PORTABLE_LAUNCHER");
        std::filesystem::remove(wrapperFile);
    });

    qunsetenv("SSA_PORTABLE_LAUNCHER");
    CHECK(ssa::platform::DesktopApplicationLauncher::relaunchExecutable() ==
          QCoreApplication::applicationFilePath());

    qputenv("SSA_PORTABLE_LAUNCHER", wrapper.toUtf8());
    CHECK(ssa::platform::DesktopApplicationLauncher::relaunchExecutable() == wrapper);

    // A wrapper that no longer exists falls back to the running executable.
    std::filesystem::remove(wrapperFile);
    CHECK(ssa::platform::DesktopApplicationLauncher::relaunchExecutable() ==
          QCoreApplication::applicationFilePath());
}

TEST_CASE("SAM URL builder uses public view contract") {
    const auto url = ssa::platform::SamUrlBuilder::publicSsaUrl(
        QUrl{"https://osprd.itaipu/SAM_SMA/"}, "202600001");

    REQUIRE(url.toString() ==
            "https://osprd.itaipu/SAM_SMA/SSAPublicView.aspx?SerialNumber=202600001&language=pt");
}

TEST_CASE("P114 SAM URL builder replaces an SSA and language already in the base URL") {
    const auto url = ssa::platform::SamUrlBuilder::publicSsaUrl(
        QUrl{"https://osprd.itaipu/SAM_SMA/SSAPublicView.aspx?SerialNumber=111&language=en&x=1"},
        "202600001");

    REQUIRE(
        url.toString() ==
        "https://osprd.itaipu/SAM_SMA/SSAPublicView.aspx?x=1&SerialNumber=202600001&language=pt");
}

TEST_CASE("SAM URL builder keeps a public view page written in another letter case") {
    // Scan 2026-11-11: a lowercase page name got a second SSAPublicView.aspx appended.
    const auto url = ssa::platform::SamUrlBuilder::publicSsaUrl(
        QUrl{"https://osprd.itaipu/SAM_SMA/ssapublicview.aspx"}, "202600001");

    REQUIRE(url.toString() ==
            "https://osprd.itaipu/SAM_SMA/ssapublicview.aspx?SerialNumber=202600001&language=pt");
}

TEST_CASE("P126 SAM site gives the SAM pages and keeps the SAM tabs on the SAM origin") {
    const ssa::platform::SamSite site{QUrl{"https://osprd.itaipu/SAM_SMA/"}};

    CHECK(site.homeUrl() == "https://osprd.itaipu/SAM_SMA/");
    CHECK(site.ssaUrl("202600001") ==
          "https://osprd.itaipu/SAM_SMA/SSAPublicView.aspx?SerialNumber=202600001&language=pt");
    // The same number rule as "Abrir SSA selecionada" in the browser
    // (domain::SsaImportPolicy::isValidNumber since 2026-11-30, 9 digits).
    CHECK_FALSE(site.ssaUrl("").has_value());
    CHECK_FALSE(site.ssaUrl(" 202600001").has_value());
    CHECK_FALSE(site.ssaUrl("12a").has_value());

    // The SAM login posts to Login.aspx on the SAM host itself (measured 2026-11-29).
    CHECK(site.isSamPage("https://OSPRD.itaipu/SAM/Login.aspx"));
    CHECK(site.isSamPage("https://osprd.itaipu:443/SAM/NoPermission.aspx"));
    CHECK(site.isSamPage("about:blank"));
    CHECK_FALSE(site.isSamPage(""));
    // Owner 2026-11-29 (decision A): only the SAM origin, https and the same port.
    CHECK_FALSE(site.isSamPage("http://osprd.itaipu/SAM_SMA/"));
    CHECK_FALSE(site.isSamPage("https://osprd.itaipu:8443/SAM_SMA/"));
    CHECK_FALSE(site.isSamPage("https://example.com/"));
    CHECK_FALSE(site.isSamPage("https://osprd.itaipu.example.com/SAM_SMA/"));
    CHECK_FALSE(site.isSamPage("https://osprd.itaipu@example.com/"));
    CHECK_FALSE(site.isSamPage("https://someone@osprd.itaipu/SAM_SMA/"));
    CHECK_FALSE(site.isSamPage("about:srcdoc"));
    CHECK_FALSE(site.isSamPage("javascript:alert(1)"));
    CHECK_FALSE(site.isSamPage("data:text/html,<b>x</b>"));
    CHECK_FALSE(site.isSamPage("file:///C:/Windows/"));

    // A SAM address without a host never matches a page without one.
    const ssa::platform::SamSite noHost{QUrl{"https:"}};
    CHECK_FALSE(noHost.isSamPage("http:///x"));

    // An http --sam-url loads no SAM page in a tab: only https (decision A).
    const ssa::platform::SamSite plainHttp{QUrl{"http://osprd.itaipu/SAM_SMA/"}};
    CHECK_FALSE(plainHttp.isSamPage("http://osprd.itaipu/SAM_SMA/"));
}

// Owner 2026-11-30 (9a): the SAM tab takes the import rule, exactly nine digits.
TEST_CASE("SAM site gives an SSA page only for a nine-digit number") {
    const ssa::platform::SamSite site{QUrl{"https://osprd.itaipu/SAM_SMA/"}};

    CHECK(site.ssaUrl("202600001").has_value());
    CHECK_FALSE(site.ssaUrl("12345").has_value());
    CHECK_FALSE(site.ssaUrl("20260001").has_value());
    CHECK_FALSE(site.ssaUrl("2026000010").has_value());
}

TEST_CASE("P126 a SAM address with a user name or without a host is refused at startup") {
    for (const char* url : {"https://someone@osprd.itaipu/SAM_SMA/", "https:"}) {
        QCommandLineParser parser;
        addStartupOptions(parser);
        REQUIRE(parser.parse({"ssa_test", "--sam-url", url}));
        CHECK_THROWS_AS(ssa::platform::StartupOptions::fromParser(parser), std::invalid_argument);
    }
}

TEST_CASE("P126 a SAM tab page reaches the browser only as http or https with a host") {
    // All refused before the desktop handler, so no program starts in the test.
    using ssa::platform::SamCommandHandler;
    using ssa::ports::ExternalCommandStatus;
    CHECK(SamCommandHandler::openWebPage("file:///C:/Windows/").status ==
          ExternalCommandStatus::Rejected);
    CHECK(SamCommandHandler::openWebPage("ms-settings:display").status ==
          ExternalCommandStatus::Rejected);
    CHECK(SamCommandHandler::openWebPage("javascript:alert(1)").status ==
          ExternalCommandStatus::Rejected);
    CHECK(SamCommandHandler::openWebPage("https://").status == ExternalCommandStatus::Rejected);
    CHECK(SamCommandHandler::openWebPage("https://someone@example.com/").status ==
          ExternalCommandStatus::Rejected);
}

TEST_CASE("open path policy rejects paths outside allowed roots") {
    const TemporaryDirectoryPair directories;
    const auto insideFile = directories.root / "child.txt";
    const auto outsideFile = directories.outside / "child.txt";
    {
        std::ofstream inside{insideFile};
        std::ofstream external{outsideFile};
    }

    const ssa::platform::OpenPathPolicy policy({directories.root});

    const auto accepted = policy.validate(insideFile);
    const auto rejected = policy.validate(outsideFile);

    REQUIRE(accepted.status == ssa::ports::ExternalCommandStatus::Succeeded);
    REQUIRE(rejected.status == ssa::ports::ExternalCommandStatus::Rejected);
}

// Review of pull request 13: the opener resolved the request a second time after the policy had
// checked it. The policy now hands over the path it checked.
TEST_CASE("open path policy returns the resolved path it checked, and only on success") {
    const TemporaryDirectoryPair directories;
    {
        std::ofstream inside{directories.root / "anexo.pdf"};
        std::ofstream program{directories.root / "anexo.exe"};
    }
    const ssa::platform::OpenPathPolicy policy({directories.root});

    std::filesystem::path resolved;
    const auto accepted =
        policy.validate(directories.root / "missing" / ".." / "anexo.pdf", &resolved);
    REQUIRE(accepted.status == ssa::ports::ExternalCommandStatus::Succeeded);
    CHECK(resolved == std::filesystem::weakly_canonical(directories.root) / "anexo.pdf");

    std::filesystem::path untouched{"untouched"};
    const auto rejected = policy.validate(directories.root / "anexo.exe", &untouched);
    REQUIRE(rejected.status == ssa::ports::ExternalCommandStatus::Rejected);
    CHECK(untouched == std::filesystem::path{"untouched"});
}

// Audit 2026-12-01 night (C2): the opener resolved the request before validating it, so a relative
// path became absolute and passed while the current folder was inside an allowed root.
TEST_CASE("local opener rejects a relative path and control characters before resolving them") {
    const TemporaryDirectoryPair directories;
    {
        std::ofstream inside{directories.root / "child.txt"};
    }
    const ssa::platform::LocalOpenCommandHandler opener(
        {}, ssa::platform::OpenPathPolicy({directories.root}));
    const CurrentDirectoryGuard currentDirectory{QString::fromStdString(directories.root.string())};
    const auto relative = opener.preparePath("child.txt")();
    const auto control = opener.preparePath((directories.root / "chi\nld.txt").string())();

    CHECK(relative.status == ssa::ports::ExternalCommandStatus::Rejected);
    CHECK(relative.diagnostic == "path must be absolute");
    CHECK(control.status == ssa::ports::ExternalCommandStatus::Rejected);
    CHECK(control.diagnostic == "path contains illegal control characters");
}

TEST_CASE("open path policy rejects filesystem root as allowed root") {
    const TemporaryDirectoryPair directories;
    const auto insideFile = directories.root / "child.txt";
    {
        std::ofstream inside{insideFile};
    }

    const ssa::platform::OpenPathPolicy policy({insideFile.root_path()});

    const auto rejected = policy.validate(insideFile);

    REQUIRE(rejected.status == ssa::ports::ExternalCommandStatus::Rejected);
}

TEST_CASE("open path policy accepts new paths under existing allowed roots") {
    const TemporaryDirectoryPair directories;
    const ssa::platform::OpenPathPolicy policy({directories.root});

    const auto accepted = policy.validate(directories.root / "new-file.txt");
    const auto acceptedNested = policy.validate(directories.root / "missing" / "new-file.txt");
    const auto rejectedEscape =
        policy.validate(directories.root / "missing" / ".." / ".." / "blocked.txt");

    REQUIRE(accepted.status == ssa::ports::ExternalCommandStatus::Succeeded);
    REQUIRE(acceptedNested.status == ssa::ports::ExternalCommandStatus::Succeeded);
    REQUIRE(rejectedEscape.status == ssa::ports::ExternalCommandStatus::Rejected);
}

TEST_CASE("open path policy never opens a program or script, even under an allowed root") {
    // Owner 2026-11-30: the SAM downloads list opens files through OpenPath, so the trust
    // boundary refuses what would run, whatever the case of its extension.
    using ssa::ports::ExternalCommandStatus;
    const TemporaryDirectoryPair directories;
    const auto document = directories.root / "anexo.pdf";
    const auto program = directories.root / "Setup.EXE";
    {
        std::ofstream documentFile{document};
        std::ofstream programFile{program};
    }
    const ssa::platform::OpenPathPolicy policy({directories.root});

    CHECK(policy.validate(document).status == ExternalCommandStatus::Succeeded);
    CHECK(policy.validate(program).status == ExternalCommandStatus::Rejected);
    for (const char* name : {"a.msi", "a.Bat", "a.cmd", "a.ps1", "a.vbs", "a.js", "a.scr", "a.com",
                             "run.sh", "a.AppImage", "a.deb", "a.dmg", "a.pkg"}) {
        CHECK(policy.validate(directories.root / name).status == ExternalCommandStatus::Rejected);
    }
}

TEST_CASE("open path policy with the downloads folder root opens a SAM download, never a program") {
    // The desktop factory adds this folder (the SAM web profile's download path) to the roots.
    using ssa::ports::ExternalCommandStatus;
    const auto downloads = ssa::qt::toFileSystemPath(
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    REQUIRE(downloads.is_absolute());
    // The SAM creates the folder on its first download; CI runners (GitHub Linux) have none, and
    // since ea166f0 a missing folder is judged by its name (owner 2026-11-30: create it here).
    std::filesystem::create_directories(downloads);
    const ssa::platform::OpenPathPolicy policy({downloads});

    CHECK(policy.validate(downloads).status == ExternalCommandStatus::Succeeded);
    CHECK(policy.validate(downloads / "anexo.pdf").status == ExternalCommandStatus::Succeeded);
    CHECK(policy.validate(downloads / "anexo.exe").status == ExternalCommandStatus::Rejected);
}

TEST_CASE("open path policy opens a folder whatever its name, and on Linux never an executable") {
    // Review 2026-11-30: "Abrir pasta" of a folder named like a program was refused; on Linux and
    // macOS a file runs by its execute permission, not by its name.
    using ssa::ports::ExternalCommandStatus;
    const TemporaryDirectoryPair directories;
    const auto folder = directories.root / "Relatorios.app";
    std::filesystem::create_directories(folder);
    // Owner 2026-11-30 (decision a): only listed types open, so the plain file got ".txt"; it
    // was "LEIAME", which the list now refuses by name before the permission is read.
    const auto plain = directories.root / "LEIAME.txt";
    {
        std::ofstream plainFile{plain};
    }
    const ssa::platform::OpenPathPolicy policy({directories.root});

#ifdef __APPLE__
    // Audit 2026-12-01 (E1, owner approved lot B): macOS runs a bundle folder on open.
    CHECK(policy.validate(folder).status == ExternalCommandStatus::Rejected);
#else
    CHECK(policy.validate(folder).status == ExternalCommandStatus::Succeeded);
#endif
    CHECK(policy.validate(plain).status == ExternalCommandStatus::Succeeded);
#ifndef _WIN32
    std::filesystem::permissions(plain, std::filesystem::perms::owner_exec,
                                 std::filesystem::perm_options::add);
    CHECK(policy.validate(plain).status == ExternalCommandStatus::Rejected);
#endif
}

TEST_CASE("open path policy opens a plain folder, and on macOS never a bundle folder") {
    // Audit 2026-12-01 (E1): .app, .workflow, .prefPane and the like are folders macOS runs.
    using ssa::ports::ExternalCommandStatus;
    const TemporaryDirectoryPair directories;
    const ssa::platform::OpenPathPolicy policy({directories.root});
    const auto plain = directories.root / "Relatorios 2026";
    std::filesystem::create_directories(plain);
    CHECK(policy.validate(plain).status == ExternalCommandStatus::Succeeded);
    for (const char* name :
         {"Ferramenta.APP", "Rotina.workflow", "Painel.prefPane", "Acao.action"}) {
        const auto bundle = directories.root / name;
        std::filesystem::create_directories(bundle);
#ifdef __APPLE__
        CHECK(policy.validate(bundle).status == ExternalCommandStatus::Rejected);
#else
        CHECK(policy.validate(bundle).status == ExternalCommandStatus::Succeeded);
#endif
    }
}

TEST_CASE("open path policy opens only the listed document types") {
    // Owner 2026-11-30 (decision a, after the audit): a file opens with its default application
    // only when it is one of the listed types; anything else opens only as its folder.
    using ssa::ports::ExternalCommandStatus;
    const TemporaryDirectoryPair directories;
    const ssa::platform::OpenPathPolicy policy({directories.root});
    for (const char* name : {"anexo.pdf", "tabela.XLSX", "foto.jpeg", "foto.tiff", "pagina.mhtml",
                             "dados.json", "pacote.zip"}) {
        const auto path = directories.root / name;
        {
            std::ofstream file{path};
        }
        INFO(name);
        CHECK(policy.validate(path).status == ExternalCommandStatus::Succeeded);
    }
    for (const char* name :
         {"notas.md", "LEIAME", "desenho.svg", "foto.webp", "macro.docm", "consulta.iqy"}) {
        const auto path = directories.root / name;
        {
            std::ofstream file{path};
        }
        INFO(name);
        CHECK(policy.validate(path).status == ExternalCommandStatus::Rejected);
    }
}

// P178: with a console the code page is UTF-8 while the object lives and the old one comes back
// after; with no console (a test runner without one) nothing changes and nothing is refused.
TEST_CASE("P178 UTF-8 console output gives the console its code page back") {
#ifdef _WIN32
    const UINT before = GetConsoleOutputCP();
    {
        const ssa::platform::Utf8ConsoleOutput utf8Console;
        CHECK_FALSE(utf8Console.refused());
        CHECK(GetConsoleOutputCP() == (before == 0 ? 0U : static_cast<UINT>(CP_UTF8)));
    }
    CHECK(GetConsoleOutputCP() == before);
#else
    const ssa::platform::Utf8ConsoleOutput utf8Console;
    CHECK_FALSE(utf8Console.refused());
#endif
}
