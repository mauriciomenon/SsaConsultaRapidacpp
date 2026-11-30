// Implementation of SamPageViewModel: conversions between QML values and the SAM site and saved
// files ports.
#include "presentation/SamPageViewModel.h"

#include "domain/RunnableFile.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>

#include <exception>
#include <utility>

namespace ssa::presentation {

    namespace {

        constexpr qsizetype kMaxTitleLength = 80;

        QString fileNameStem(const QString& title) {
            QString stem;
            stem.reserve(title.size());
            for (const QChar character : title) {
                const bool forbidden =
                    character.unicode() < 0x20 || QStringLiteral("\\/:*?\"<>|").contains(character);
                stem.append(forbidden ? QChar{'_'} : character);
            }
            // Windows drops trailing dots and spaces from a file name.
            stem = stem.left(kMaxTitleLength).trimmed();
            while (stem.endsWith('.')) {
                stem.chop(1);
                stem = stem.trimmed();
            }
            return stem.isEmpty() ? QStringLiteral("SAM") : stem;
        }

    } // namespace

    SamPageViewModel::SamPageViewModel(std::shared_ptr<const ports::ISamSitePort> site,
                                       std::shared_ptr<ports::ISamSavedFilesPort> savedFiles,
                                       QObject* parent)
        : QObject(parent), site_(std::move(site)), savedFiles_(std::move(savedFiles)) {}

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
        // The date spelling of the other exports, plus milliseconds.
        const QString stamp =
            QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss-zzz"));
        return QDir::toNativeSeparators(QDir{folder}.filePath(fileNameStem(title) + QChar{'_'} +
                                                              stamp + QStringLiteral(".pdf")));
    }

    bool SamPageViewModel::canOpenFile(const QString& path) const {
        return !path.isEmpty() &&
               !domain::isRunnableFileName(QFileInfo{path}.fileName().toStdString());
    }

    void SamPageViewModel::recordSavedFile(const QString& kind, const QUrl& sourceUrl,
                                           const QString& filePath) {
        if (!available()) {
            return;
        }
        try {
            savedFiles_->append({QDateTime::currentDateTime().toString(Qt::ISODate).toStdString(),
                                 kind.toStdString(),
                                 sourceUrl.toString(QUrl::FullyEncoded).toStdString(),
                                 QDir::toNativeSeparators(filePath).toStdString()});
            setLastError({});
        } catch (const std::exception& error) {
            // The path and the system error go to the log only, not to the screen.
            qWarning() << "SAM saved files history not written:" << error.what();
            setLastError(QStringLiteral("Lista de arquivos do SAM nao gravada (detalhes no log)"));
        }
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
