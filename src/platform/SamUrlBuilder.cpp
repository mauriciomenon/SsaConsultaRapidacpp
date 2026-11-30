// Implementation of SamUrlBuilder: the path and query of the SSA page on the base URL.

#include "platform/SamUrlBuilder.h"

#include <QUrlQuery>

namespace ssa::platform {

    namespace {

        QString publicViewPath(const QString& basePath) {
            QString path = basePath;
            if (path.isEmpty()) {
                path = "/";
            }
            // IIS paths are case-insensitive; a URL copied from the browser may be lowercase.
            if (path.endsWith("/SSAPublicView.aspx", Qt::CaseInsensitive)) {
                return path;
            }
            if (!path.endsWith('/')) {
                path.append('/');
            }
            return path == "/" ? QStringLiteral("/SSAPublicView.aspx")
                               : path + QStringLiteral("SSAPublicView.aspx");
        }

    } // namespace

    QUrl SamUrlBuilder::publicSsaUrl(const QUrl& baseUrl, const std::string& ssaNumber) {
        QUrl url = baseUrl;
        url.setPath(publicViewPath(baseUrl.path()));
        QUrlQuery query{url};
        // A --sam-url copied from the browser may already carry an SSA and a language.
        query.removeAllQueryItems(QStringLiteral("SerialNumber"));
        query.removeAllQueryItems(QStringLiteral("language"));
        query.addQueryItem("SerialNumber", QString::fromStdString(ssaNumber));
        query.addQueryItem("language", QStringLiteral("pt"));
        url.setQuery(query);
        return url;
    }

} // namespace ssa::platform
