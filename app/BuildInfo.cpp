// Builds the build identification text from the generated build configuration and the linked
// Qt and SQLite libraries.
#include "BuildInfo.h"

#include "BuildInfoConfig.h"
#include "infra/sqlite/SqliteSearchIndex.h"

#include <QStringList>
#include <QSysInfo>
#include <sqlite3.h>

namespace ssa::app {

    QString buildCompilerDescription() {
        return QString::fromUtf8(build_config::compiler);
    }

    QString buildInformation() {
        return QStringList{
            QString::fromUtf8("Vers\xC3\xA3o: %1").arg(QString::fromUtf8(build_config::version)),
            QStringLiteral("Commit: %1").arg(QString::fromUtf8(build_config::commit)),
            QStringLiteral("Build UTC: %1").arg(QString::fromUtf8(build_config::timestamp)),
            QStringLiteral("Compilador: %1").arg(buildCompilerDescription()),
            QString::fromUtf8("Padr\xC3\xA3o C++: C++%1").arg(build_config::cppStandard),
            QStringLiteral("Qt: %1").arg(QString::fromLatin1(qVersion())),
            QStringLiteral("Kit Qt: %1").arg(QString::fromUtf8(build_config::qtKit)),
            QStringLiteral("SQLite: %1").arg(QString::fromLatin1(sqlite3_libversion())),
            QStringLiteral("FTS5: %1")
                .arg(infra::sqlite::SqliteSearchIndex::supportsFts5()
                         ? QStringLiteral("sim")
                         : QString::fromUtf8("n\xC3\xA3o")),
            QStringLiteral("Arquitetura: %1").arg(QSysInfo::buildCpuArchitecture()),
            QStringLiteral("Tipo de build: " SSA_BUILD_TYPE)}
            .join(QLatin1Char('\n'));
    }

} // namespace ssa::app
