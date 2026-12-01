// Implementation of SamSite: the SAM addresses and the same-origin check of the SAM tabs.

#include "platform/SamSite.h"

#include "domain/SsaImportPolicy.h"
#include "platform/OpenPathPolicy.h"
#include "platform/SamUrlBuilder.h"
#include "qt/FilesystemPath.h"

#include <utility>

namespace ssa::platform {

    namespace {

        QUrl toUrl(const std::string_view text) {
            return QUrl{QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())),
                        QUrl::StrictMode};
        }

        bool isHttps(const QUrl& url) {
            return url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0;
        }

        int effectivePort(const QUrl& url) {
            return url.port(
                url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0 ? 443 : 80);
        }

    } // namespace

    SamSite::SamSite(QUrl samBaseUrl) : samBaseUrl_(std::move(samBaseUrl)) {}

    std::string SamSite::homeUrl() const {
        return samBaseUrl_.toString(QUrl::FullyEncoded).toStdString();
    }

    std::optional<std::string> SamSite::ssaUrl(const std::string_view ssaNumber) const {
        if (!domain::SsaImportPolicy::isValidNumber(ssaNumber)) {
            return std::nullopt;
        }
        return SamUrlBuilder::publicSsaUrl(samBaseUrl_, std::string{ssaNumber})
            .toString(QUrl::FullyEncoded)
            .toStdString();
    }

    // Owner decision A (2026-11-29): only https, the SAM host and port; an http --sam-url loads no
    // SAM page in a tab.
    bool SamSite::isSamPage(const std::string_view url) const {
        if (url == "about:blank") {
            return true;
        }
        const QUrl page = toUrl(url);
        const QString samHost = samBaseUrl_.host(QUrl::FullyEncoded);
        return page.isValid() && !samHost.isEmpty() && page.userInfo().isEmpty() && isHttps(page) &&
               isHttps(samBaseUrl_) &&
               page.host(QUrl::FullyEncoded).compare(samHost, Qt::CaseInsensitive) == 0 &&
               effectivePort(page) == effectivePort(samBaseUrl_);
    }

    bool SamSite::canOpenFile(const std::string_view filePath) const {
        return !filePath.empty() && isOpenableFile(qt::toFileSystemPath(QString::fromUtf8(
                                        filePath.data(), static_cast<qsizetype>(filePath.size()))));
    }

} // namespace ssa::platform
