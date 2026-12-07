// MainSelectionFlowCoordinator: QML entry point that opens a given SSA number through
// CommandViewModel.
#pragma once

#include <QObject>

namespace ssa::presentation {

    class CommandViewModel;

    class MainSelectionFlowCoordinator final : public QObject {
        Q_OBJECT

      public:
        explicit MainSelectionFlowCoordinator(CommandViewModel& commands,
                                              QObject* parent = nullptr);

      public slots:
        void openSsa(const QString& numeroSsa);

      private:
        CommandViewModel& commands_;
    };

} // namespace ssa::presentation
