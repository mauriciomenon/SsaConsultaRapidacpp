// QML singleton that writes the image of a visual item, grabbed in QML, to an image file or an SVG
// file on a worker (owner 2026-12-04, P148 o7: no file work on the GUI thread).
#pragma once

#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QSizeF>
#include <QtQml/qqmlregistration.h>

namespace ssa::app::desktop {

    class ChartImageExport : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

      public:
        ChartImageExport() = default;
        explicit ChartImageExport(QObject* parent);

        static ChartImageExport* create(QQmlEngine* engine, QJSEngine* scriptEngine);

        // path is a local path or a file URL. done(ok) runs on the GUI thread once the file is
        // written, unless context (the item that was grabbed) is gone by then.
        Q_INVOKABLE void writePng(QObject* context, const QImage& image, const QString& path,
                                  const QJSValue& done);
        // The SVG shows the image at shownSize, with all its pixels inside: sharp when zoomed.
        Q_INVOKABLE void writeSvg(QObject* context, const QImage& image, const QSizeF& shownSize,
                                  const QString& path, const QJSValue& done);
    };

} // namespace ssa::app::desktop
