// Runtime object of the CLI process: owns the service factory and runs one command line.
#pragma once

#include "CliServiceFactory.h"

#include <QStringList>

namespace ssa::app::cli {

    class SsaCliApplicationRuntime final {
      public:
        [[nodiscard]] int run(const QStringList& arguments);

      private:
        CliServiceFactory serviceFactory_;
    };

} // namespace ssa::app::cli
