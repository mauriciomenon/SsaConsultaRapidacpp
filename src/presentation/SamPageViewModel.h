// SamPageViewModel: what the SAM tabs of the main window read from C++ (P126): whether this build
// has them, the SAM pages they open, the check that keeps them on the SAM site, the file a printed
// page goes to, the history of the files they save, which saved file may be opened and how many
// downloads and prints are still writing. Contract: docs/contracts/gui-behavior.md.
#pragma once

#include "ports/ISamSavedFilesPort.h"
#include "ports/ISamSitePort.h"

#include <QObject>
#include <QString>
#include <QThreadPool>
#include <QUrl>

#include <memory>

namespace ssa::presentation {

    class SamPageViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool available READ available CONSTANT)
        Q_PROPERTY(QUrl homeUrl READ homeUrl CONSTANT)
        Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
        Q_PROPERTY(int activeTransfers READ activeTransfers NOTIFY activeTransfersChanged)

      public:
        SamPageViewModel(std::shared_ptr<const ports::ISamSitePort> site,
                         std::shared_ptr<ports::ISamSavedFilesPort> savedFiles,
                         QObject* parent = nullptr);

        [[nodiscard]] bool available() const;
        [[nodiscard]] QUrl homeUrl() const;
        [[nodiscard]] const QString& lastError() const;
        // Downloads and PDF prints started and not finished, and saved files lines still being
        // written: closing the program waits for them.
        [[nodiscard]] int activeTransfers() const;

        // Empty when the number is not a valid SSA number.
        Q_INVOKABLE [[nodiscard]] QUrl ssaUrl(const QString& ssaNumber) const;
        Q_INVOKABLE [[nodiscard]] bool isSamPage(const QUrl& url) const;
        // A page printed to PDF goes to the folder, named by its title without the characters a
        // Windows file name cannot hold, plus the time to the millisecond, so a second print
        // never replaces the first. In the system's own spelling.
        Q_INVOKABLE [[nodiscard]] QString pdfFilePath(const QString& folder,
                                                      const QString& title) const;
        // True only for a file type the program opens (the site port, the same rule as the
        // OpenPath command): otherwise the downloads list offers only its folder.
        Q_INVOKABLE [[nodiscard]] bool canOpenFile(const QString& path) const;
        // Writes the line on a worker; savedFileRecorded(path, lastError) follows.
        Q_INVOKABLE void recordSavedFile(const QString& kind, const QUrl& sourceUrl,
                                         const QString& filePath);
        // Records a finished download and returns where it went, in the system's own spelling.
        Q_INVOKABLE QString recordDownload(const QUrl& sourceUrl, const QString& directory,
                                           const QString& fileName);
        // One call each when a download or print starts and when it ends, however it ends.
        Q_INVOKABLE void transferStarted();
        Q_INVOKABLE void transferFinished();

      signals:
        void lastErrorChanged();
        void activeTransfersChanged();
        // The line of filePath (system spelling) was written (empty error) or not.
        void savedFileRecorded(const QString& filePath, const QString& error);

      private:
        void setLastError(QString error);

        std::shared_ptr<const ports::ISamSitePort> site_;
        std::shared_ptr<ports::ISamSavedFilesPort> savedFiles_;
        QString lastError_;
        int activeTransfers_{0};
        QThreadPool historyWriter_;
    };

} // namespace ssa::presentation
