#include "core.h"
#include <cmath>

bool Cart::add(const Plant &p, int qty) {
    if (qty <= 0) return false;
    for (auto &i : items_)
        if (i.plant.id == p.id) {
            if (i.qty + qty > p.stock) return false;
            i.qty += qty;
            return true;
        }
    if (qty > p.stock) return false;
    items_.append({p, qty});
    return true;
}
int Cart::subtotal() const {
    int sum = 0;
    for (const auto &i : items_) sum += i.plant.finalPrice() * i.qty;
    return sum;
}
int hedgeCount(double length, double spacing) {
    if (length <= 0 || spacing <= 0) return 0;
    return int(std::floor(length / spacing + 1e-9)) + 1;
}
bool canChangeStatus(const QString &from, const QString &to) {
    if (to == "cancelled") return from == "new" || from == "confirmed";
    return (from == "new" && to == "confirmed") || (from == "confirmed" && to == "shipped")
        || (from == "shipped" && to == "completed");
}

SqliteRepository::SqliteRepository(const QString &path) {
    db_ = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
    db_.setDatabaseName(path);
    if (db_.open()) init();
}
SqliteRepository::~SqliteRepository() {
    const QString name = db_.connectionName();
    db_.close();
    db_ = QSqlDatabase();
    QSqlDatabase::removeDatabase(name);
}
QSqlQuery SqliteRepository::run(const QString &sql, const QVariantList &args) const {
    QSqlQuery q(db_);
    q.prepare(sql);
    for (const auto &a : args) q.addBindValue(a);
    if (!q.exec()) qWarning() << q.lastError().text();
    return q;
}
void SqliteRepository::init() {
    run("CREATE TABLE IF NOT EXISTS plants(id INTEGER PRIMARY KEY, name TEXT, latin TEXT, type TEXT,"
        " lighting TEXT, height INT, price INT, discount INT, stock INT CHECK(stock>=0))");
    run("CREATE TABLE IF NOT EXISTS orders(id INTEGER PRIMARY KEY, name TEXT, phone TEXT,"
        " address TEXT, status TEXT DEFAULT 'new', total INT DEFAULT 0)");
    run("CREATE TABLE IF NOT EXISTS items(order_id INT, plant_id INT, price INT, qty INT)");
    auto count = run("SELECT COUNT(*) FROM plants");
    if (!count.next() || count.value(0).toInt() > 0) return;
    const char *demo[] = {
        "Туя Смарагд|Thuja occidentalis Smaragd|хвойна|сонце|120|590|0|80",
        "Туя Брабант|Thuja occidentalis Brabant|хвойна|півтінь|100|420|0|120",
        "Ялівець Блу Арроу|Juniperus Blue Arrow|хвойна|сонце|150|1800|10|25",
        "Сосна гірська|Pinus mugo|хвойна|сонце|60|1900|0|18",
        "Самшит вічнозелений|Buxus sempervirens|кущ|півтінь|40|1300|0|40",
        "Гортензія Лаймлайт|Hydrangea Limelight|кущ|півтінь|150|1450|15|30",
        "Міскантус Грацилімус|Miscanthus Gracillimus|злак|сонце|130|550|0|50",
        "Клен японський|Acer palmatum|дерево|півтінь|200|4000|0|6",
        "Нівакі з сосни|Pinus sylvestris Niwaki|нівакі|сонце|180|18000|0|2"};
    for (const char *row : demo) {
        const auto f = QString::fromUtf8(row).split('|');
        run("INSERT INTO plants(name,latin,type,lighting,height,price,discount,stock) VALUES(?,?,?,?,?,?,?,?)",
            {f[0], f[1], f[2], f[3], f[4].toInt(), f[5].toInt(), f[6].toInt(), f[7].toInt()});
    }
}
QList<Plant> SqliteRepository::plants() const {
    QList<Plant> list;
    auto q = run("SELECT id,name,latin,type,lighting,height,price,discount,stock FROM plants ORDER BY name");
    while (q.next())
        list.append({q.value(0).toInt(), q.value(1).toString(), q.value(2).toString(),
                     q.value(3).toString(), q.value(4).toString(), q.value(5).toInt(),
                     q.value(6).toInt(), q.value(7).toInt(), q.value(8).toInt()});
    return list;
}
bool SqliteRepository::updatePlant(int id, int price, int stock) {
    if (price <= 0 || stock < 0) return false;
    return run("UPDATE plants SET price=?, stock=? WHERE id=?", {price, stock, id}).numRowsAffected() == 1;
}
QString SqliteRepository::createOrder(const Cart &cart, const QString &name,
                                      const QString &phone, const QString &address) {
    static const QRegularExpression phoneRe("^\\+?380\\d{9}$|^0\\d{9}$");
    if (cart.items().isEmpty() || name.trimmed().isEmpty() || address.trimmed().isEmpty()
        || !phoneRe.match(phone).hasMatch() || !db_.transaction())
        return {};
    auto fail = [this] { db_.rollback(); return QString(); };
    auto ins = run("INSERT INTO orders(name,phone,address) VALUES(?,?,?)", {name.trimmed(), phone, address.trimmed()});
    if (ins.numRowsAffected() != 1) return fail();
    const int id = ins.lastInsertId().toInt();
    int subtotal = 0;
    for (const auto &i : cart.items()) {
        if (run("UPDATE plants SET stock=stock-? WHERE id=? AND stock>=?",
                {i.qty, i.plant.id, i.qty}).numRowsAffected() != 1) return fail();
        const int price = i.plant.finalPrice();
        if (run("INSERT INTO items VALUES(?,?,?,?)", {id, i.plant.id, price, i.qty}).numRowsAffected() != 1)
            return fail();
        subtotal += price * i.qty;
    }
    run("UPDATE orders SET total=? WHERE id=?", {subtotal + (subtotal >= 3000 ? 0 : 150), id});
    if (!db_.commit()) return fail();
    return QString("GH-%1").arg(id, 5, 10, QChar('0'));
}
QList<Order> SqliteRepository::orders() const {
    QList<Order> list;
    auto q = run("SELECT id,name,phone,address,status,total FROM orders ORDER BY id DESC");
    while (q.next())
        list.append({q.value(0).toInt(), QString("GH-%1").arg(q.value(0).toInt(), 5, 10, QChar('0')),
                     q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                     q.value(4).toString(), q.value(5).toInt()});
    return list;
}
bool SqliteRepository::setStatus(int id, const QString &status) {
    auto q = run("SELECT status FROM orders WHERE id=?", {id});
    if (!q.next() || !canChangeStatus(q.value(0).toString(), status)) return false;
    q.finish();
    if (!db_.transaction()) return false;
    bool ok = run("UPDATE orders SET status=? WHERE id=?", {status, id}).numRowsAffected() == 1;
    if (ok && status == "cancelled")
        ok = !run("UPDATE plants SET stock=stock+(SELECT SUM(qty) FROM items WHERE order_id=? AND plant_id=plants.id)"
                  " WHERE id IN (SELECT plant_id FROM items WHERE order_id=?)", {id, id}).lastError().isValid();
    if (ok && db_.commit()) return true;
    db_.rollback();
    return false;
}
QStringList SqliteRepository::topPlants() const {
    QStringList list;
    auto q = run("SELECT p.name, SUM(i.qty) n FROM items i JOIN plants p ON p.id=i.plant_id"
                 " JOIN orders o ON o.id=i.order_id WHERE o.status!='cancelled'"
                 " GROUP BY p.id ORDER BY n DESC LIMIT 5");
    while (q.next()) list << q.value(0).toString() + " — " + q.value(1).toString() + " шт.";
    return list;
}
