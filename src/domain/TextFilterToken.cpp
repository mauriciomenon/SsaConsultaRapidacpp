// Implementation of the text filter token functions: list splitting, escapes, parsing and joining.
#include "domain/TextFilterToken.h"

#include "domain/WhitespaceTrim.h"

#include <utility>

namespace ssa::domain {

    namespace {

        constexpr char kDifferentPrefix = '!';
        constexpr char kEqualsPrefix = '=';

        constexpr char kEscape = '\\';

        bool escapesNext(const std::string_view text, const std::size_t index) {
            return text[index] == kEscape && index + 1 < text.size() &&
                   (text[index + 1] == ',' || text[index + 1] == kEscape);
        }

        std::string_view tokenPrefix(const TextFilterOperator filterOperator) {
            return filterOperator == TextFilterOperator::Different ? "!=" : "=";
        }

        TextFilterToken parseToken(const std::string_view rawToken) {
            auto token = trimWhitespace(rawToken);
            if (token.empty()) {
                return {};
            }
            auto filterOperator = TextFilterOperator::Equals;
            if (token.front() == kDifferentPrefix) {
                filterOperator = TextFilterOperator::Different;
                token.erase(token.begin());
                if (!token.empty() && token.front() == kEqualsPrefix) {
                    token.erase(token.begin());
                }
            } else if (token.front() == kEqualsPrefix) {
                token.erase(token.begin());
            }
            return TextFilterToken{filterOperator, unescapeTextFilterValue(trimWhitespace(token))};
        }

        std::string serializeToken(const TextFilterToken& token) {
            if (token.value.empty()) {
                return {};
            }
            std::string serialized;
            serialized.reserve(token.value.size() + tokenPrefix(token.filterOperator).size());
            serialized.append(tokenPrefix(token.filterOperator));
            for (const char character : token.value) {
                if (character == ',' || character == kEscape) {
                    serialized.push_back(kEscape);
                }
                serialized.push_back(character);
            }
            return serialized;
        }

        bool appendOrReplaceByValue(TextFilterTokenSet& tokens, TextFilterToken token) {
            token.value = trimWhitespace(token.value);
            if (token.value.empty()) {
                return false;
            }
            if (const auto existing = tokens.indexByValue.find(token.value);
                existing != tokens.indexByValue.end()) {
                if (tokens.ordered[existing->second].filterOperator == token.filterOperator) {
                    return false;
                }
                tokens.ordered[existing->second].filterOperator = token.filterOperator;
                return true;
            }
            tokens.indexByValue[token.value] = tokens.ordered.size();
            tokens.ordered.push_back(std::move(token));
            return true;
        }

    } // namespace

    std::vector<std::string_view> splitTextFilterList(const std::string_view expression) {
        std::vector<std::string_view> parts;
        std::size_t start = 0;
        for (std::size_t index = 0; index < expression.size(); ++index) {
            if (escapesNext(expression, index)) {
                ++index;
            } else if (expression[index] == ',') {
                parts.push_back(expression.substr(start, index - start));
                start = index + 1;
            }
        }
        parts.push_back(expression.substr(start));
        return parts;
    }

    std::string unescapeTextFilterValue(const std::string_view value) {
        std::string unescaped;
        unescaped.reserve(value.size());
        for (std::size_t index = 0; index < value.size(); ++index) {
            if (escapesNext(value, index)) {
                ++index;
            }
            unescaped.push_back(value[index]);
        }
        return unescaped;
    }

    FilterTerm parseSearchTerm(const std::string_view part) {
        FilterTerm term;
        term.text = trimWhitespace(part);

        // Python GUI parity: a leading '!' negates, and so does '-' when text follows.
        if (!term.text.empty() &&
            (term.text.front() == '!' || (term.text.front() == '-' && term.text.size() > 1))) {
            term.negated = true;
            term.text = trimWhitespace(std::string_view(term.text).substr(1));
        }

        if (term.text.empty()) {
            return term;
        }

        const char mode = term.text.front();
        if (mode == '^') {
            term.mode = MatchMode::StartsWith;
            term.text = trimWhitespace(std::string_view(term.text).substr(1));
        } else if (mode == '$') {
            term.mode = MatchMode::EndsWith;
            term.text = trimWhitespace(std::string_view(term.text).substr(1));
        } else if (mode == '=' || mode == '~') {
            // The '~' prefix is the explicit safe-pattern mode in the GUI contract.
            term.mode = mode == '=' ? MatchMode::Equals : MatchMode::SafePattern;
            term.text = trimWhitespace(std::string_view(term.text).substr(1));
        } else if (term.text.back() == '$') {
            term.mode = MatchMode::EndsWith;
            term.text = trimWhitespace(std::string_view(term.text).substr(0, term.text.size() - 1));
        }

        term.text = unescapeTextFilterValue(term.text);
        return term;
    }

    std::optional<TextFilterOperator> textFilterOperatorFromMode(const std::string_view mode) {
        if (mode == "different") {
            return TextFilterOperator::Different;
        }
        if (mode == "equals") {
            return TextFilterOperator::Equals;
        }
        return std::nullopt;
    }

    std::string textFilterOperatorMode(const TextFilterOperator filterOperator) {
        return filterOperator == TextFilterOperator::Different ? "different" : "equals";
    }

    TextFilterUiMode textFilterUiModeFromName(const std::string_view mode) {
        if (mode == "different") {
            return TextFilterUiMode::Different;
        }
        return mode == "mixed" ? TextFilterUiMode::Mixed : TextFilterUiMode::Equals;
    }

    std::string textFilterUiModeName(const TextFilterUiMode mode) {
        if (mode == TextFilterUiMode::Different) {
            return "different";
        }
        return mode == TextFilterUiMode::Mixed ? "mixed" : "equals";
    }

    std::string makeTextFilterToken(const std::string_view value,
                                    const TextFilterOperator filterOperator) {
        return serializeToken(TextFilterToken{filterOperator, trimWhitespace(value)});
    }

    TextFilterTokenSet parseTextFilterTokens(const std::string_view expression) {
        TextFilterTokenSet tokens;
        for (const auto part : splitTextFilterList(expression)) {
            appendOrReplaceByValue(tokens, parseToken(part));
        }
        return tokens;
    }

    TextFilterTokenSet makeTextFilterTokenSet(const std::vector<std::string>& values,
                                              const TextFilterOperator filterOperator) {
        TextFilterTokenSet tokens;
        for (const auto& value : values) {
            appendOrReplaceByValue(tokens, TextFilterToken{filterOperator, trimWhitespace(value)});
        }
        return tokens;
    }

    bool addTextFilterValue(TextFilterTokenSet& tokens, const std::string_view value,
                            const TextFilterOperator filterOperator) {
        return appendOrReplaceByValue(tokens,
                                      TextFilterToken{filterOperator, trimWhitespace(value)});
    }

    bool sameTextFilterTokens(const TextFilterTokenSet& lhs, const TextFilterTokenSet& rhs) {
        if (lhs.ordered.size() != rhs.ordered.size()) {
            return false;
        }
        for (std::size_t index = 0; index < lhs.ordered.size(); ++index) {
            if (lhs.ordered[index].filterOperator != rhs.ordered[index].filterOperator ||
                lhs.ordered[index].value != rhs.ordered[index].value) {
                return false;
            }
        }
        return true;
    }

    std::string joinTextFilterTokens(const TextFilterTokenSet& tokens) {
        std::string expression;
        for (const auto& token : tokens.ordered) {
            const auto serialized = serializeToken(token);
            if (serialized.empty()) {
                continue;
            }
            if (!expression.empty()) {
                expression.push_back(',');
            }
            expression.append(serialized);
        }
        return expression;
    }

    TextFilterUiMode textFilterUiModeForTokens(const TextFilterTokenSet& tokens,
                                               const TextFilterUiMode emptyFallback) {
        if (tokens.ordered.empty()) {
            return emptyFallback;
        }
        bool hasEquals = false;
        bool hasDifferent = false;
        for (const auto& token : tokens.ordered) {
            hasDifferent = hasDifferent || token.filterOperator == TextFilterOperator::Different;
            hasEquals = hasEquals || token.filterOperator == TextFilterOperator::Equals;
        }
        if (hasEquals && hasDifferent) {
            return TextFilterUiMode::Mixed;
        }
        return hasDifferent ? TextFilterUiMode::Different : TextFilterUiMode::Equals;
    }

    TextFilterUiMode textFilterUiModeForTokens(const TextFilterTokenSet& tokens) {
        return textFilterUiModeForTokens(tokens, TextFilterUiMode::Equals);
    }

    std::string textFilterUiModeNameForTokens(const TextFilterTokenSet& tokens) {
        return textFilterUiModeName(textFilterUiModeForTokens(tokens));
    }

} // namespace ssa::domain
