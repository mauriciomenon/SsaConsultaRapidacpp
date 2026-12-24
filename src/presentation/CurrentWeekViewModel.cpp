// Implementation of CurrentWeekViewModel: timer refresh of the ISO week and date/time label.
#include "presentation/CurrentWeekViewModel.h"

#include <QDateTime>
#include <QDebug>
#include <QTimer>

#include <utility>

namespace ssa::presentation {

    CurrentWeekViewModel::CurrentWeekViewModel(QObject* parent)
        : CurrentWeekViewModel([] { return QDateTime::currentDateTime(); }, parent) {}

    CurrentWeekViewModel::CurrentWeekViewModel(CurrentDateTime currentDateTime, QObject* parent)
        : QObject(parent), currentDateTime_(std::move(currentDateTime)) {
        constexpr int kRefreshIntervalMs = 60 * 1000;
        refresh();

        timer_ = new QTimer(this);
        timer_->setInterval(kRefreshIntervalMs);
        connect(timer_, &QTimer::timeout, this, &CurrentWeekViewModel::refresh);
        timer_->start();
    }

    const QString& CurrentWeekViewModel::value() const {
        return value_;
    }

    const QString& CurrentWeekViewModel::dateTimeLabel() const {
        return dateTimeLabel_;
    }

    void CurrentWeekViewModel::refresh() try {
        const auto now = currentDateTime_();
        int isoYear = 0;
        const int isoWeek = now.date().weekNumber(&isoYear);
        const auto newValue = QString::number(isoYear * 100 + isoWeek);
        if (newValue != value_) {
            value_ = newValue;
            emit valueChanged();
        }
        const auto newLabel = now.toString(QStringLiteral("dd/MM/yyyy HH:mm"));
        if (newLabel != dateTimeLabel_) {
            dateTimeLabel_ = newLabel;
            emit dateTimeLabelChanged();
        }
    } catch (const std::exception& error) {
        qWarning() << "CurrentWeekViewModel::refresh clock" << error.what();
        dateTimeLabel_ = QStringLiteral("Falha ao atualizar data/hora");
        emit dateTimeLabelChanged();
    } catch (...) {
        qWarning() << "CurrentWeekViewModel::refresh clock unknown error";
        dateTimeLabel_ = QStringLiteral("Falha interna ao atualizar data/hora");
        emit dateTimeLabelChanged();
    }

} // namespace ssa::presentation
