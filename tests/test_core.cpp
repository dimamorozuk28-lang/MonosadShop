#include <QtTest>
#include "core.h"

class CoreTest : public QObject {
    Q_OBJECT
private slots:
    void cartRespectsStockAndDelivery() {
        Plant p; p.id = 1; p.price = 1000; p.stock = 3;
        Cart c;
        QVERIFY(c.add(p, 2));
        QVERIFY(!c.add(p, 2));
        QCOMPARE(c.total(), 2150);
        QVERIFY(c.add(p, 1));
        QCOMPARE(c.total(), 3000);
    }
    void rules() {
        QCOMPARE(hedgeCount(6, 0.6), 11);
        QCOMPARE(hedgeCount(0, 0.6), 0);
        QVERIFY(canChangeStatus("new", "confirmed"));
        QVERIFY(!canChangeStatus("shipped", "cancelled"));
    }
    void orderChangesStockAndCancelRestoresIt() {
        SqliteRepository r(":memory:");
        const Plant p = r.plants().first();
        Cart c; QVERIFY(c.add(p, 2));
        QVERIFY(!r.createOrder(c, "Оля", "0981234567", "№1").isEmpty());
        QCOMPARE(r.plants().first().stock, p.stock - 2);
        QVERIFY(r.setStatus(r.orders().first().id, "cancelled"));
        QCOMPARE(r.plants().first().stock, p.stock);
    }
};
QTEST_GUILESS_MAIN(CoreTest)
#include "test_core.moc"
