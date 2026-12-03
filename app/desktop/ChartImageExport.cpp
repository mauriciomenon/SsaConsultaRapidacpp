// Grabs the item at export resolution and writes the file through QSaveFile, so a failed write
// never leaves a truncated export; the SVG embeds the raster image.
#include "ChartImageExport.h"

#include <QBuffer>
#include <QDebug>
#include <QEventLoop>
#include <QFileInfo>
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QSaveFile>
#include <QTimer>

namespace ssa::app::desktop {

    namespace {

        // Exports carry twice the screen pixels (owner, 2026-11-23: exports were low resolution),
        // or the renderScale of the chart export copy (3 in the custom analysis, owner 2026-12-01).
        constexpr qreal kExportScale = 2.0;

        [[nodiscard]] QSize exportSize(const QQuickItem& item) {
            const qreal asked = item.property("renderScale").toReal();
            const qreal scale = asked > 0 ? asked : kExportScale;
            return QSizeF{item.width() * scale, item.height() * scale}.toSize();
        }

        [[nodiscard]] QImage waitForGrabImage(const QSharedPointer<QQuickItemGrabResult>& result) {
            if (result.isNull()) {
                return {};
            }
            if (!result->image().isNull()) {
                return result->image();
            }
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            timeout.setInterval(5000);
            QObject::connect(result.data(), &QQuickItemGrabResult::ready, &loop, &QEventLoop::quit);
            QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
            timeout.start();
            loop.exec();
            return result->image();
        }

        // QSaveFile keeps the previous file until the whole new content is written and
        // committed, so a full disk cannot leave a truncated export reported as success.
        [[nodiscard]] bool writeTextFile(const QString& path, const QString& content) {
            if (path.trimmed().isEmpty()) {
                return false;
            }
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                return false;
            }
            const QByteArray bytes = content.toUtf8();
            return file.write(bytes) == bytes.size() && file.commit();
        }

        [[nodiscard]] bool writeImageFile(const QString& path, const QImage& image) {
            QSaveFile file(path);
            const QByteArray format = QFileInfo(path).suffix().toLatin1();
            return file.open(QIODevice::WriteOnly) &&
                   image.save(&file, format.isEmpty() ? nullptr : format.constData()) &&
                   file.commit();
        }

    } // namespace

    ChartImageExport::ChartImageExport(QObject* parent) : QObject(parent) {}

    ChartImageExport* ChartImageExport::create(QQmlEngine* engine, QJSEngine* scriptEngine) {
        Q_UNUSED(engine);
        Q_UNUSED(scriptEngine);
        return new ChartImageExport();
    }

    bool ChartImageExport::grabItemToFile(QObject* itemObject, const QString& path) const {
        // Guarded like the SVG export: the grab's event loop can destroy the item (window closed).
        const QPointer<QQuickItem> item = qobject_cast<QQuickItem*>(itemObject);
        if (item.isNull() || path.trimmed().isEmpty()) {
            return false;
        }
        const QImage image = waitForGrabImage(item->grabToImage(exportSize(*item)));
        if (item.isNull()) {
            qWarning() << "PNG export failed: the chart closed before its image was ready:" << path;
            return false;
        }
        if (image.isNull()) {
            return false;
        }
        return writeImageFile(path, image);
    }

    bool ChartImageExport::grabItemToSvgFile(QObject* itemObject, const QString& path) const {
        const QPointer<QQuickItem> item = qobject_cast<QQuickItem*>(itemObject);
        if (item.isNull() || path.trimmed().isEmpty()) {
            return false;
        }
        // Shown at the item size, with more pixels inside: sharp when zoomed. Read before
        // the grab: its event loop can destroy the item (window closed meanwhile).
        const auto width = qRound(item->width());
        const auto height = qRound(item->height());
        const QImage image = waitForGrabImage(item->grabToImage(exportSize(*item)));
        if (item.isNull()) {
            qWarning() << "SVG export failed: the chart closed before its image was ready:" << path;
            return false;
        }
        if (image.isNull()) {
            return false;
        }
        QByteArray pngBytes;
        QBuffer buffer(&pngBytes);
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
            return false;
        }
        const QString svg =
            QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>") +
            QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" ") +
            QStringLiteral("xmlns:xlink=\"http://www.w3.org/1999/xlink\" ") +
            QStringLiteral("width=\"%1\" height=\"%2\">").arg(width).arg(height) +
            QStringLiteral("<image width=\"%1\" height=\"%2\" xlink:href=\"data:image/png;base64,")
                .arg(width)
                .arg(height) +
            QString::fromLatin1(pngBytes.toBase64()) + QStringLiteral("\"/></svg>");
        return writeTextFile(path, svg);
    }

} // namespace ssa::app::desktop
