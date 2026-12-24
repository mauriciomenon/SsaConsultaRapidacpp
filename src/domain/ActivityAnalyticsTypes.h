// Domain types and rules of activity analytics: metrics, ISO week periods, breakdowns, request and
// result structs, division prefixes, deadline classes and request validation.
// Knowledge base: docs/contracts/sam-ssa-analytics.md.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::domain {

    struct IsoWeek final {
        int year{0};
        int week{0};

        auto operator<=>(const IsoWeek&) const = default;
    };

    struct AnalyticsPeriod final {
        IsoWeek first;
        IsoWeek last;

        auto operator<=>(const AnalyticsPeriod&) const = default;
    };

    enum class AnalyticsMetric : std::uint8_t {
        Registered,
        Executed,
        PartialAttention,
        Spg,
        Apg,
        Apl,
        Pending,
        Issued,
        PendingDeadline,
    };

    // Registered, executed and issued count events dated in the period; the others are stocks.
    [[nodiscard]] constexpr bool isEventMetric(const AnalyticsMetric metric) noexcept {
        return metric == AnalyticsMetric::Registered || metric == AnalyticsMetric::Executed ||
               metric == AnalyticsMetric::Issued;
    }

    enum class TimeGrain : std::uint8_t {
        WholePeriod,
        IsoWeek,
        IsoReferenceMonth,
    };

    // Owner 2026-12-08 (questionnaire item 5): the custom analysis is split by three independent
    // check boxes. One bit per box: division 1, sector 2, person 4. A value names its boxes in
    // that order, and a series or bar is named by the same parts joined by " / " (the name:
    // Claude recommendation, pending owner questionnaire B-Q1).
    // Claude recommendation, pending owner questionnaire B-Q2: no box checked is allowed and is
    // the total.
    enum class Breakdown : std::uint8_t {
        Total = 0,
        Division = 1,
        Sector = 2,
        DivisionSector = 3,
        Person = 4,
        DivisionPerson = 5,
        SectorPerson = 6,
        DivisionSectorPerson = 7,
    };

    [[nodiscard]] constexpr bool breakdownHasDivision(const Breakdown breakdown) noexcept {
        return (static_cast<unsigned>(breakdown) & static_cast<unsigned>(Breakdown::Division)) !=
               0U;
    }

    [[nodiscard]] constexpr bool breakdownHasSector(const Breakdown breakdown) noexcept {
        return (static_cast<unsigned>(breakdown) & static_cast<unsigned>(Breakdown::Sector)) != 0U;
    }

    [[nodiscard]] constexpr bool breakdownHasPerson(const Breakdown breakdown) noexcept {
        return (static_cast<unsigned>(breakdown) & static_cast<unsigned>(Breakdown::Person)) != 0U;
    }

    // The breakdown of the three check boxes.
    [[nodiscard]] constexpr Breakdown breakdownFromFlags(const bool division, const bool sector,
                                                         const bool person) noexcept {
        return static_cast<Breakdown>((division ? static_cast<unsigned>(Breakdown::Division) : 0U) |
                                      (sector ? static_cast<unsigned>(Breakdown::Sector) : 0U) |
                                      (person ? static_cast<unsigned>(Breakdown::Person) : 0U));
    }
    static_assert(breakdownFromFlags(false, false, false) == Breakdown::Total);
    static_assert(breakdownFromFlags(true, true, false) == Breakdown::DivisionSector);
    static_assert(breakdownFromFlags(true, false, true) == Breakdown::DivisionPerson);
    static_assert(breakdownFromFlags(false, true, true) == Breakdown::SectorPerson);
    static_assert(breakdownFromFlags(true, true, true) == Breakdown::DivisionSectorPerson);

    enum class PersonRole : std::uint8_t {
        Requester,
        Planner,
        Executor,
    };

    // Division of a sector, by its three-letter prefix: every sector number belongs to it
    // (IEE0 pre-programming, IEE1..IEE4, any future IEE5). Names are the "Area" column of the
    // SAM report "Relatorio de Membros de Setores" (2026-11-03) without the ".DT" suffix.
    // Department and superintendence sectors (IDE0 SMI, MAS0/MDE0 SMM, SMA0 SM) are not
    // divisions and stay out: a prefix outside this table is shown as itself.
    struct DivisionPrefix final {
        std::string_view prefix;
        std::string_view division;
    };
    inline constexpr std::array kDivisionPrefixes{
        DivisionPrefix{"IEE", "SMIN"}, DivisionPrefix{"MEL", "SMME"}, DivisionPrefix{"IEQ", "SMIE"},
        DivisionPrefix{"ILA", "SMIL"}, DivisionPrefix{"MEG", "SMMG"}, DivisionPrefix{"IMA", "SMIT"},
        DivisionPrefix{"IME", "SMIM"}, DivisionPrefix{"ISI", "SMIS"}, DivisionPrefix{"MAM", "SMMA"},
        DivisionPrefix{"MCI", "SMMC"}, DivisionPrefix{"MET", "SMMT"}, DivisionPrefix{"MMU", "SMMU"},
        DivisionPrefix{"OPS", "OPSP"}, DivisionPrefix{"OSA", "OPS"},  DivisionPrefix{"OSE", "OPSE"},
        DivisionPrefix{"OSH", "OPSH"}, DivisionPrefix{"OSO", "OPSO"}, DivisionPrefix{"OUE", "OPUE"},
        DivisionPrefix{"OUO", "OPUO"}, DivisionPrefix{"SOA", "OP"},
    };

    // What an empty division, sector or person is called in the lists, the SQL and the charts.
    inline constexpr std::string_view kUnassignedDimension{"Nao atribuido"};

    // Division of a sector, for a name built outside SQL; the rule of query::analyticsDivisionSql:
    // an empty or unassigned sector is unassigned, a prefix of kDivisionPrefixes is its division,
    // any other prefix is itself. Trimmed and without ASCII case.
    [[nodiscard]] std::string divisionOfSector(std::string_view sector);

    // Owner 2026-12-01 (P141 b): a quick report asked with no division and no sector chosen starts
    // on these ("SMIN.DT / IEE3") when the data has both; otherwise it takes every sector.
    inline constexpr std::string_view kQuickReportDefaultDivision{"SMIN"};
    inline constexpr std::string_view kQuickReportDefaultSector{"IEE3"};

    enum class RegistrationCohort : std::uint8_t {
        RegisteredInPeriod,
        RegisteredBeforePeriod,
        RegistrationUnknown,
    };

    enum class DeadlineClass : std::uint8_t {
        OnTime,
        Warning,
        Overdue,
        NotApplicableOrUnknown,
        // Owner 2026-11-12: no deadline date, but SAM says "Dentro do Prazo"/"In Time". A best
        // effort kept apart from OnTime, which comes from the date.
        OnTimeByStatus,
    };

    // The warning window of the deadline analytics, in days (P130 item 4: one source for the C++
    // checks, the sidecar SQL and, through ActivityAnalyticsViewModel, the QML fields).
    inline constexpr int kMaxWarningWindowDays = 365;
    inline constexpr const char* kWarningWindowRangeError =
        "warning window must be between 0 and 365 days";
    static_assert(kMaxWarningWindowDays == 365, "kWarningWindowRangeError spells the range");
    [[nodiscard]] constexpr bool isValidWarningWindowDays(const long long days) noexcept {
        return days >= 0 && days <= kMaxWarningWindowDays;
    }

    // Why an analysis has no result (AnalyticsSeriesResult::unavailableReason) or a request is
    // refused (validateAnalyticsRequest). The log shows this text; the presentation has the text
    // of the screen for each one (review 2026-12-24).
    namespace analytics_reason {
        // Stored in the analytics file (activity_analytics_snapshot.reason): never change it.
        inline constexpr const char* kPartialAttentionIncomplete =
            "complete partial-attention source is unavailable";
        inline constexpr const char* kSnapshotIncomplete = "analytics snapshot is incomplete";
        inline constexpr const char* kSnapshotHistoryMissing = "snapshot history is unavailable";
        inline constexpr const char* kSchemaMissing = "analytics projection schema is unavailable";
        inline constexpr const char* kMetadataMissing =
            "analytics projection metadata is unavailable";
        inline constexpr const char* kSchemaIncompatible =
            "analytics projection schema version is incompatible";
        inline constexpr const char* kResultIncomplete = "analytics_result_incomplete";
        inline constexpr const char* kWarningWindowMissing =
            "warning window is required for deadline analytics";
        inline constexpr const char* kPeriodInvalid = "analytics period is invalid";
        inline constexpr const char* kPeopleMissing =
            "person breakdown requires an explicit selection";
        inline constexpr const char* kStatesNotSupported =
            "state filter is supported only for registered, executed and issued analytics";
    } // namespace analytics_reason

    struct AnalyticsRequest final {
        AnalyticsMetric metric{AnalyticsMetric::Registered};
        AnalyticsPeriod period;
        TimeGrain grain{TimeGrain::WholePeriod};
        Breakdown breakdown{Breakdown::Division};
        PersonRole personRole{PersonRole::Executor};
        std::vector<std::string> divisions;
        std::vector<std::string> sectors;
        std::vector<std::string> people;
        std::optional<int> warningWindowDays;
        // Current situacao codes (ADM, AAD, ...), compared without case; empty keeps every
        // state. Only event metrics accept it: stock snapshots do not keep the state.
        std::vector<std::string> states;
    };

    struct AnalyticsPoint final {
        std::string bucketKey;
        std::string division;
        std::string sector;
        std::string person;
        RegistrationCohort cohort{RegistrationCohort::RegistrationUnknown};
        DeadlineClass deadlineClass{DeadlineClass::NotApplicableOrUnknown};
        std::int64_t count{0};
    };

    struct AnalyticsObservation final {
        std::string bucketKey;
        int observedIsoYearWeek{0};
        std::string sourceRevision;
    };

    struct AnalyticsSeriesResult final {
        std::vector<AnalyticsPoint> points;
        std::string sourceRevision;
        std::optional<int> observedIsoYearWeek;
        std::int64_t excludedForDataQuality{0};
        bool complete{true};
        std::string unavailableReason;
        std::vector<AnalyticsObservation> observations;

        [[nodiscard]] bool available() const noexcept {
            return complete && unavailableReason.empty();
        }
    };

    struct AnalyticsDimensionValues final {
        std::vector<std::string> divisions;
        std::vector<std::string> sectors;
        std::vector<std::string> people;
    };

    struct AnalyticsMetricAvailability final {
        AnalyticsMetric metric{AnalyticsMetric::Registered};
        std::optional<int> firstIsoYearWeek;
        std::optional<int> lastIsoYearWeek;
        bool available{false};
        std::string reason;
    };

    [[nodiscard]] bool isValidIsoWeek(IsoWeek value) noexcept;
    // The week after value; past the last week of the year it is week 1 of the next year.
    // value must be valid (isValidIsoWeek): every caller validates its start week first, and an
    // invalid one gives an unrelated week ({2021, 0} gives {2021, 1}; PR #19 review, cubic).
    [[nodiscard]] IsoWeek nextIsoWeek(IsoWeek value);
    [[nodiscard]] std::optional<IsoWeek> isoWeekForDate(std::string_view isoDate) noexcept;
    [[nodiscard]] int toIsoYearWeek(IsoWeek value);
    [[nodiscard]] std::string isoReferenceMonth(IsoWeek value);

    struct IsoReferenceMonth final {
        int year{0};
        int month{0};

        [[nodiscard]] bool operator==(const IsoReferenceMonth&) const noexcept = default;
    };

    // Calendar year/month owning the ISO week, derived from the ISO Thursday. Callers
    // that need the numeric parts must use this instead of parsing isoReferenceMonth.
    [[nodiscard]] std::optional<IsoReferenceMonth> isoReferenceMonthParts(IsoWeek value) noexcept;
    [[nodiscard]] std::string analyticsBucketKey(IsoWeek value, TimeGrain grain);
    [[nodiscard]] std::string formatIsoYearWeekDisplay(int yearValue, int weekValue);
    [[nodiscard]] bool isValidPeriod(const AnalyticsPeriod& period) noexcept;
    struct YearToDateCalendarSelection final {
        int year{0};
        int month{0};
        IsoWeek first{};
        IsoWeek last{};
    };

    [[nodiscard]] AnalyticsPeriod calendarMonthPeriod(int yearValue, int monthValue);
    [[nodiscard]] AnalyticsPeriod isoReferenceMonthPeriod(int yearValue, int monthValue);
    [[nodiscard]] std::string personInitialsTag(std::string_view fullName);
    [[nodiscard]] std::string sectorCodeTag(std::string_view sectorCode);
    [[nodiscard]] std::string chartSeriesTag(std::string_view seriesName);
    [[nodiscard]] std::optional<YearToDateCalendarSelection>
    yearToDateCalendarSelection(std::string_view isoDate) noexcept;
    [[nodiscard]] AnalyticsPeriod referenceMonthHistoryPeriod(IsoWeek last, int monthCount);
    [[nodiscard]] std::optional<std::string>
    validateAnalyticsRequest(const AnalyticsRequest& request);
    // The "Status prazo" texts SAM writes (contract 9.7), compared trimmed and without ASCII case;
    // "Nao Aplica" also comes with the accented A, small or capital. classifyDeadline and the
    // SQL that repeats its rule (ActivityAnalyticsSqlBuilder, the pending action column) read
    // these lists.
    inline constexpr std::array<std::string_view, 2> kOverdueDeadlineStates{"FORA DE PRAZO",
                                                                            "EXCEED TIME"};
    inline constexpr std::array<std::string_view, 4> kNotApplicableDeadlineStates{
        "NAO SE APLICA", "NAO APLICA", "N\xC3\xA3O APLICA", "N\xC3\x83O APLICA"};
    inline constexpr std::array<std::string_view, 2> kOnTimeDeadlineStates{"DENTRO DO PRAZO",
                                                                           "IN TIME"};

    [[nodiscard]] DeadlineClass classifyDeadline(std::string_view sourceState,
                                                 const std::optional<int>& deadlineOffsetDays,
                                                 int warningWindowDays) noexcept;

} // namespace ssa::domain
