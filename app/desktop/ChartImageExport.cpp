// Encodes the image grabbed in QML and writes it through QSaveFile on a worker, so a failed write
// never leaves a truncated export; the SVG embeds the raster image.
#include "ChartImageExport.h"

#include "infra/export/AtomicTextFileWriter.h"
#include "presentation/BackgroundTask.h"
#include "qt/FilesystemPath.h"

#include <QBuffer>
#include <QDebug>
#include <QFileInfo>
#include <QImageWriter>
#include <QSaveFile>
#include <QUrl>

#include <string_view>
#include <utility>

namespace ssa::app::desktop {

    namespace {

        [[nodiscard]] QString localPath(const QString& pathOrUrl) {
            const QUrl url(pathOrUrl);
            return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
        }

        // QSaveFile keeps the previous file until the whole new content is written and
        // committed, so a full disk cannot leave a truncated export reported as success.
        [[nodiscard]] bool writeImageFile(const QString& path, const QImage& image) {
            if (path.trimmed().isEmpty() || image.isNull()) {
                return false;
            }
            QSaveFile file(path);
            QString encoderReason;
            bool encoded = false;
            if (file.open(QIODevice::WriteOnly)) {
                // What QImage::save does, with the reason of the encoder kept for the log. Qt
                // hands the device to the writer for its whole life: it ends before the commit.
                QImageWriter writer(&file, QFileInfo(path).suffix().toLatin1());
                encoded = writer.write(image);
                if (writer.error() == QImageWriter::UnsupportedFormatError) {
                    encoderReason = writer.errorString();
                }
            }
            if (encoded && file.commit()) {
                return true;
            }
            // The screen only says that the export failed (review 2026-12-24). The encoder has a
            // reason of its own for a suffix with no image format; any other failure is of the
            // file (it did not open, the bytes were refused or the commit failed).
            qWarning().noquote() << "Image file not written:" << path
                                 << (encoderReason.isEmpty() ? file.errorString() : encoderReason);
            return false;
        }

        [[nodiscard]] bool writeSvgFile(const QString& path, const QImage& image,
                                        const QSize& shown) {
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
                QStringLiteral("width=\"%1\" height=\"%2\">")
                    .arg(shown.width())
                    .arg(shown.height()) +
                QStringLiteral(
                    "<image width=\"%1\" height=\"%2\" xlink:href=\"data:image/png;base64,")
                    .arg(shown.width())
                    .arg(shown.height()) +
                QString::fromLatin1(pngBytes.toBase64()) + QStringLiteral("\"/></svg>");
            const auto utf8 = svg.toUtf8();
            return infra::exporting::AtomicTextFileWriter{}.writeText(
                qt::toFileSystemPath(path),
                std::string_view{utf8.constData(), static_cast<std::size_t>(utf8.size())});
        }

        // The answer goes to QML on the GUI thread; without a context it follows the exporter.
        template <typename Write>
        void writeInBackground(QObject& exporter, QObject* context, Write write, QJSValue done) {
            presentation::runInBackground(context != nullptr ? *context : exporter,
                                          "Chart image export failed:", std::move(write), false,
                                          [done = std::move(done)](const bool succeeded) mutable {
                                              if (!done.isCallable()) {
                                                  return;
                                              }
                                              // call() returns a script error, never throws it.
                                              const QJSValue answer =
                                                  done.call({QJSValue(succeeded)});
                                              if (answer.isError()) {
                                                  qWarning().noquote()
                                                      << "Chart image export callback failed:"
                                                      << answer.toString();
                                              }
                                          });
        }

    } // namespace

    ChartImageExport::ChartImageExport(QObject* parent) : QObject(parent) {}

    ChartImageExport* ChartImageExport::create(QQmlEngine* engine, QJSEngine* scriptEngine) {
        Q_UNUSED(engine);
        Q_UNUSED(scriptEngine);
        return new ChartImageExport();
    }

    void ChartImageExport::writePng(QObject* context, const QImage& image, const QString& path,
                                    const QJSValue& done) {
        writeInBackground(
            *this, context, [image, file = localPath(path)] { return writeImageFile(file, image); },
            done);
    }

    void ChartImageExport::writeSvg(QObject* context, const QImage& image, const QSizeF& shownSize,
                                    const QString& path, const QJSValue& done) {
        writeInBackground(
            *this, context,
            [image, shown = shownSize.toSize(), file = localPath(path)] {
                return writeSvgFile(file, image, shown);
            },
            done);
    }

} // namespace ssa::app::desktop
