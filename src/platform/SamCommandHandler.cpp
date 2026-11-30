// Implementation of SamCommandHandler through QDesktopServices and SamUrlBuilder.

#include "platform/SamCommandHandler.h"

#include "domain/SsaImportPolicy.h"

#include <QDesktopServices>

#include "platform/SamUrlBuilder.h"

namespace ssa::platform {

    namespace {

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

    } // namespace

    SamCommandHandler::SamCommandHandler(QUrl samBaseUrl) : samBaseUrl_(std::move(samBaseUrl)) {}

    ports::ExternalCommandResult SamCommandHandler::openHome() const {
        if (!hasConfiguredSamUrl(samBaseUrl_)) {
            return {ports::ExternalCommandStatus::Rejected, "SAM URL is not configured"};
        }
        if (!QDesktopServices::openUrl(samBaseUrl_)) {
            return {ports::ExternalCommandStatus::Failed, "failed to open SAM home"};
        }
        return {ports::ExternalCommandStatus::Succeeded, "SAM home opened"};
    }

    ports::ExternalCommandResult SamCommandHandler::openSsa(const std::string& ssaNumber) const {
        if (!hasConfiguredSamUrl(samBaseUrl_)) {
            return {ports::ExternalCommandStatus::Rejected, "SAM URL is not configured"};
        }
        if (!domain::SsaImportPolicy::isValidNumber(ssaNumber)) {
            return {ports::ExternalCommandStatus::Rejected, "ssa_number must be 9 digits"};
        }
        const auto url = SamUrlBuilder::publicSsaUrl(samBaseUrl_, ssaNumber);
        if (!QDesktopServices::openUrl(url)) {
            return {ports::ExternalCommandStatus::Failed, "failed to open SAM SSA"};
        }
        return {ports::ExternalCommandStatus::Succeeded, "SAM SSA opened"};
    }

    ports::ExternalCommandResult SamCommandHandler::openWebPage(const std::string& url) {
        const QUrl page{QString::fromStdString(url), QUrl::StrictMode};
        if (!isBrowserPage(page)) {
            return {ports::ExternalCommandStatus::Rejected,
                    "only an http or https page with a host opens in the browser"};
        }
        if (!QDesktopServices::openUrl(page)) {
            return {ports::ExternalCommandStatus::Failed, "failed to open the page in the browser"};
        }
        return {ports::ExternalCommandStatus::Succeeded, "page opened in the browser"};
    }

} // namespace ssa::platform
