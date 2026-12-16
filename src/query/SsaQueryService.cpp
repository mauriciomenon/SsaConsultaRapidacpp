// Implementation of SsaQueryService: delegation to the repository, details port and report port.
#include "query/SsaQueryService.h"

#include "ports/OperationError.h"

#include <stdexcept>
#include <utility>

namespace ssa::query {

    domain::SsaPageResult SsaQueryService::page(const domain::SsaPageRequest& request,
                                                const std::stop_token stopToken) const {
        return repository_->page(request, stopToken);
    }

    SsaQueryService::SsaQueryService(std::shared_ptr<ports::ISsaRepository> repository,
                                     std::shared_ptr<ports::IExecutadasReportPort> reportPort,
                                     std::shared_ptr<ports::ISsaBrowsePort> detailsPort)
        : repository_(std::move(repository)),
          reportPort_(reportPort != nullptr
                          ? std::move(reportPort)
                          : std::dynamic_pointer_cast<ports::IExecutadasReportPort>(repository_)),
          detailsPort_(std::move(detailsPort)) {
        if (!repository_) {
            throw std::invalid_argument("repository is required");
        }
    }

    std::size_t SsaQueryService::count(const domain::SsaPageRequest& request,
                                       std::stop_token stopToken) const {
        return repository_->count(request, std::move(stopToken));
    }

    std::optional<domain::SsaRecord> SsaQueryService::details(const domain::SsaNumber& number,
                                                              std::stop_token stopToken) const {
        return detailsPort_ ? detailsPort_->details(number, stopToken)
                            : repository_->recordBySsaNumber(number, stopToken);
    }

    std::vector<domain::SsaDerivadaEntry>
    SsaQueryService::derivadasDiretas(const domain::SsaNumber& number,
                                      std::stop_token stopToken) const {
        return detailsPort_ ? detailsPort_->derivadasDiretas(number, stopToken)
                            : repository_->derivadasDiretas(number, stopToken);
    }

    std::vector<std::string>
    SsaQueryService::distinctValues(const domain::DistinctValuesRequest& request,
                                    std::stop_token stopToken) const {
        return repository_->distinctValues(request, std::move(stopToken));
    }

    std::size_t SsaQueryService::maxValueLength(const std::string_view columnKey,
                                                std::stop_token stopToken) const {
        return repository_->maxValueLength(columnKey, std::move(stopToken));
    }

    ports::SsaReadResult SsaQueryService::readAll(const domain::SsaPageRequest& request,
                                                  ports::SsaRecordConsumer consume,
                                                  std::stop_token stopToken) const {
        return repository_->readAll(request, std::move(consume), std::move(stopToken));
    }

    std::vector<domain::SsaExecutadasReportRow>
    SsaQueryService::executadasReport(const domain::SsaPageRequest& request, const bool byDivision,
                                      const std::stop_token stopToken) const {
        if (!reportPort_) {
            throw ports::OperationError("Relat\xC3\xB3rio de executadas indispon\xC3\xADvel",
                                        "executadas report port is not configured");
        }
        return reportPort_->executadasReport(request, byDivision, std::move(stopToken));
    }

} // namespace ssa::query
