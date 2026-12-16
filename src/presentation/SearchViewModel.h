// SearchViewModel: text of the search field. Applies typed text after a pause and gives QML one
// label per search term, each removable.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace ssa::presentation {

    class SearchViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
        // One label per search term, as the query reads it: "contem X", "exclui X", ...
        Q_PROPERTY(QStringList termLabels READ termLabels NOTIFY textChanged)

      public:
        // Typed text applies itself after this pause (owner decision 2026-11-11).
        static constexpr int kTypingApplyDelayMs = 2000;

        explicit SearchViewModel(QObject* parent = nullptr);

        [[nodiscard]] const QString& text() const;
        // Programmatic text (tab switch, restore, clear) cancels a pending typed apply.
        void setText(const QString& value);
        // User typing: sets the text and applies it after kTypingApplyDelayMs without typing.
        Q_INVOKABLE void edit(const QString& value);
        // Another apply (a filter) already took the typed text: nothing is left to apply.
        void stopTypingApply();
        [[nodiscard]] QStringList termLabels() const;
        // Drops the term at index (same order as termLabels) and applies the rest.
        Q_INVOKABLE void removeTerm(int index);

      signals:
        void textChanged();
        void applyRequested();
        void textClearRequested();

      public slots:
        void apply();
        void clear();

      private:
        QString text_;
        QTimer typingApply_;
    };

} // namespace ssa::presentation
