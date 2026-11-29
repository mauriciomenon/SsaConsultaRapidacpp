// Catch2 tests of startup and platform rules: project root, install guide, relaunch, SAM URL.
#include "platform/AppPaths.h"
#include "platform/DesktopApplicationLauncher.h"
#include "platform/DesktopExternalCommandPort.h"
#include "platform/OpenPathPolicy.h"
#include "platform/SamPageLinks.h"
#include "platform/SamUrlBuilder.h"
#include "platform/StartupOptions.h"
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

TEST_CASE("P126 SAM page links load the SAM pages and keep the in-app page on the SAM host") {
    const ssa::platform::SamPageLinks links{QUrl{"https://osprd.itaipu/SAM_SMA/"}};

    CHECK(links.homeUrl().toString() == "https://osprd.itaipu/SAM_SMA/");
    CHECK(links.ssaUrl(" 202600001 ").toString() ==
          "https://osprd.itaipu/SAM_SMA/SSAPublicView.aspx?SerialNumber=202600001&language=pt");

    // The SAM login form is on the SAM host itself, over http or https, in any letter case.
    CHECK_FALSE(links.isOutsideSam(QUrl{"https://OSPRD.itaipu/SAM_SMA/Default.aspx"}));
    CHECK_FALSE(links.isOutsideSam(QUrl{"http://osprd.itaipu/SAM_SMA/"}));
    CHECK_FALSE(links.isOutsideSam(QUrl{"about:blank"}));
    CHECK_FALSE(links.isOutsideSam(QUrl{}));
    CHECK(links.isOutsideSam(QUrl{"https://example.com/"}));
    CHECK(links.isOutsideSam(QUrl{"https://osprd.itaipu.example.com/SAM_SMA/"}));
    CHECK(links.isOutsideSam(QUrl{"file:///C:/Windows/"}));

    // Refused before the desktop handler, so no program starts in the test.
    CHECK_FALSE(links.openInBrowser(QUrl{"file:///C:/Windows/"}));
    CHECK_FALSE(links.openInBrowser(QUrl{"ms-settings:display"}));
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
