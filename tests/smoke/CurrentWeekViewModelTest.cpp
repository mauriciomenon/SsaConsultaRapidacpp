#include "presentation/CurrentWeekViewModel.h"

#include <QDate>
#include <QDateTime>
#include <QMetaProperty>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QTime>

#include <stdexcept>

namespace {

    class CurrentWeekViewModelTest final : public QObject {
        Q_OBJECT

      private slots:
        void refresh_reports_clock_failure_and_recovers_data() {
            QTest::addColumn<bool>("standard");
            QTest::newRow("standard") << true;
            QTest::newRow("unknown") << false;
        }

        void refresh_reports_clock_failure_and_recovers() {
            QFETCH(bool, standard);
            bool fail = false;
            ssa::presentation::CurrentWeekViewModel model([&]() -> QDateTime {
                if (fail && standard) {
                    throw std::runtime_error("clock failed");
                }
                if (fail) {
                    throw 42;
                }
                return QDateTime(QDate(2026, 7, 1), QTime(12, 0));
            });
            const auto previousWeek = model.value();
            QSignalSpy changed(&model,
                               &ssa::presentation::CurrentWeekViewModel::dateTimeLabelChanged);
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("CurrentWeekViewModel::refresh clock.*"));
            fail = true;

            QVERIFY(QMetaObject::invokeMethod(&model, "refresh", Qt::DirectConnection));

            QCOMPARE(changed.count(), 1);
            QVERIFY(model.dateTimeLabel().contains("Falha"));
            QCOMPARE(model.value(), previousWeek);
            fail = false;
            QVERIFY(QMetaObject::invokeMethod(&model, "refresh", Qt::DirectConnection));
            QCOMPARE(model.dateTimeLabel(), QString("01/07/2026 12:00"));
        }

        void value_property_has_notify_signal() {
            const QMetaProperty property =
                ssa::presentation::CurrentWeekViewModel::staticMetaObject.property(
                    ssa::presentation::CurrentWeekViewModel::staticMetaObject.indexOfProperty(
                        "value"));

            QVERIFY(property.isValid());
            QVERIFY(property.hasNotifySignal());
            QCOMPARE(property.notifySignal().name(), QByteArray("valueChanged"));
        }

        void refresh_updates_value_only_when_iso_week_changes() {
            QDateTime now(QDate(2024, 12, 29), QTime(12, 0));
            ssa::presentation::CurrentWeekViewModel model([&now] { return now; });
            QSignalSpy valueChanged(&model, &ssa::presentation::CurrentWeekViewModel::valueChanged);

            const QString firstValue = model.value();
            QVERIFY(QMetaObject::invokeMethod(&model, "refresh", Qt::DirectConnection));
            QCOMPARE(valueChanged.size(), 0);

            now = QDateTime(QDate(2024, 12, 30), QTime(12, 0));
            QVERIFY(QMetaObject::invokeMethod(&model, "refresh", Qt::DirectConnection));

            int isoYear = 0;
            const int isoWeek = now.date().weekNumber(&isoYear);
            QCOMPARE(model.value(), QString::number(isoYear * 100 + isoWeek));
            QVERIFY(model.value() != firstValue);
            QCOMPARE(valueChanged.size(), 1);
        }
    };

} // namespace

QTEST_GUILESS_MAIN(CurrentWeekViewModelTest)

#include "CurrentWeekViewModelTest.moc"
