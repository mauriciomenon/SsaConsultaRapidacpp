// Implementation of SsaTimelineViewModel: display rows, situation transitions, SVG and async load.
#include "presentation/SsaTimelineViewModel.h"

#include "domain/ColumnCatalog.h"
#include "presentation/AsyncOperationErrorLog.h"

#include <QDebug>
#include <QStringList>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <exception>
#include <mutex>
#include <ranges>
#include <string_view>
#include <utility>

namespace ssa::presentation {

    namespace {

        // "yyyy-MM-ddTHH:mm:ss" as the details panel shows dates: "dd/MM/yyyy HH:mm".
        QString displayTime(const std::string& iso) {
            const auto text = QString::fromStdString(iso);
            if (text.size() < 16 || text.at(4) != u'-') {
                return text;
            }
            return text.mid(8, 2) + u'/' + text.mid(5, 2) + u'/' + text.left(4) + u' ' +
                   text.mid(11, 5);
        }

        QString field(const domain::SsaTimelineEntry& entry, const char* key) {
            const auto value = entry.fields.find(key);
            if (value == entry.fields.end()) {
                return {};
            }
            // Report dates come as "dd/MM/yyyy HH:mm:ss"; the timeline shows minutes only.
            const auto text = QString::fromStdString(value->second);
            const bool reportTime = text.size() == 19 && text.at(2) == u'/' &&
                                    text.at(13) == u':' && text.at(16) == u':';
            return reportTime ? text.left(16) : text;
        }

        // What the state of the event is: its period, its own situation and responsible, and
        // the text the report carries. Only fields the report has; nothing is invented.
        QString eventDetail(const domain::SsaTimelineEntry& entry) {
            QStringList lines;
            if (const auto since = field(entry, "desde"); !since.isEmpty()) {
                const auto until = field(entry, "ate");
                lines << (until.isEmpty() ? QStringLiteral("desde %1").arg(since)
                                          : QStringLiteral("de %1 at\u00E9 %2").arg(since, until));
            } else if (const auto rescheduled = field(entry, "data_reprogramacao");
                       !rescheduled.isEmpty()) {
                lines << QStringLiteral("reprogramada em %1: in\u00EDcio %2 para %3")
                             .arg(rescheduled, field(entry, "data_inicio_programada"),
                                  field(entry, "data_inicio_reprogramada"));
            }
            // Owner 2026-11-12: values only, without the "responsavel:" tag; the situation of the
            // event is shown after its date (eventState), not here.
            QStringList facts;
            for (const auto& [key, value] : entry.fields) {
                if (key.starts_with("responsavel")) {
                    facts << QString::fromStdString(value);
                }
            }
            if (!facts.isEmpty()) {
                lines << facts.join(QStringLiteral("; "));
            }
            for (const auto* text : {"justificativa", "descricao_execucao"}) {
                if (const auto value = field(entry, text); !value.isEmpty()) {
                    lines << value;
                }
            }
            return lines.join(u'\n');
        }

        // The event's own situation (e.g. situacao_da_parcial = APP); empty when the report has
        // none.
        QString eventState(const domain::SsaTimelineEntry& entry) {
            const auto found = std::ranges::find_if(
                entry.fields, [](const auto& item) { return item.first.starts_with("situacao"); });
            return found == entry.fields.end() ? QString{} : QString::fromStdString(found->second);
        }

        QString statusName(const std::string& code) {
            const auto upper = QString::fromStdString(code).trimmed().toUpper().toStdString();
            const auto description = domain::ColumnCatalog::statusDescription(upper);
            return QString::fromUtf8(description.data(),
                                     static_cast<qsizetype>(description.size()));
        }

        QString elapsedText(const long long seconds) {
            if (seconds < 0) {
                return {};
            }
            const auto days = seconds / 86400;
            const auto hours = seconds % 86400 / 3600;
            const auto minutes = seconds % 3600 / 60;
            if (days > 0) {
                return QStringLiteral("%1 d %2 h").arg(days).arg(hours);
            }
            return hours > 0 ? QStringLiteral("%1 h %2 min").arg(hours).arg(minutes)
                             : QStringLiteral("%1 min").arg(minutes);
        }

        // P1: where a situation time came from (owner, 2026-11-24); P122 (owner, 2026-11-29): a
        // band only a closed wait record knows.
        QString timeSource(const bool fromReport, const bool fromRecord) {
            if (fromRecord) {
                return QStringLiteral("pelo registro");
            }
            return fromReport ? QStringLiteral("hora do relat\u00F3rio") : QString{};
        }

        // Owner 2026-11-25: a time not from the report is shown as what is known, the span between
        // the previous state's last snapshot and the first one in this state.
        QString situationWhen(const std::string& when, const bool fromReport,
                              const std::string& notBefore) {
            if (fromReport) {
                return displayTime(when);
            }
            return notBefore.empty() ? QStringLiteral("at\u00E9 %1").arg(displayTime(when))
                                     : QStringLiteral("entre %1 e %2")
                                           .arg(displayTime(notBefore), displayTime(when));
        }

        // "~" marks a time measured from or to a snapshot instead of the report's entry time.
        QString approximateElapsed(const long long seconds, const bool approximate) {
            const auto text = elapsedText(seconds);
            return approximate && !text.isEmpty() ? QStringLiteral("~") + text : text;
        }

        QVariantList transitionRows(const std::vector<domain::SsaTimelineEntry>& timeline) {
            QVariantList rows;
            for (const auto& transition : domain::situationTransitions(timeline)) {
                rows.push_back(QVariantMap{
                    {QStringLiteral("fromCode"), QString::fromStdString(transition.fromSituacao)},
                    {QStringLiteral("fromName"), statusName(transition.fromSituacao)},
                    {QStringLiteral("fromWhen"),
                     situationWhen(transition.fromSeen, transition.fromReport,
                                   transition.fromNotBefore)},
                    {QStringLiteral("fromSource"),
                     timeSource(transition.fromReport, transition.fromRecord)},
                    {QStringLiteral("toCode"), QString::fromStdString(transition.toSituacao)},
                    {QStringLiteral("toName"), statusName(transition.toSituacao)},
                    {QStringLiteral("toWhen"),
                     situationWhen(transition.toSeen, transition.toReport, transition.toNotBefore)},
                    {QStringLiteral("toSource"),
                     timeSource(transition.toReport, transition.toRecord)},
                    {QStringLiteral("elapsed"),
                     approximateElapsed(transition.seconds,
                                        !transition.fromReport ||
                                            (!transition.toReport && !transition.fromRecord))}});
            }
            return rows;
        }

        // Owner 2026-11-25: how long the SSA stayed in a situation; the latest one counts up to
        // its last snapshot, not up to now.
        QString stayText(const domain::SsaTimelineEntry& band,
                         const domain::SsaTimelineEntry* next) {
            // A band from its record (P122) has both ends exact.
            const auto stayed = approximateElapsed(
                band.stayedSeconds,
                !band.whenFromReport || (next && !next->whenFromReport && !band.fromRecord));
            if (stayed.isEmpty()) {
                return {};
            }
            if (next) {
                return QStringLiteral("Tempo nesta situa\u00E7\u00E3o: %1").arg(stayed);
            }
            return (band.fromRecord
                        ? QStringLiteral(
                              "Tempo nesta situa\u00E7\u00E3o: %1 at\u00E9 o fim do registro (%2)")
                        : QStringLiteral("Tempo nesta situa\u00E7\u00E3o: %1 at\u00E9 a "
                                         "\u00FAltima planilha (%2)"))
                .arg(stayed, displayTime(band.lastSeen));
        }

    } // namespace

    SsaTimelineViewModel::SsaTimelineViewModel(std::shared_ptr<const ports::ISsaTimelinePort> port,
                                               QObject* parent)
        : QObject(parent), port_(std::move(port)) {
        connect(&watcher_, &QFutureWatcher<void>::finished, this, [this] {
            emit runningChanged();
            std::optional<Loaded> loaded;
            if (loadState_) {
                const std::scoped_lock lock(loadState_->mutex);
                loaded = std::move(loadState_->loaded);
            }
            // load("") keeps the watcher on the old request; its result belongs to another SSA.
            // A canceled request is no longer loading and publishes nothing.
            if (!loading_ || !loaded || loaded->ssaNumber != ssaNumber_) {
                return;
            }
            loading_ = false;
            error_ = loaded->error;
            const auto timeline =
                domain::buildSsaTimeline(loaded->data.situations, loaded->data.events);
            entries_ = displayRows(timeline);
            transitions_ = transitionRows(timeline);
            emit changed();
        });
    }

    // Owner 2026-12-04 (P148 o7, item 6.3): closing a details window never waits; the query holds
    // copies only and its late result has nowhere to go.
    SsaTimelineViewModel::~SsaTimelineViewModel() {
        stopSource_.request_stop();
    }

    void SsaTimelineViewModel::cancel() {
        for (const auto& window : windows_) {
            if (window) {
                window->cancel();
            }
        }
        stopSource_.request_stop();
        if (!loading_) {
            return;
        }
        loading_ = false;
        error_ = QStringLiteral("Linha do tempo cancelada");
        emit changed();
    }

    bool SsaTimelineViewModel::running() const {
        return watcher_.isRunning() || std::ranges::any_of(windows_, [](const auto& open) {
                   return open && open->running();
               });
    }

    QVariantList SsaTimelineViewModel::entries() const {
        return entries_;
    }

    QVariantList SsaTimelineViewModel::transitions() const {
        return transitions_;
    }

    bool SsaTimelineViewModel::loading() const {
        return loading_;
    }

    QString SsaTimelineViewModel::error() const {
        return error_;
    }

    QString SsaTimelineViewModel::ssaNumber() const {
        return ssaNumber_;
    }

    void SsaTimelineViewModel::load(const QString& ssaNumber) {
        const auto trimmed = ssaNumber.trimmed();
        stopSource_.request_stop();
        stopSource_ = {};
        ssaNumber_ = trimmed;
        entries_.clear();
        transitions_.clear();
        error_.clear();
        loading_ = false;
        if (trimmed.isEmpty() || !port_) {
            error_ = port_ ? QString{} : QStringLiteral("Linha do tempo indispon\u00EDvel");
            emit changed();
            return;
        }
        loading_ = true;
        emit changed();
        // setFuture detaches the previous request: only this one publishes (latest wins).
        loadState_ = std::make_shared<LoadState>();
        watcher_.setFuture(QtConcurrent::run([state = loadState_, port = port_, ssaNumber = trimmed,
                                              token = stopSource_.get_token()] {
            Loaded loaded{{}, {}, ssaNumber};
            try {
                loaded.data = port->timeline(ssaNumber.toStdString(), token);
            } catch (...) {
                // Every type is caught here (exception sweep F1); a stopped load was replaced
                // or canceled and is not worth a warning (F5).
                if (!token.stop_requested()) {
                    logAsyncOperationError("SsaTimelineViewModel::load", std::current_exception());
                }
                loaded.error = QStringLiteral("Falha ao carregar a linha do tempo");
            }
            const std::scoped_lock lock(state->mutex);
            state->loaded = std::move(loaded);
        }));
    }

    SsaTimelineViewModel* SsaTimelineViewModel::createForWindow(QObject* window) {
        std::erase_if(windows_, [](const auto& open) { return open.isNull(); });
        auto* child = new SsaTimelineViewModel(port_, window);
        connect(child, &SsaTimelineViewModel::runningChanged, this,
                &SsaTimelineViewModel::runningChanged);
        connect(child, &QObject::destroyed, this, [this](QObject* dead) {
            std::erase_if(windows_, [dead](const auto& open) {
                return open.isNull() || open.data() == dead;
            });
            emit runningChanged();
        });
        return windows_.emplace_back(child).data();
    }

    QVariantList
    SsaTimelineViewModel::displayRows(const std::vector<domain::SsaTimelineEntry>& timeline) {
        QVariantList rows;
        // Walking newest first, the situation seen last is the next one in time.
        const domain::SsaTimelineEntry* nextSituation = nullptr;
        // Owner 2026-11-12: newest first, so a small window shows the current state on top.
        for (const auto& entry : std::views::reverse(timeline)) {
            const bool situation = entry.kind == domain::SsaTimelineEntry::Kind::Situation;
            QVariantMap row;
            row.insert(QStringLiteral("kind"),
                       situation ? QStringLiteral("situacao") : QStringLiteral("evento"));
            row.insert(QStringLiteral("when"),
                       situation ? situationWhen(entry.when, entry.whenFromReport, entry.notBefore)
                                 : displayTime(entry.when));
            row.insert(QStringLiteral("whenSource"),
                       situation ? timeSource(entry.whenFromReport, entry.fromRecord) : QString{});
            row.insert(QStringLiteral("title"),
                       situation ? QStringLiteral("Situa\u00E7\u00E3o %1")
                                       .arg(QString::fromStdString(entry.situacao))
                                 : QString::fromStdString(entry.label).remove(u'#'));
            row.insert(QStringLiteral("detail"),
                       situation ? stayText(entry, nextSituation) : eventDetail(entry));
            if (situation) {
                nextSituation = &entry;
            }
            row.insert(QStringLiteral("state"), situation ? QString{} : eventState(entry));
            row.insert(QStringLiteral("version"),
                       entry.versionCount > 1
                           ? QStringLiteral("%1 de %2").arg(entry.version).arg(entry.versionCount)
                           : QString{});
            rows.push_back(row);
        }
        return rows;
    }

    QString SsaTimelineViewModel::transitionsSvg() const {
        constexpr int kCardWidth = 300;
        constexpr int kCardHeight = 52;
        constexpr int kRowStep = 64;
        constexpr int kToX = 460;
        constexpr int kWidth = kToX + kCardWidth + 10;
        const int height = 10 + static_cast<int>(transitions_.size()) * kRowStep;
        QString svg = QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1\" "
                                     "height=\"%2\" viewBox=\"0 0 %1 %2\">\n"
                                     "  <rect width=\"100%\" height=\"100%\" fill=\"#2f2a27\"/>\n")
                          .arg(kWidth)
                          .arg(height);
        const auto card = [&svg](const int x, const int y, const QString& code, const QString& name,
                                 const QString& when, const QString& source) {
            svg += QStringLiteral("  <rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" rx=\"7\" "
                                  "fill=\"#151a1a\" stroke=\"#7b6f66\" stroke-width=\"1.5\"/>\n")
                       .arg(x)
                       .arg(y)
                       .arg(kCardWidth)
                       .arg(kCardHeight);
            svg += QStringLiteral("  <text x=\"%1\" y=\"%2\" font-family=\"sans-serif\" "
                                  "font-size=\"14\" font-weight=\"700\" fill=\"#ffbf00\">%3 "
                                  "<tspan font-weight=\"400\" fill=\"#f5deb3\">%4</tspan></text>\n")
                       .arg(x + 10)
                       .arg(y + 21)
                       .arg(code.toHtmlEscaped(), name.toHtmlEscaped());
            svg += QStringLiteral("  <text x=\"%1\" y=\"%2\" font-family=\"sans-serif\" "
                                  "font-size=\"12\" fill=\"#bfb3a5\">%3</text>\n")
                       .arg(x + 10)
                       .arg(y + 41)
                       .arg((source.isEmpty() ? when : when + QStringLiteral(" - ") + source)
                                .toHtmlEscaped());
        };
        int y = 10;
        for (const auto& value : transitions_) {
            const auto row = value.toMap();
            card(10, y, row.value(QStringLiteral("fromCode")).toString(),
                 row.value(QStringLiteral("fromName")).toString(),
                 row.value(QStringLiteral("fromWhen")).toString(),
                 row.value(QStringLiteral("fromSource")).toString());
            card(kToX, y, row.value(QStringLiteral("toCode")).toString(),
                 row.value(QStringLiteral("toName")).toString(),
                 row.value(QStringLiteral("toWhen")).toString(),
                 row.value(QStringLiteral("toSource")).toString());
            const int middle = y + kCardHeight / 2;
            svg += QStringLiteral("  <path d=\"M %1 %2 H %3 M %3 %2 L %4 %5 M %3 %2 L %4 %6\" "
                                  "fill=\"none\" stroke=\"#ffbf00\" stroke-width=\"2\"/>\n")
                       .arg(10 + kCardWidth + 12)
                       .arg(middle)
                       .arg(kToX - 12)
                       .arg(kToX - 20)
                       .arg(middle - 6)
                       .arg(middle + 6);
            svg += QStringLiteral("  <text x=\"%1\" y=\"%2\" text-anchor=\"middle\" "
                                  "font-family=\"sans-serif\" font-size=\"12\" "
                                  "font-weight=\"700\" fill=\"#f5deb3\">%3</text>\n")
                       .arg((10 + kCardWidth + kToX) / 2)
                       .arg(middle - 8)
                       .arg(row.value(QStringLiteral("elapsed")).toString().toHtmlEscaped());
            y += kRowStep;
        }
        return svg + QStringLiteral("</svg>\n");
    }

} // namespace ssa::presentation
