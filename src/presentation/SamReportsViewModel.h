// SamReportsViewModel: the SAM report catalog for the SAM reports panel (activity B, B-R3a): the
// reports by family, the page of a report for a SAM tab, and the time of each report's last
// download in this session. No file system scan and no import here.
#pragma once

#include "ports/ISamSitePort.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <memory>

namespace ssa::presentation {

    class SamReportsViewModel final : public QObject {
        Q_OBJECT
        // [{name, reports: [{key, family, title, main, ready, importable, note, lastDownload}]}],
        // in the catalog order.
        Q_PROPERTY(QVariantList families READ families NOTIFY familiesChanged)
        Q_PROPERTY(QString status READ status NOTIFY statusChanged)

      public:
        // Without the SAM site port (a build without the SAM tabs) no report opens.
        explicit SamReportsViewModel(std::shared_ptr<const ports::ISamSitePort> site,
                                     QObject* parent = nullptr);

        [[nodiscard]] QVariantList families() const;
        [[nodiscard]] const QString& status() const;

        // Asks for the report page on the SAM host; a report without a known page only sets the
        // status.
        Q_INVOKABLE void openReport(const QString& key);
        // A finished SAM download: the report its file name belongs to gets the current time.
        Q_INVOKABLE void noteDownload(const QString& filePath);

      signals:
        void familiesChanged();
        void statusChanged();
        void openReportRequested(const QString& url);

      private:
        void setStatus(QString text);

        std::shared_ptr<const ports::ISamSitePort> site_;
        // Report key -> "dd/MM/yyyy HH:mm" of its last download in this session.
        QHash<QString, QString> lastDownloads_;
        QString status_;
    };

} // namespace ssa::presentation
