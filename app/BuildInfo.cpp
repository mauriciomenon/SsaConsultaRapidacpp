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
            QStringLiteral("Versao: %1").arg(QString::fromUtf8(build_config::version)),
            QStringLiteral("Commit: %1").arg(QString::fromUtf8(build_config::commit)),
            QStringLiteral("Build UTC: %1").arg(QString::fromUtf8(build_config::timestamp)),
            QStringLiteral("Compilador: %1").arg(buildCompilerDescription()),
            QStringLiteral("Padrao C++: C++%1").arg(build_config::cppStandard),
            QStringLiteral("Qt: %1").arg(QString::fromLatin1(qVersion())),
            QStringLiteral("Kit Qt: %1").arg(QString::fromUtf8(build_config::qtKit)),
            QStringLiteral("SQLite: %1").arg(QString::fromLatin1(sqlite3_libversion())),
            QStringLiteral("FTS5: %1")
                .arg(infra::sqlite::SqliteSearchIndex::supportsFts5() ? QStringLiteral("sim")
                                                                      : QStringLiteral("nao")),
            QStringLiteral("Arquitetura: %1").arg(QSysInfo::buildCpuArchitecture()),
            QStringLiteral("Tipo de build: " SSA_BUILD_TYPE)}
            .join(QLatin1Char('\n'));
    }

} // namespace ssa::app
