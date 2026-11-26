// Reads the help files bundled as Qt resources and joins them into one text.
#include "HelpText.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QStringList>

namespace ssa::app {

    QString helpText() {
        const QDir helpDir{QStringLiteral(":/help")};
        QStringList sections;
        for (const auto& name :
             helpDir.entryList({QStringLiteral("*.txt")}, QDir::Files, QDir::Name)) {
            QFile file{helpDir.filePath(name)};
            if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                qCritical().noquote() << "Help file could not be read:" << name;
                continue;
            }
            sections.push_back(QString::fromUtf8(file.readAll()).trimmed());
        }
        return sections.join(QStringLiteral("\n\n\n"));
    }

} // namespace ssa::app
