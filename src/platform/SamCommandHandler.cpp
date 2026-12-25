// Implementation of SamCommandHandler through QDesktopServices and SamUrlBuilder.

#include "platform/SamCommandHandler.h"

#include "domain/SsaImportPolicy.h"

#include <QDesktopServices>

#include "platform/SamUrlBuilder.h"

namespace ssa::platform {

    namespace {

        constexpr const char* kSamUrlNotConfigured =
            "Endere\xC3\xA7o do SAM n\xC3\xA3o configurado";

        bool hasConfiguredSamUrl(const QUrl& url) {
            return !url.isEmpty() && url.isValid() && !url.scheme().isEmpty();
        }

        // Only an http or https page with a host and no user name in the address: a page link
        // cannot start another program or hide its real host through this hand-off.
        bool isBrowserPage(const QUrl& url) {
            const QString scheme = url.scheme();
            return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
                   (scheme == QStringLiteral("https") || scheme == QStringLiteral("http"));
        }

        ports::ExternalCommandResult openInBrowser(const QUrl& url, const char* diagnostic) {
            if (!QDesktopServices::openUrl(url)) {
                return {ports::ExternalCommandStatus::Failed,
                        "O sistema n\xC3\xA3o abriu o endere\xC3\xA7o no navegador", diagnostic};
            }
            return {};
        }

    } // namespace

    SamCommandHandler::SamCommandHandler(QUrl samBaseUrl) : samBaseUrl_(std::move(samBaseUrl)) {}

    ports::ExternalCommandResult SamCommandHandler::openHome() const {
        if (!hasConfiguredSamUrl(samBaseUrl_)) {
            return {ports::ExternalCommandStatus::Rejected, kSamUrlNotConfigured,
                    "SAM URL is not configured"};
        }
        return openInBrowser(samBaseUrl_, "failed to open SAM home");
    }

    ports::ExternalCommandResult SamCommandHandler::openSsa(const std::string& ssaNumber) const {
        if (!hasConfiguredSamUrl(samBaseUrl_)) {
            return {ports::ExternalCommandStatus::Rejected, kSamUrlNotConfigured,
                    "SAM URL is not configured"};
        }
        if (!domain::SsaImportPolicy::isValidNumber(ssaNumber)) {
            return {ports::ExternalCommandStatus::Rejected,
                    "O n\xC3\xBAmero da SSA deve ter 9 d\xC3\xADgitos",
                    "ssa_number must be 9 digits"};
        }
        return openInBrowser(SamUrlBuilder::publicSsaUrl(samBaseUrl_, ssaNumber),
                             "failed to open SAM SSA");
    }

    ports::ExternalCommandResult SamCommandHandler::openWebPage(const std::string& url) {
        const QUrl page{QString::fromStdString(url), QUrl::StrictMode};
        if (!isBrowserPage(page)) {
            return {ports::ExternalCommandStatus::Rejected,
                    "S\xC3\xB3 abre no navegador um endere\xC3\xA7o http ou https",
                    "only an http or https page with a host opens in the browser"};
        }
        return openInBrowser(page, "failed to open the page in the browser");
    }

} // namespace ssa::platform
