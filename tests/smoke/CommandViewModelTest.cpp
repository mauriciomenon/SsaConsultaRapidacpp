// QtTest tests of CommandViewModel: with a scripted port (threads, exceptions, exit) and with the
// real desktop port, whose addresses a URL handler of the test catches, so nothing opens.
#include "presentation/CommandViewModel.h"
#include "platform/DesktopExternalCommandPort.h"
#include "ports/IExternalCommandPort.h"
#include "presentation/BackgroundTask.h"
#include "qt/FilesystemPath.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QObject>
#include <QScopeGuard>
#include <QSemaphore>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QUrl>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace {

    using ssa::platform::DesktopExternalCommandPort;
    using ssa::ports::ExternalCommand;
    using ssa::ports::ExternalCommandKind;
    using ssa::ports::ExternalCommandResult;
    using ssa::ports::ExternalCommandStatus;
    using ssa::ports::PreparedCommand;
    using ssa::presentation::CommandViewModel;

    [[nodiscard]] QUrl samHome() {
        return QUrl{QStringLiteral("https://sam.example/SAM_SMA/")};
    }

    class ScriptedPort final : public ssa::ports::IExternalCommandPort {
      public:
        using Script = std::function<PreparedCommand()>;

        explicit ScriptedPort(Script script) : script_(std::move(script)) {}

        [[nodiscard]] PreparedCommand prepare(const ExternalCommand&) const override {
            return script_();
        }

      private:
        Script script_;
    };

    // Checks that wait, as those of a network folder that does not answer.
    struct HeldChecks final {
        // A check that nobody releases ends by itself, so a failed test does not hang.
        static constexpr std::chrono::seconds kLongestHold{5};

        QSemaphore release;
        std::atomic_int started{0};
        std::atomic_int opened{0};
        std::atomic<Qt::HANDLE> checkThread{nullptr};
        std::atomic<Qt::HANDLE> openThread{nullptr};

        [[nodiscard]] PreparedCommand run() {
            checkThread = QThread::currentThreadId();
            ++started;
            static_cast<void>(release.tryAcquire(1, kLongestHold));
            return [this]() -> ExternalCommandResult {
                openThread = QThread::currentThreadId();
                ++opened;
                return {};
            };
        }
    };

    // Receives the addresses the system would open.
    class AddressCatcher final : public QObject {
        Q_OBJECT

      public:
        AddressCatcher() {
            for (const auto& scheme : schemes_) {
                QDesktopServices::setUrlHandler(scheme, this, "open");
            }
        }
        ~AddressCatcher() override {
            for (const auto& scheme : schemes_) {
                QDesktopServices::unsetUrlHandler(scheme);
            }
        }

        QList<QUrl> urls;

      public slots:
        void open(const QUrl& url) {
            urls.append(url);
        }

      private:
        const QStringList schemes_{QStringLiteral("file"), QStringLiteral("https")};
    };

    // The folders and the guide of a program installed in a temporary folder.
    class DesktopFolders final {
      public:
        DesktopFolders() : root_(QFileInfo{directory_.path()}.canonicalFilePath()) {
            ready_ = directory_.isValid() && root_.mkdir(QStringLiteral("entrada")) &&
                     root_.mkdir(QStringLiteral("processados")) &&
                     root_.mkdir(QStringLiteral("redundantes")) && createGuide();
        }

        [[nodiscard]] bool ready() const {
            return ready_;
        }
        [[nodiscard]] QString path(const QString& name) const {
            return root_.filePath(name);
        }
        [[nodiscard]] std::shared_ptr<DesktopExternalCommandPort> port() const {
            const auto native = [this](const QString& name) {
                return ssa::qt::toFileSystemPath(path(name));
            };
            return std::make_shared<DesktopExternalCommandPort>(
                samHome(),
                ssa::platform::LocalOpenPaths{
                    native(QStringLiteral("entrada")), native(QStringLiteral("processados")),
                    native(QStringLiteral("redundantes")), native(QStringLiteral("guia.txt"))},
                std::vector<std::filesystem::path>{ssa::qt::toFileSystemPath(root_.path())});
        }

      private:
        [[nodiscard]] bool createGuide() const {
            QFile guide{path(QStringLiteral("guia.txt"))};
            return guide.open(QIODevice::WriteOnly);
        }

        QTemporaryDir directory_;
        QDir root_;
        bool ready_{false};
    };

    class CommandViewModelTest final : public QObject {
        Q_OBJECT

      private slots:
        // P200: the checks of "Abrir pasta" stopped the screen while a network folder did not
        // answer.
        void the_checks_run_on_a_worker_and_the_command_on_the_gui_thread() {
            HeldChecks checks;
            CommandViewModel model{
                std::make_shared<ScriptedPort>([&checks] { return checks.run(); })};
            const auto settle = qScopeGuard([&checks] { endChecks(checks); });
            QStringList order;
            connect(&model, &CommandViewModel::runningChanged, this, [&model, &order] {
                order << (model.running() ? QStringLiteral("running") : QStringLiteral("ended"));
            });
            connect(&model, &CommandViewModel::lastResultChanged, this,
                    [&order] { order << QStringLiteral("result"); });

            model.openPath(QStringLiteral("anexo.pdf"));
            QTRY_COMPARE(checks.started.load(), 1);
            QVERIFY(model.running());
            // One at a time: not even checked while the first one waits.
            model.openInputFolder();
            checks.release.release();

            QTRY_VERIFY(!model.running());
            QCOMPARE(checks.started.load(), 1);
            QCOMPARE(checks.opened.load(), 1);
            QVERIFY(checks.checkThread.load() != QThread::currentThreadId());
            QVERIFY(checks.openThread.load() == QThread::currentThreadId());
            QCOMPARE(order, (QStringList{QStringLiteral("running"), QStringLiteral("ended"),
                                         QStringLiteral("result")}));
            QVERIFY(model.lastSucceeded());
            QCOMPARE(model.lastStatus(), QStringLiteral("succeeded"));
        }

        void a_model_destroyed_during_the_checks_never_runs_the_command() {
            HeldChecks checks;
            const auto settle = qScopeGuard([&checks] { endChecks(checks); });
            auto model = std::make_unique<CommandViewModel>(
                std::make_shared<ScriptedPort>([&checks] { return checks.run(); }));
            model->openInputFolder();
            QTRY_COMPARE(checks.started.load(), 1);

            model.reset();
            checks.release.release();

            QTRY_COMPARE(ssa::presentation::backgroundTasksRunning().load(), 0);
            QCoreApplication::processEvents();
            QCOMPARE(checks.opened.load(), 0);
        }

        void an_exception_ends_the_command_with_a_public_text_data() {
            QTest::addColumn<bool>("inTheChecks");
            QTest::newRow("in the checks") << true;
            QTest::newRow("in the command") << false;
        }

        void an_exception_ends_the_command_with_a_public_text() {
            QFETCH(const bool, inTheChecks);
            CommandViewModel model{
                std::make_shared<ScriptedPort>([inTheChecks]() -> PreparedCommand {
                    if (inTheChecks) {
                        throw std::runtime_error("disk is gone");
                    }
                    return
                        []() -> ExternalCommandResult { throw std::runtime_error("disk is gone"); };
                })};
            QTest::ignoreMessage(QtWarningMsg, inTheChecks
                                                   ? "External command check failed: disk is gone"
                                                   : "External command failed: disk is gone");

            model.openSamHome();

            QTRY_VERIFY(!model.running());
            QVERIFY(!model.lastSucceeded());
            QCOMPARE(model.lastStatus(), QStringLiteral("failed"));
            QCOMPARE(model.lastMessage(),
                     QStringLiteral("N\u00E3o foi poss\u00EDvel executar o comando"));
        }

        void every_command_of_the_real_port_opens_its_own_address() {
            const DesktopFolders folders;
            QVERIFY(folders.ready());
            AddressCatcher catcher;
            CommandViewModel model{folders.port()};
            const auto localFile = [&folders](const QString& name) {
                return QUrl::fromLocalFile(folders.path(name));
            };
            const QUrl page{QStringLiteral("https://sam.example/SAM_SMA/Home.aspx?x=1")};
            struct Command final {
                std::function<void()> ask;
                QUrl opened;
            };
            const std::vector<Command> commands{
                {[&model] { model.openSamHome(); }, samHome()},
                {[&model] { model.openSsa(QStringLiteral("202600001")); },
                 QUrl{QStringLiteral("https://sam.example/SAM_SMA/SSAPublicView.aspx"
                                     "?SerialNumber=202600001&language=pt")}},
                {[&model, &page] { model.openWebPage(page); }, page},
                {[&model] { model.openInputFolder(); }, localFile(QStringLiteral("entrada"))},
                {[&model] { model.openProcessedFolder(); },
                 localFile(QStringLiteral("processados"))},
                {[&model] { model.openRedundantFolder(); },
                 localFile(QStringLiteral("redundantes"))},
                {[&model] { model.openInstallationGuide(); },
                 localFile(QStringLiteral("guia.txt"))},
                // The path opened is the resolved one.
                {[&model, &folders] {
                     model.openPath(folders.path(QStringLiteral("entrada/../guia.txt")));
                 },
                 localFile(QStringLiteral("guia.txt"))},
            };
            for (const auto& command : commands) {
                catcher.urls.clear();
                command.ask();
                QTRY_VERIFY(!model.running());
                QVERIFY2(model.lastSucceeded(), qPrintable(model.lastMessage()));
                QCOMPARE(catcher.urls, QList<QUrl>{command.opened});
            }
        }

        // docs/contracts/gui-behavior.md: a public error never carries the text of the program;
        // that one goes to the log.
        void a_refusal_of_the_real_port_says_why_in_the_words_of_the_screen() {
            const DesktopFolders folders;
            QVERIFY(folders.ready());
            const QTemporaryDir outside;
            QVERIFY(outside.isValid());
            AddressCatcher catcher;
            CommandViewModel model{folders.port()};
            struct Refusal final {
                std::function<void()> ask;
                QString text;
                const char* logged;
            };
            const std::vector<Refusal> refusals{
                {[&model] { model.openPath(QStringLiteral("guia.txt")); },
                 QStringLiteral("Caminho inv\u00E1lido"),
                 "External command not done: path must be absolute"},
                {[&model, &outside] { model.openPath(outside.path()); },
                 QStringLiteral("O caminho est\u00E1 fora das pastas permitidas"),
                 "External command not done: path is outside allowed roots"},
                {[&model, &folders] { model.openPath(folders.path(QStringLiteral("setup.exe"))); },
                 QStringLiteral("O programa n\u00E3o abre esse tipo de arquivo"),
                 "External command not done: path is not a document type the program opens"},
                {[&model] { model.openSsa(QStringLiteral("12")); },
                 QStringLiteral("O n\u00FAmero da SSA deve ter 9 d\u00EDgitos"),
                 "External command not done: ssa_number must be 9 digits"},
                {[&model] { model.openWebPage(QUrl{QStringLiteral("file:///C:/Windows/")}); },
                 QStringLiteral("S\u00F3 abre no navegador um endere\u00E7o http ou https"),
                 "External command not done: only an http or https page with a host opens in the "
                 "browser"},
            };
            for (const auto& refusal : refusals) {
                QTest::ignoreMessage(QtWarningMsg, refusal.logged);
                refusal.ask();
                QTRY_VERIFY(!model.running());
                QCOMPARE(model.lastMessage(), refusal.text);
                QCOMPARE(model.lastStatus(), QStringLiteral("rejected"));
                QVERIFY(!model.lastSucceeded());
            }
            QCOMPARE(catcher.urls, QList<QUrl>{});
        }

        void a_command_of_the_real_port_opens_nothing_outside_the_gui_thread() {
            const DesktopFolders folders;
            QVERIFY(folders.ready());
            AddressCatcher catcher;
            const auto port = folders.port();
            const auto open = port->prepare({ExternalCommandKind::OpenInputFolder, {}});

            ExternalCommandResult result;
            std::thread([&open, &result] { result = open(); }).join();

            QVERIFY(result.status == ExternalCommandStatus::Rejected);
            QCOMPARE(QString::fromStdString(result.diagnostic),
                     QStringLiteral("external commands must run on the GUI thread"));
            QCOMPARE(catcher.urls, QList<QUrl>{});
        }

      private:
        // The worker holds a reference to `checks`: it ends before they leave the scope.
        static void endChecks(HeldChecks& checks) {
            checks.release.release();
            QTRY_COMPARE(ssa::presentation::backgroundTasksRunning().load(), 0);
        }
    };

} // namespace

QTEST_GUILESS_MAIN(CommandViewModelTest)
#include "CommandViewModelTest.moc"
