// QtTest tests of the SAM reports view model (activity B, B-R3a): the catalog by family, the report
// page on the SAM host, and the last download of each report.
#include "presentation/SamReportsViewModel.h"
#include "domain/SamReportCatalog.h"

#include <QRegularExpression>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QVariantMap>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace {

    using ssa::presentation::SamReportsViewModel;

    class FakeSamSite final : public ssa::ports::ISamSitePort {
      public:
        [[nodiscard]] std::string homeUrl() const override {
            return "https://sam.example/SAM_SMA/";
        }
        [[nodiscard]] std::optional<std::string> ssaUrl(const std::string_view) const override {
            return std::nullopt;
        }
        [[nodiscard]] bool isSamPage(const std::string_view) const override {
            return true;
        }
        [[nodiscard]] bool canOpenFile(const std::string_view) const override {
            return false;
        }
        [[nodiscard]] std::string fileNameStem(const std::string_view title) const override {
            return std::string{title};
        }
    };

    // The row of one report, or an empty map.
    QVariantMap reportRow(const SamReportsViewModel& model, const QString& key) {
        for (const QVariant& family : model.families()) {
            for (const QVariant& report :
                 family.toMap().value(QStringLiteral("reports")).toList()) {
                if (report.toMap().value(QStringLiteral("key")).toString() == key) {
                    return report.toMap();
                }
            }
        }
        return {};
    }

    class SamReportsViewModelTest final : public QObject {
        Q_OBJECT

      private slots:
        void reports_come_grouped_by_family_in_the_catalog_order() {
            const SamReportsViewModel model{std::make_shared<const FakeSamSite>()};
            QStringList names;
            qsizetype reports = 0;
            for (const QVariant& value : model.families()) {
                const QVariantMap family = value.toMap();
                names.append(family.value(QStringLiteral("name")).toString());
                for (const QVariant& report : family.value(QStringLiteral("reports")).toList()) {
                    QCOMPARE(report.toMap().value(QStringLiteral("family")).toString(),
                             names.constLast());
                    ++reports;
                }
            }
            QCOMPARE(names, (QStringList{QStringLiteral("Emissao"), QStringLiteral("Planejamento"),
                                         QStringLiteral("Programacao"), QStringLiteral("Execucao"),
                                         QStringLiteral("Cancelamento"), QStringLiteral("Geral"),
                                         QStringLiteral("Consulta")}));
            QCOMPARE(reports, static_cast<qsizetype>(ssa::domain::kSamReports.size()));

            const QVariantMap executed = reportRow(model, QStringLiteral("executadas"));
            QCOMPARE(executed.value(QStringLiteral("title")).toString(),
                     QStringLiteral("SSAs Executadas"));
            QVERIFY(executed.value(QStringLiteral("main")).toBool());
            QVERIFY(executed.value(QStringLiteral("ready")).toBool());
            QVERIFY(executed.value(QStringLiteral("importable")).toBool());
            QVERIFY(executed.value(QStringLiteral("lastDownload")).toString().isEmpty());

            const QVariantMap inExecution = reportRow(model, QStringLiteral("em_execucao"));
            QCOMPARE(inExecution.value(QStringLiteral("title")).toString(),
                     QString::fromUtf8("Em Execu\xC3\xA7\xC3\xA3o"));
            QVERIFY(inExecution.value(QStringLiteral("main")).toBool());
            // Owner 2026-12-09: the list of the SAM reports page gave it a page (it had none).
            QVERIFY(inExecution.value(QStringLiteral("ready")).toBool());
            QVERIFY(!inExecution.value(QStringLiteral("importable")).toBool());
            QVERIFY(inExecution.value(QStringLiteral("note")).toString().isEmpty());

            // Owner 2026-12-09: his note on running the report goes with the row.
            QVERIFY(executed.value(QStringLiteral("note"))
                        .toString()
                        .contains(QStringLiteral("semana atual")));
            QVERIFY(!reportRow(model, QStringLiteral("consulta_ssa"))
                         .value(QStringLiteral("ready"))
                         .toBool());
        }

        void a_report_with_a_page_opens_on_the_sam_host() {
            SamReportsViewModel model{std::make_shared<const FakeSamSite>()};
            QSignalSpy opened{&model, &SamReportsViewModel::openReportRequested};
            model.openReport(QStringLiteral("executadas"));
            QCOMPARE(opened.count(), 1);
            QCOMPARE(opened.at(0).at(0).toString(),
                     QStringLiteral("https://sam.example/SAM_SMA_Reports/SSAsExecuted.aspx"));
            QVERIFY(model.status().isEmpty());
        }

        void a_report_without_a_page_only_sets_the_status() {
            SamReportsViewModel model{std::make_shared<const FakeSamSite>()};
            QSignalSpy opened{&model, &SamReportsViewModel::openReportRequested};
            QSignalSpy statusChanged{&model, &SamReportsViewModel::statusChanged};
            // The SSA query: em_execucao, used here before, got its page on 2026-12-09.
            model.openReport(QStringLiteral("consulta_ssa"));
            model.openReport(QStringLiteral("nao_existe"));
            QCOMPARE(opened.count(), 0);
            QCOMPARE(model.status(), QStringLiteral("Relat\u00F3rio sem endere\u00E7o conhecido"));
            QCOMPARE(statusChanged.count(), 1);

            model.openReport(QStringLiteral("executadas"));
            QCOMPARE(opened.count(), 1);
            QVERIFY(model.status().isEmpty());

            // A build without the SAM tabs has no site port: nothing opens.
            SamReportsViewModel withoutSite{nullptr};
            QSignalSpy withoutSiteOpened{&withoutSite, &SamReportsViewModel::openReportRequested};
            withoutSite.openReport(QStringLiteral("executadas"));
            QCOMPARE(withoutSiteOpened.count(), 0);
        }

        void a_download_marks_only_its_report() {
            SamReportsViewModel model{std::make_shared<const FakeSamSite>()};
            QSignalSpy changed{&model, &SamReportsViewModel::familiesChanged};

            model.noteDownload(QStringLiteral("C:/D/outro_03-12-2026_0948AM.xlsx"));
            QCOMPARE(changed.count(), 0);

            model.noteDownload(QStringLiteral("C:/D/SSAs Executadas_03-12-2026_0948AM (2).xlsx"));
            QCOMPARE(changed.count(), 1);
            const QString when = reportRow(model, QStringLiteral("executadas"))
                                     .value(QStringLiteral("lastDownload"))
                                     .toString();
            QVERIFY2(QRegularExpression{QStringLiteral("^\\d{2}/\\d{2}/\\d{4} \\d{2}:\\d{2}$")}
                         .match(when)
                         .hasMatch(),
                     qPrintable(when));
            QVERIFY(reportRow(model, QStringLiteral("em_execucao"))
                        .value(QStringLiteral("lastDownload"))
                        .toString()
                        .isEmpty());

            // The accented name, as the SAM writes it.
            model.noteDownload(
                QString::fromUtf8("C:/D/Em Execu\xC3\xA7\xC3\xA3o_03-12-2026_0942AM.xlsx"));
            QCOMPARE(changed.count(), 2);
            QVERIFY(!reportRow(model, QStringLiteral("em_execucao"))
                         .value(QStringLiteral("lastDownload"))
                         .toString()
                         .isEmpty());
        }
    };

} // namespace

QTEST_GUILESS_MAIN(SamReportsViewModelTest)
#include "SamReportsViewModelTest.moc"
