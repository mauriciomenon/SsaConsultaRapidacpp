// Implementation of StatusViewModel: setters and the query-complete message.
#include "presentation/StatusViewModel.h"

namespace ssa::presentation {

    StatusViewModel::StatusViewModel(QObject* parent) : QObject(parent) {}

    const QString& StatusViewModel::message() const {
        return message_;
    }

    const QString& StatusViewModel::error() const {
        return error_;
    }

    bool StatusViewModel::loading() const {
        return loading_;
    }

    bool StatusViewModel::canceling() const {
        return canceling_;
    }

    void StatusViewModel::setMessage(const QString& value) {
        message_ = value;
        canceling_ = false;
        emit changed();
    }

    void StatusViewModel::setCanceling(const QString& value) {
        message_ = value;
        canceling_ = true;
        emit changed();
    }

    void StatusViewModel::setQueryComplete(const qlonglong totalRows, const qlonglong totalRowsAll,
                                           const int pageNumber, const int pageCount) {
        (void)totalRows;
        (void)totalRowsAll;
        if (totalRows == 0) {
            setMessage(QStringLiteral("Nenhum resultado"));
            return;
        }
        if (pageCount > 1) {
            setMessage(QStringLiteral("P\u00E1gina %1 de %2").arg(pageNumber).arg(pageCount));
            return;
        }
        setMessage(QStringLiteral("Consulta conclu\u00EDda"));
    }

    void StatusViewModel::setError(const QString& value) {
        error_ = value;
        emit changed();
    }

    void StatusViewModel::setLoading(const bool value) {
        loading_ = value;
        emit changed();
    }

} // namespace ssa::presentation
