// StatusViewModel: message, error and loading flag shown in the status bar of a browse view.
#pragma once

#include <QObject>
#include <QString>

namespace ssa::presentation {

    class StatusViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString message READ message NOTIFY changed)
        Q_PROPERTY(QString error READ error NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)

      public:
        explicit StatusViewModel(QObject* parent = nullptr);

        [[nodiscard]] const QString& message() const;
        [[nodiscard]] const QString& error() const;
        [[nodiscard]] bool loading() const;
        // The message on screen says a cancel is under way; any other message ends it.
        [[nodiscard]] bool canceling() const;
        void setMessage(const QString& value);
        void setCanceling(const QString& value);
        void setQueryComplete(qlonglong totalRows, qlonglong totalRowsAll, int pageNumber,
                              int pageCount);
        void setError(const QString& value);
        void setLoading(bool value);

      signals:
        void changed();

      private:
        QString message_{"Pronto"};
        QString error_;
        bool loading_{false};
        bool canceling_{false};
    };

} // namespace ssa::presentation
