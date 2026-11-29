// Implementation of SamPageLinks over SamUrlBuilder and QDesktopServices.

#include "platform/SamPageLinks.h"

#include "platform/SamUrlBuilder.h"

#include <QDesktopServices>

#include <utility>

namespace ssa::platform {

    namespace {

        bool isWebScheme(const QUrl& url) {
            return url.scheme() == QStringLiteral("https") ||
                   url.scheme() == QStringLiteral("http");
        }

    } // namespace

    SamPageLinks::SamPageLinks(QUrl samBaseUrl, QObject* parent)
        : QObject(parent), samBaseUrl_(std::move(samBaseUrl)) {}

    QUrl SamPageLinks::homeUrl() const {
        return samBaseUrl_;
    }

    QUrl SamPageLinks::ssaUrl(const QString& ssaNumber) const {
        return SamUrlBuilder::publicSsaUrl(samBaseUrl_, ssaNumber.trimmed().toStdString());
    }

    bool SamPageLinks::isOutsideSam(const QUrl& url) const {
        if (url.isEmpty() || url.scheme() == QStringLiteral("about")) {
            return false;
        }
        return !isWebScheme(url) ||
               url.host().compare(samBaseUrl_.host(), Qt::CaseInsensitive) != 0;
    }

    bool SamPageLinks::openInBrowser(const QUrl& url) const {
        return isWebScheme(url) && QDesktopServices::openUrl(url);
    }

} // namespace ssa::platform
