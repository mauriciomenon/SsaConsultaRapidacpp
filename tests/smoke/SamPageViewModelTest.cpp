// QtTest tests of the SAM tabs view model (P126): availability, SSA page, PDF name, saved files.
#include "presentation/SamPageViewModel.h"
#include "platform/SamSite.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

    class FakeSamSite final : public ssa::ports::ISamSitePort {
      public:
        [[nodiscard]] std::string homeUrl() const override {
            return "https://sam.example/SAM_SMA/";
        }
        [[nodiscard]] std::optional<std::string>
        ssaUrl(const std::string_view ssaNumber) const override {
            if (ssaNumber != "202600001") {
                return std::nullopt;
            }
            return "https://sam.example/SAM_SMA/SSAPublicView.aspx?SerialNumber=202600001";
        }
        [[nodiscard]] bool isSamPage(const std::string_view url) const override {
            return url.starts_with("https://sam.example/");
        }
        // The "Abrir" rule is tested through the real SamSite (realSite below), never here.
        [[nodiscard]] bool canOpenFile(const std::string_view) const override {
            return false;
        }
        // The file name rule is tested through the real SamSite too (P132 h).
        [[nodiscard]] std::string fileNameStem(const std::string_view title) const override {
            return std::string{title};
        }
    };

    std::shared_ptr<const ssa::ports::ISamSitePort> realSite() {
        return std::make_shared<const ssa::platform::SamSite>(
            QUrl{QStringLiteral("https://sam.example/SAM_SMA/")});
    }

    class FakeSavedFiles final : public ssa::ports::ISamSavedFilesPort {
      public:
        void append(const ssa::ports::SamSavedFile& file) override {
            if (fail) {
                throw std::runtime_error("disk full");
            }
            files.push_back(file);
        }
        bool fail{false};
        std::vector<ssa::ports::SamSavedFile> files;
    };

    class SamPageViewModelTest final : public QObject {
        Q_OBJECT

      private slots:
        void without_ports_the_sam_tabs_are_unavailable() {
            const ssa::presentation::SamPageViewModel model{nullptr, nullptr};
            QVERIFY(!model.available());
            QVERIFY(model.homeUrl().isEmpty());
            QVERIFY(model.ssaUrl(QStringLiteral("202600001")).isEmpty());
            QVERIFY(!model.isSamPage(QUrl{QStringLiteral("https://sam.example/")}));
        }

        void ssa_page_and_sam_check_come_from_the_site_port() {
            const ssa::presentation::SamPageViewModel model{std::make_shared<const FakeSamSite>(),
                                                            std::make_shared<FakeSavedFiles>()};
            QVERIFY(model.available());
            QCOMPARE(model.homeUrl(), QUrl{QStringLiteral("https://sam.example/SAM_SMA/")});
            QCOMPARE(model.ssaUrl(QStringLiteral("202600001")),
                     QUrl{QStringLiteral(
                         "https://sam.example/SAM_SMA/SSAPublicView.aspx?SerialNumber=202600001")});
            QVERIFY(model.ssaUrl(QStringLiteral("12a")).isEmpty());
            QVERIFY(model.isSamPage(QUrl{QStringLiteral("https://sam.example/SAM/Login.aspx")}));
            QVERIFY(!model.isSamPage(QUrl{QStringLiteral("https://other.example/")}));
        }

        // P132 (h), owner 2026-12-01: the rule moved to SamSite, so this slot uses the real one.
        void pdf_name_drops_characters_a_windows_file_name_cannot_hold() {
            const ssa::presentation::SamPageViewModel model{realSite(),
                                                            std::make_shared<FakeSavedFiles>()};
            const QString folder = QDir::tempPath();
            const QRegularExpression stamp{
                QStringLiteral("_\\d{4}-\\d{2}-\\d{2}_\\d{2}-\\d{2}-\\d{2}-\\d{3}\\.pdf$")};

            const QString named =
                model.pdfFilePath(folder, QStringLiteral("SSA 1/2: \"Relatorio\"*?.."));
            QCOMPARE(QFileInfo{named}.absolutePath(), QFileInfo{folder}.absoluteFilePath());
            QVERIFY2(
                QFileInfo{named}.fileName().startsWith(QStringLiteral("SSA 1_2_ _Relatorio___")),
                qPrintable(named));
            QVERIFY2(stamp.match(named).hasMatch(), qPrintable(named));

            const QString untitled = model.pdfFilePath(folder, QStringLiteral("  "));
            QVERIFY2(QFileInfo{untitled}.fileName().startsWith(QStringLiteral("SAM_")),
                     qPrintable(untitled));

            // The limit of 80 falls inside the last character, which takes two code units.
            const QString filler(79, QLatin1Char('a'));
            const QString cut = model.pdfFilePath(folder, filler + QStringLiteral("\U0001F4C4"));
            QVERIFY2(QFileInfo{cut}.fileName().startsWith(filler + QLatin1Char('_')),
                     qPrintable(cut));
        }

        void saved_file_goes_to_the_history_and_a_failure_shows() {
            const auto savedFiles = std::make_shared<FakeSavedFiles>();
            ssa::presentation::SamPageViewModel model{std::make_shared<const FakeSamSite>(),
                                                      savedFiles};
            QSignalSpy errorChanged{&model, &ssa::presentation::SamPageViewModel::lastErrorChanged};
            // Owner 2026-12-04: the line is written on a worker; the answer comes by signal.
            QSignalSpy recorded{&model, &ssa::presentation::SamPageViewModel::savedFileRecorded};

            model.recordSavedFile(QStringLiteral("download"),
                                  QUrl{QStringLiteral("https://sam.example/anexo.pdf")},
                                  QStringLiteral("C:/Users/x/Downloads/anexo.pdf"));
            QTRY_COMPARE_WITH_TIMEOUT(recorded.count(), 1, 5000);
            QCOMPARE(savedFiles->files.size(), std::size_t{1});
            QCOMPARE(savedFiles->files.front().kind, std::string{"download"});
            QCOMPARE(savedFiles->files.front().sourceUrl,
                     std::string{"https://sam.example/anexo.pdf"});
            QCOMPARE(QString::fromStdString(savedFiles->files.front().filePath),
                     QDir::toNativeSeparators(QStringLiteral("C:/Users/x/Downloads/anexo.pdf")));
            QVERIFY(!savedFiles->files.front().savedAt.empty());
            QVERIFY(model.lastError().isEmpty());

            savedFiles->fail = true;
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression{QStringLiteral("history not written")});
            model.recordSavedFile(QStringLiteral("pdf"),
                                  QUrl{QStringLiteral("https://sam.example/")},
                                  QStringLiteral("C:/x.pdf"));
            QTRY_COMPARE_WITH_TIMEOUT(recorded.count(), 2, 5000);
            // The screen gets a fixed text; the system error stays in the log.
            QVERIFY(!model.lastError().isEmpty());
            QVERIFY(!model.lastError().contains(QStringLiteral("disk full")));
            QCOMPARE(errorChanged.count(), 1);
            QCOMPARE(recorded.at(1).at(0).toString(),
                     QDir::toNativeSeparators(QStringLiteral("C:/x.pdf")));
            QCOMPARE(recorded.at(1).at(1).toString(), model.lastError());

            savedFiles->fail = false;
            model.recordSavedFile(QStringLiteral("pdf"),
                                  QUrl{QStringLiteral("https://sam.example/")},
                                  QStringLiteral("C:/x.pdf"));
            QTRY_COMPARE_WITH_TIMEOUT(recorded.count(), 3, 5000);
            QVERIFY(model.lastError().isEmpty());
            QCOMPARE(errorChanged.count(), 2);

            const QString where =
                model.recordDownload(QUrl{QStringLiteral("https://sam.example/b.xlsx")},
                                     QStringLiteral("C:/D"), QStringLiteral("b.xlsx"));
            QCOMPARE(where, QDir::toNativeSeparators(QStringLiteral("C:/D/b.xlsx")));
            QTRY_COMPARE_WITH_TIMEOUT(recorded.count(), 4, 5000);
            QCOMPARE(savedFiles->files.back().kind, std::string{"download"});
            QCOMPARE(QString::fromStdString(savedFiles->files.back().filePath), where);
        }

        // Owner 2026-12-04 (P148 o7): the lines are written off the GUI thread, in the order of
        // the saves, and each counts as a transfer until written, so closing waits for it.
        void history_lines_keep_the_order_and_count_until_written() {
            const auto savedFiles = std::make_shared<FakeSavedFiles>();
            ssa::presentation::SamPageViewModel model{std::make_shared<const FakeSamSite>(),
                                                      savedFiles};
            QSignalSpy recorded{&model, &ssa::presentation::SamPageViewModel::savedFileRecorded};
            const QUrl source{QStringLiteral("https://sam.example/")};

            for (const char* name : {"C:/D/1.pdf", "C:/D/2.pdf", "C:/D/3.pdf"}) {
                model.recordSavedFile(QStringLiteral("pdf"), source, QString::fromLatin1(name));
            }
            QCOMPARE(model.activeTransfers(), 3);
            QTRY_COMPARE_WITH_TIMEOUT(recorded.count(), 3, 5000);
            QCOMPARE(model.activeTransfers(), 0);
            QCOMPARE(savedFiles->files.size(), std::size_t{3});
            for (int index = 0; index < 3; ++index) {
                const QString expected =
                    QDir::toNativeSeparators(QStringLiteral("C:/D/%1.pdf").arg(index + 1));
                QCOMPARE(QString::fromStdString(
                             savedFiles->files.at(static_cast<std::size_t>(index)).filePath),
                         expected);
                QCOMPARE(recorded.at(index).at(0).toString(), expected);
            }
        }

        // Item 8: the PDF path reaches the bar and the history in the system's own spelling.
        void pdf_path_uses_the_system_separators() {
            const ssa::presentation::SamPageViewModel model{std::make_shared<const FakeSamSite>(),
                                                            std::make_shared<FakeSavedFiles>()};
            const QString path = model.pdfFilePath(QStringLiteral("C:/Users/x/Downloads"),
                                                   QStringLiteral("Relatorio"));
            QCOMPARE(path, QDir::toNativeSeparators(path));
#ifdef Q_OS_WIN
            QVERIFY2(!path.contains(QChar{'/'}), qPrintable(path));
#endif
        }

        // Item 9d: each download or print counts from its start to its end, and an end without
        // a start never counts below zero.
        void downloads_and_prints_in_progress_are_counted() {
            ssa::presentation::SamPageViewModel model{std::make_shared<const FakeSamSite>(),
                                                      std::make_shared<FakeSavedFiles>()};
            QSignalSpy changed{&model,
                               &ssa::presentation::SamPageViewModel::activeTransfersChanged};
            QCOMPARE(model.activeTransfers(), 0);
            model.transferStarted();
            model.transferStarted();
            QCOMPARE(model.activeTransfers(), 2);
            model.transferFinished();
            QCOMPARE(model.activeTransfers(), 1);
            model.transferFinished();
            QCOMPARE(model.activeTransfers(), 0);
            model.transferFinished();
            QCOMPARE(model.activeTransfers(), 0);
            QCOMPARE(changed.count(), 4);
        }

        // Owner 2026-11-30: "Abrir" never runs a program or script, in any case or spelling.
        // Owner 2026-11-30 (decision a, after the audit): only the listed document types open,
        // so "LEIAME" (no extension) moved from the second list to the first.
        void a_program_or_script_is_never_offered_to_open() {
            const ssa::presentation::SamPageViewModel model{realSite(),
                                                            std::make_shared<FakeSavedFiles>()};
            for (const char* name : {"setup.exe", "SETUP.EXE", "a.msi",       "a.bat",
                                     "a.Cmd",     "a.ps1",     "a.vbs",       "a.js",
                                     "a.scr",     "a.com",     "a.sh",        "a.AppImage",
                                     "a.deb",     "a.dmg",     "a.pkg",       "relatorio.pdf.exe",
                                     "a.exe.",    "a.exe ",    "a.txt:b.exe", "LEIAME"}) {
                QVERIFY2(!model.canOpenFile(QStringLiteral("C:/D/") + QString::fromLatin1(name)),
                         name);
            }
            for (const char* name : {"anexo.pdf", "planilha.XLSX", "pagina.mhtml",
                                     "relatorio.exe.pdf", "script.json"}) {
                QVERIFY2(model.canOpenFile(QStringLiteral("C:/D/") + QString::fromLatin1(name)),
                         name);
            }
            QVERIFY(!model.canOpenFile(QString{}));
        }

        // Review 2026-11-30: more Windows types that run or mount are never opened, and a colon
        // is refused only on Windows (an NTFS stream there, an ordinary character elsewhere).
        void disk_images_and_libraries_are_never_opened_and_a_colon_only_on_windows() {
            const ssa::presentation::SamPageViewModel model{realSite(),
                                                            std::make_shared<FakeSavedFiles>()};
            for (const char* name : {"a.dll", "a.ISO", "a.img", "a.vhd", "a.vhdx", "a.cab",
                                     "a.psm1", "a.inf", "a.diagcab", "a.library-ms"}) {
                QVERIFY2(!model.canOpenFile(QStringLiteral("C:/D/") + QString::fromLatin1(name)),
                         name);
            }
#ifdef _WIN32
            QVERIFY(!model.canOpenFile(QStringLiteral("C:/D/relatorio_14:30.pdf")));
#else
            QVERIFY(model.canOpenFile(QStringLiteral("/d/relatorio_14:30.pdf")));
#endif
        }

        // External audit 2026-11-30 (lot 3 ordered by the owner); design choice from the audit,
        // not asked to the owner: the rule on real files, through the real SamSite, so the
        // downloads list never enables "Abrir" for a file the OpenPath command then refuses.
        void only_the_listed_types_open_and_never_a_file_that_can_run() {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const ssa::presentation::SamPageViewModel model{realSite(),
                                                            std::make_shared<FakeSavedFiles>()};
            const auto created = [&directory](const char* name) {
                const QString path = directory.filePath(QString::fromLatin1(name));
                QFile file{path};
                return file.open(QIODevice::WriteOnly) ? path : QString{};
            };
            for (const char* name : {"anexo.pdf", "foto.JPEG", "digitalizado.tiff", "dados.csv"}) {
                const QString path = created(name);
                QVERIFY2(!path.isEmpty() && model.canOpenFile(path), name);
            }
            for (const char* name :
                 {"setup.exe", "notas.md", "LEIAME", "desenho.svg", "foto.webp"}) {
                const QString path = created(name);
                QVERIFY2(!path.isEmpty() && !model.canOpenFile(path), name);
            }
#ifndef Q_OS_WIN
            // Linux and macOS run a file by its execute permission, whatever its name.
            const QString runnable = directory.filePath(QStringLiteral("anexo.pdf"));
            QVERIFY(QFile::setPermissions(runnable,
                                          QFile::permissions(runnable) | QFileDevice::ExeOwner));
            QVERIFY(!model.canOpenFile(runnable));
#endif
        }
    };

} // namespace

QTEST_GUILESS_MAIN(SamPageViewModelTest)
#include "SamPageViewModelTest.moc"
