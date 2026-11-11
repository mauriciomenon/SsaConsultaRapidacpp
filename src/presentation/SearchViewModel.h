#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

namespace ssa::presentation {

    class SearchViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)

      public:
        // Typed text applies itself after this pause (owner decision 2026-11-11).
        static constexpr int kTypingApplyDelayMs = 2000;

        explicit SearchViewModel(QObject* parent = nullptr);

        [[nodiscard]] QString text() const;
        // Programmatic text (tab switch, restore, clear) cancels a pending typed apply.
        void setText(const QString& value);
        // User typing: sets the text and applies it after kTypingApplyDelayMs without typing.
        Q_INVOKABLE void edit(const QString& value);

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
