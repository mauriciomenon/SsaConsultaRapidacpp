// BrowseInputCoordinator: applies page size, paging and sort input to BrowseQueryState and tells
// the caller whether anything changed.
#pragma once

#include "presentation/BrowseQueryState.h"

#include <QObject>
#include <QString>

namespace ssa::presentation {

    class BrowseInputCoordinator final : public QObject {
        Q_OBJECT

      public:
        explicit BrowseInputCoordinator(BrowseQueryState& queryState, QObject* parent = nullptr);

        [[nodiscard]] bool setPageSize(const int value);
        void apply();
        [[nodiscard]] bool nextPage();
        [[nodiscard]] bool previousPage();
        [[nodiscard]] bool applySortByColumn(const QString& key);
        [[nodiscard]] bool applySort(const QString& key, bool ascending);
        [[nodiscard]] bool resetSort();

      private:
        BrowseQueryState& queryState_;
    };

} // namespace ssa::presentation
