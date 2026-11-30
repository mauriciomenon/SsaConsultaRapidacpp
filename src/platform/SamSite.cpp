// Implementation of SamSite: the SAM addresses and the same-origin check of the SAM tabs.

#include "platform/SamSite.h"

#include "domain/SsaTypes.h"
#include "platform/SamUrlBuilder.h"

#include <utility>

namespace ssa::platform {

    namespace {

        QUrl toUrl(const std::string_view text) {
            return QUrl{QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()))};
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
        if (!domain::isValidSsaNumber(ssaNumber)) {
            return std::nullopt;
        }
        return SamUrlBuilder::publicSsaUrl(samBaseUrl_, std::string{ssaNumber})
            .toString(QUrl::FullyEncoded)
            .toStdString();
    }

    bool SamSite::isSamPage(const std::string_view url) const {
        if (url.empty() || url == "about:blank") {
            return true;
        }
        const QUrl page = toUrl(url);
        const QString samHost = samBaseUrl_.host(QUrl::FullyEncoded);
        return page.isValid() && !samHost.isEmpty() && page.userInfo().isEmpty() &&
               page.scheme().compare(samBaseUrl_.scheme(), Qt::CaseInsensitive) == 0 &&
               page.host(QUrl::FullyEncoded).compare(samHost, Qt::CaseInsensitive) == 0 &&
               effectivePort(page) == effectivePort(samBaseUrl_);
    }

} // namespace ssa::platform
