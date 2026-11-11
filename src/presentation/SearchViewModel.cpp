#include "presentation/SearchViewModel.h"

namespace ssa::presentation {

    SearchViewModel::SearchViewModel(QObject* parent) : QObject(parent) {
        typingApply_.setSingleShot(true);
        typingApply_.setInterval(kTypingApplyDelayMs);
        connect(&typingApply_, &QTimer::timeout, this, &SearchViewModel::apply);
    }

    QString SearchViewModel::text() const {
        return text_;
    }

    void SearchViewModel::setText(const QString& value) {
        typingApply_.stop();
        if (text_ == value) {
            return;
        }
        text_ = value;
        emit textChanged();
    }

    void SearchViewModel::edit(const QString& value) {
        setText(value);
        typingApply_.start();
    }

    void SearchViewModel::apply() {
        typingApply_.stop();
        emit applyRequested();
    }

    void SearchViewModel::clear() {
        setText({});
        emit textClearRequested();
    }

} // namespace ssa::presentation
