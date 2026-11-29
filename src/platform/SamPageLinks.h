// SamPageLinks: what the SAM page inside the app needs from C++ (P126): the SAM URLs it loads,
// the check that keeps it on the SAM host and the hand-off of a page to the browser.

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

namespace ssa::platform {

    class SamPageLinks final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QUrl homeUrl READ homeUrl CONSTANT)

      public:
        explicit SamPageLinks(QUrl samBaseUrl, QObject* parent = nullptr);

        [[nodiscard]] QUrl homeUrl() const;
        Q_INVOKABLE [[nodiscard]] QUrl ssaUrl(const QString& ssaNumber) const;
        // A page the in-app view must not show: another host or a non-web scheme. The blank
        // page a new view starts on is not outside.
        Q_INVOKABLE [[nodiscard]] bool isOutsideSam(const QUrl& url) const;
        // Print and download happen in the browser. Only http and https, so a page link cannot
        // start another program through this hand-off.
        Q_INVOKABLE bool openInBrowser(const QUrl& url) const;

      private:
        QUrl samBaseUrl_;
    };

} // namespace ssa::platform
