// Implementation of SearchViewModel: typed-text delay, term labels and term removal.
#include "presentation/SearchViewModel.h"

#include "domain/TextFilterToken.h"
#include "domain/WhitespaceTrim.h"

#include <string>

namespace ssa::presentation {

    namespace {

        QString termLabel(const domain::FilterTerm& term) {
            const char* label = "";
            switch (term.mode) {
            case domain::MatchMode::Contains:
                label = term.negated ? "exclui" : "cont\xC3\xA9m";
                break;
            case domain::MatchMode::StartsWith:
                label = term.negated ? "n\xC3\xA3o come\xC3\xA7"
                                       "a com"
                                     : "come\xC3\xA7"
                                       "a com";
                break;
            case domain::MatchMode::EndsWith:
                label = term.negated ? "n\xC3\xA3o termina com" : "termina com";
                break;
            case domain::MatchMode::Equals:
                label = term.negated ? "diferente de" : "igual a";
                break;
            case domain::MatchMode::SafePattern:
                label = term.negated ? "n\xC3\xA3o padr\xC3\xA3o" : "padr\xC3\xA3o";
                break;
            }
            return QString::fromUtf8(label) + u' ' + QString::fromStdString(term.text);
        }

    } // namespace

    SearchViewModel::SearchViewModel(QObject* parent) : QObject(parent) {
        typingApply_.setSingleShot(true);
        typingApply_.setInterval(kTypingApplyDelayMs);
        connect(&typingApply_, &QTimer::timeout, this, &SearchViewModel::apply);
    }

    const QString& SearchViewModel::text() const {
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

    void SearchViewModel::stopTypingApply() {
        typingApply_.stop();
    }

    // Same reading as the query (SearchParser::parseTerms keeps the parts with a term).
    QStringList SearchViewModel::termLabels() const {
        const auto raw = text_.toStdString();
        QStringList labels;
        for (const auto part : domain::splitTextFilterList(raw)) {
            if (const auto term = domain::parseSearchTerm(part); !term.text.empty()) {
                labels.push_back(termLabel(term));
            }
        }
        return labels;
    }

    void SearchViewModel::removeTerm(const int index) {
        const auto raw = text_.toStdString();
        std::string kept;
        int termIndex = 0;
        for (const auto part : domain::splitTextFilterList(raw)) {
            // Parts without a term ("", "!") are dropped too: they never reached the query.
            if (domain::parseSearchTerm(part).text.empty() || termIndex++ == index) {
                continue;
            }
            kept += (kept.empty() ? "" : ", ") + domain::trimWhitespace(part);
        }
        if (kept.empty()) {
            clear();
            return;
        }
        setText(QString::fromStdString(kept));
        apply();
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
