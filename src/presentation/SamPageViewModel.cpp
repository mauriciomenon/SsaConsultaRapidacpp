// Implementation of SamPageViewModel: conversions between QML values and the SAM site and saved
// files ports.
#include "presentation/SamPageViewModel.h"

#include "presentation/BackgroundTask.h"

#include <QDateTime>
#include <QDir>

#include <utility>

namespace ssa::presentation {

    SamPageViewModel::SamPageViewModel(std::shared_ptr<const ports::ISamSitePort> site,
                                       std::shared_ptr<ports::ISamSavedFilesPort> savedFiles,
                                       QObject* parent)
        : QObject(parent), site_(std::move(site)), savedFiles_(std::move(savedFiles)) {
        // One writer: the history lines keep the order of the saves.
        historyWriter_.setMaxThreadCount(1);
    }

    bool SamPageViewModel::available() const {
        return site_ != nullptr && savedFiles_ != nullptr;
    }

    QUrl SamPageViewModel::homeUrl() const {
        return available() ? QUrl{QString::fromStdString(site_->homeUrl())} : QUrl{};
    }

    const QString& SamPageViewModel::lastError() const {
        return lastError_;
    }

    QUrl SamPageViewModel::ssaUrl(const QString& ssaNumber) const {
        if (!available()) {
            return {};
        }
        const auto url = site_->ssaUrl(ssaNumber.toStdString());
        return url ? QUrl{QString::fromStdString(*url)} : QUrl{};
    }

    bool SamPageViewModel::isSamPage(const QUrl& url) const {
        return available() && site_->isSamPage(url.toString(QUrl::FullyEncoded).toStdString());
    }

    QString SamPageViewModel::pdfFilePath(const QString& folder, const QString& title) const {
        if (site_ == nullptr) {
            return {};
        }
        // The date spelling of the other exports, plus milliseconds.
        const QString stamp =
            QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss-zzz"));
        const QString stem = QString::fromStdString(site_->fileNameStem(title.toStdString()));
        return QDir::toNativeSeparators(
            QDir{folder}.filePath(stem + QChar{'_'} + stamp + QStringLiteral(".pdf")));
    }

    bool SamPageViewModel::canOpenFile(const QString& path) const {
        return site_ != nullptr && site_->canOpenFile(path.toStdString());
    }

    void SamPageViewModel::recordSavedFile(const QString& kind, const QUrl& sourceUrl,
                                           const QString& filePath) {
        if (!available()) {
            return;
        }
        const QString shownPath = QDir::toNativeSeparators(filePath);
        ports::SamSavedFile line{
            QDateTime::currentDateTime().toString(Qt::ISODate).toStdString(), kind.toStdString(),
            sourceUrl.toString(QUrl::FullyEncoded).toStdString(), shownPath.toStdString()};
        // Owner 2026-12-04 (P148 o7): the line is written on a worker (the store may wait for its
        // lock); counted as a transfer, so closing the program waits for it. The path and the
        // system error go to the log only, not to the screen.
        transferStarted();
        runInBackground(
            *this, "SAM saved files history not written:",
            [savedFiles = savedFiles_, line = std::move(line)] {
                savedFiles->append(line);
                return true;
            },
            false,
            [this, shownPath](const bool written) {
                setLastError(
                    written ? QString{}
                            : QStringLiteral(
                                  "Lista de arquivos do SAM n\u00E3o gravada (detalhes no log)"));
                emit savedFileRecorded(shownPath, lastError_);
                transferFinished();
            },
            &historyWriter_);
    }

    QString SamPageViewModel::recordDownload(const QUrl& sourceUrl, const QString& directory,
                                             const QString& fileName) {
        const QString path = QDir{directory}.filePath(fileName);
        recordSavedFile(QStringLiteral("download"), sourceUrl, path);
        return QDir::toNativeSeparators(path);
    }

    int SamPageViewModel::activeTransfers() const {
        return activeTransfers_;
    }

    void SamPageViewModel::transferStarted() {
        ++activeTransfers_;
        emit activeTransfersChanged();
    }

    void SamPageViewModel::transferFinished() {
        // A finish without a start must not count below zero.
        if (activeTransfers_ == 0) {
            return;
        }
        --activeTransfers_;
        emit activeTransfersChanged();
    }

    void SamPageViewModel::setLastError(QString error) {
        if (lastError_ == error) {
            return;
        }
        lastError_ = std::move(error);
        emit lastErrorChanged();
    }

} // namespace ssa::presentation
