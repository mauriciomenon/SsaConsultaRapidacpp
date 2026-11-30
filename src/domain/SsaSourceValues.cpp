// Implementation of SsaSourceValueSet: keeps the first and last occurrence per value, merges sets.
#include "domain/SsaSourceValues.h"

namespace ssa::domain {

    void SsaSourceValueSet::add(SsaSourceValueKey key, const SsaSourceOccurrence& at) {
        addSpan(std::move(key), {.first = at, .last = at});
    }

    void SsaSourceValueSet::addSpan(SsaSourceValueKey key, const SsaSourceSpan& span) {
        const auto [found, inserted] = values_.try_emplace(std::move(key), span);
        if (inserted) {
            return;
        }
        // Whole occurrences are compared and replaced, never field by field.
        if (span.first < found->second.first) {
            found->second.first = span.first;
        }
        if (found->second.last < span.last) {
            found->second.last = span.last;
        }
    }

    void SsaSourceValueSet::addFile(SsaSourceFile file) {
        FileKey fileKey{file.fileSha256, file.sheet, file.fileTimestamp};
        const auto [found, inserted] = files_.try_emplace(std::move(fileKey), file);
        if (!inserted && file.fileName < found->second.fileName) {
            found->second.fileName = std::move(file.fileName);
        }
    }

    void SsaSourceValueSet::addRow(const SsaSourceOccurrence& at, SsaSourceRow row) {
        rows_.insert_or_assign(at, std::move(row));
    }

    void SsaSourceValueSet::merge(const SsaSourceValueSet& other) {
        for (const auto& [key, span] : other.values_) {
            addSpan(key, span);
        }
        for (const auto& [fileKey, file] : other.files_) {
            addFile(file);
        }
        for (const auto& [at, row] : other.rows_) {
            addRow(at, row);
        }
    }

    const std::map<SsaSourceValueKey, SsaSourceSpan>& SsaSourceValueSet::values() const {
        return values_;
    }

    const std::map<SsaSourceValueSet::FileKey, SsaSourceFile>& SsaSourceValueSet::files() const {
        return files_;
    }

    const std::map<SsaSourceOccurrence, SsaSourceRow>& SsaSourceValueSet::rows() const {
        return rows_;
    }

    bool SsaSourceValueSet::empty() const {
        return values_.empty() && files_.empty();
    }

} // namespace ssa::domain
