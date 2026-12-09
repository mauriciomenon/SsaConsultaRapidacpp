// Implementation of SamReportsViewModel: the report catalog as QML values, the report page on the
// SAM host and the last download of each report.
#include "presentation/SamReportsViewModel.h"

#include "domain/SamReportCatalog.h"

#include <QDateTime>
#include <QFileInfo>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace ssa::presentation {

    namespace {

        QString utf8Text(const std::string_view text) {
            return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
        }

    } // namespace

    SamReportsViewModel::SamReportsViewModel(std::shared_ptr<const ports::ISamSitePort> site,
                                             QObject* parent)
        : QObject(parent), site_(std::move(site)) {}

    QVariantList SamReportsViewModel::families() const {
        const auto& catalog = domain::kSamReports;
        QVariantList families;
        QVariantList reports;
        for (std::size_t index = 0; index < catalog.size(); ++index) {
            const auto& report = catalog[index];
            const QString key = utf8Text(report.key);
            reports.append(
                QVariantMap{{QStringLiteral("key"), key},
                            {QStringLiteral("family"), utf8Text(report.family)},
                            {QStringLiteral("title"), utf8Text(report.title)},
                            {QStringLiteral("main"), report.main},
                            {QStringLiteral("ready"), domain::isReady(report)},
                            {QStringLiteral("importable"), domain::hasImportProfile(report)},
                            {QStringLiteral("note"), utf8Text(report.note)},
                            {QStringLiteral("lastDownload"), lastDownloads_.value(key)}});
            // The catalog keeps the reports of one family together.
            if (index + 1 == catalog.size() || catalog[index + 1].family != report.family) {
                families.append(QVariantMap{{QStringLiteral("name"), utf8Text(report.family)},
                                            {QStringLiteral("reports"), reports}});
                reports.clear();
            }
        }
        return families;
    }

    const QString& SamReportsViewModel::status() const {
        return status_;
    }

    void SamReportsViewModel::openReport(const QString& key) {
        const std::string wanted = key.toStdString();
        const auto report = std::ranges::find(domain::kSamReports, std::string_view{wanted},
                                              &domain::SamReport::key);
        if (site_ == nullptr || report == domain::kSamReports.end() || !domain::isReady(*report)) {
            setStatus(QStringLiteral("Relat\u00F3rio sem endere\u00E7o conhecido"));
            return;
        }
        setStatus({});
        const QUrl home{QString::fromStdString(site_->homeUrl())};
        emit openReportRequested(
            home.resolved(QUrl{utf8Text(report->page)}).toString(QUrl::FullyEncoded));
    }

    void SamReportsViewModel::noteDownload(const QString& filePath) {
        const auto* report = domain::samReportForFile(QFileInfo{filePath}.fileName().toStdString());
        if (report == nullptr) {
            return;
        }
        lastDownloads_.insert(utf8Text(report->key), QDateTime::currentDateTime().toString(
                                                         QStringLiteral("dd/MM/yyyy HH:mm")));
        emit familiesChanged();
    }

    void SamReportsViewModel::setStatus(QString text) {
        if (status_ == text) {
            return;
        }
        status_ = std::move(text);
        emit statusChanged();
    }

} // namespace ssa::presentation
