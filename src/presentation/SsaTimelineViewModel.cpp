#include "presentation/SsaTimelineViewModel.h"

#include <QDebug>
#include <QStringList>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>

#include <array>
#include <exception>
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

        QString seenText(const domain::SsaTimelineEntry& entry) {
            const auto first = displayTime(entry.firstSeen).left(10);
            const auto last = displayTime(entry.lastSeen).left(10);
            return first == last ? QStringLiteral("visto em %1").arg(first)
                                 : QStringLiteral("visto de %1 a %2").arg(first, last);
        }

        QString field(const domain::SsaTimelineEntry& entry, const char* key) {
            const auto value = entry.fields.find(key);
            return value == entry.fields.end() ? QString{} : QString::fromStdString(value->second);
        }

        // What the state of the event is: its period, its own situation and responsible, and
        // the text the report carries. Only fields the report has; nothing is invented.
        QString eventDetail(const domain::SsaTimelineEntry& entry) {
            QStringList lines;
            if (const auto since = field(entry, "desde"); !since.isEmpty()) {
                const auto until = field(entry, "ate");
                lines << (until.isEmpty() ? QStringLiteral("desde %1").arg(since)
                                          : QStringLiteral("de %1 ate %2").arg(since, until));
            } else if (const auto rescheduled = field(entry, "data_reprogramacao");
                       !rescheduled.isEmpty()) {
                lines << QStringLiteral("reprogramada em %1: inicio %2 para %3")
                             .arg(rescheduled, field(entry, "data_inicio_programada"),
                                  field(entry, "data_inicio_reprogramada"));
            }
            QStringList facts;
            for (const auto& [key, value] : entry.fields) {
                if (key.starts_with("situacao") || key.starts_with("responsavel")) {
                    facts << QString::fromStdString(key).section(u'_', 0, 0) + u": " +
                                 QString::fromStdString(value);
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

    } // namespace

    SsaTimelineViewModel::SsaTimelineViewModel(std::shared_ptr<const ports::ISsaTimelinePort> port,
                                               QObject* parent)
        : QObject(parent), port_(std::move(port)) {
        connect(&watcher_, &QFutureWatcher<Loaded>::finished, this, [this] {
            emit runningChanged();
            const auto loaded = watcher_.result();
            // load("") keeps the watcher on the old request; its result belongs to another SSA.
            // A canceled request is no longer loading and publishes nothing.
            if (!loading_ || loaded.ssaNumber != ssaNumber_) {
                return;
            }
            loading_ = false;
            error_ = loaded.error;
            entries_ = displayRows(loaded.data);
            emit changed();
        });
    }

    SsaTimelineViewModel::~SsaTimelineViewModel() {
        stopSource_.request_stop();
        watcher_.waitForFinished();
    }

    void SsaTimelineViewModel::cancel() {
        stopSource_.request_stop();
        if (!loading_) {
            return;
        }
        loading_ = false;
        error_ = QStringLiteral("Linha do tempo cancelada");
        emit changed();
    }

    bool SsaTimelineViewModel::running() const {
        return watcher_.isRunning();
    }

    QVariantList SsaTimelineViewModel::entries() const {
        return entries_;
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
        error_.clear();
        loading_ = false;
        if (trimmed.isEmpty() || !port_) {
            error_ = port_ ? QString{} : QStringLiteral("Linha do tempo indisponivel");
            emit changed();
            return;
        }
        loading_ = true;
        emit changed();
        // setFuture detaches the previous request: only this one publishes (latest wins).
        watcher_.setFuture(QtConcurrent::run(
            [port = port_, ssaNumber = trimmed, token = stopSource_.get_token()]() -> Loaded {
                try {
                    return {port->timeline(ssaNumber.toStdString(), token), {}, ssaNumber};
                } catch (const std::exception& error) {
                    qWarning() << "SsaTimelineViewModel::load" << error.what();
                    return {{}, QStringLiteral("Falha ao carregar a linha do tempo"), ssaNumber};
                }
            }));
    }

    QVariantList SsaTimelineViewModel::displayRows(const ports::SsaTimelineData& data) {
        QVariantList rows;
        for (const auto& entry : domain::buildSsaTimeline(data.situations, data.events)) {
            const bool situation = entry.kind == domain::SsaTimelineEntry::Kind::Situation;
            QVariantMap row;
            row.insert(QStringLiteral("kind"),
                       situation ? QStringLiteral("situacao") : QStringLiteral("evento"));
            row.insert(QStringLiteral("when"), displayTime(entry.when));
            row.insert(
                QStringLiteral("title"),
                situation
                    ? QStringLiteral("Situacao %1").arg(QString::fromStdString(entry.situacao))
                    : QString::fromStdString(entry.label));
            row.insert(QStringLiteral("detail"), situation ? QString{} : eventDetail(entry));
            row.insert(QStringLiteral("seen"), seenText(entry));
            row.insert(
                QStringLiteral("version"),
                entry.versionCount > 1
                    ? QStringLiteral("estado %1 de %2").arg(entry.version).arg(entry.versionCount)
                    : QString{});
            rows.push_back(row);
        }
        return rows;
    }

} // namespace ssa::presentation
