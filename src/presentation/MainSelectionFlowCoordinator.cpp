// Implementation of MainSelectionFlowCoordinator: opens the given SSA number.
#include "presentation/MainSelectionFlowCoordinator.h"

#include "presentation/CommandViewModel.h"

namespace ssa::presentation {

    MainSelectionFlowCoordinator::MainSelectionFlowCoordinator(CommandViewModel& commands,
                                                               QObject* parent)
        : QObject(parent), commands_(commands) {}

    void MainSelectionFlowCoordinator::openSsa(const QString& numeroSsa) {
        const auto trimmed = numeroSsa.trimmed();
        if (!trimmed.isEmpty()) {
            commands_.openSsa(trimmed);
        }
    }

} // namespace ssa::presentation
