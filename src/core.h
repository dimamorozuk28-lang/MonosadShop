#pragma once
#include <QtCore>
#include <QtSql>

struct Plant {
    int id = 0;
    QString name, latin, type, lighting;
    int heightCm = 0, price = 0, discount = 0, stock = 0;
    int finalPrice() const { return qRound(price * (100 - discount) / 100.0); }
};
struct CartItem { Plant plant; int qty = 0; };

class Cart {
public:
    bool add(const Plant &p, int qty);
    void remove(int row) { if (row >= 0 && row < items_.size()) items_.removeAt(row); }
    void clear() { items_.clear(); }
    const QList<CartItem> &items() const { return items_; }
    int subtotal() const;
    int delivery() const { return items_.isEmpty() || subtotal() >= 3000 ? 0 : 150; }
    int total() const { return subtotal() + delivery(); }
private:
    QList<CartItem> items_;
};

struct Order { int id; QString number, customer, phone, address, status; int total; };

int hedgeCount(double lengthM, double spacingM);
bool canChangeStatus(const QString &from, const QString &to);

class IRepository {
public:
    virtual ~IRepository() = default;
    virtual QList<Plant> plants() const = 0;
    virtual bool updatePlant(int id, int price, int stock) = 0;
    virtual QString createOrder(const Cart &, const QString &name,
                                const QString &phone, const QString &address) = 0;
    virtual QList<Order> orders() const = 0;
    virtual bool setStatus(int orderId, const QString &status) = 0;
    virtual QStringList topPlants() const = 0;
};

class SqliteRepository : public IRepository {
public:
    explicit SqliteRepository(const QString &path);
    ~SqliteRepository() override;
    bool isOpen() const { return db_.isOpen(); }
    QList<Plant> plants() const override;
    bool updatePlant(int id, int price, int stock) override;
    QString createOrder(const Cart &, const QString &, const QString &, const QString &) override;
    QList<Order> orders() const override;
    bool setStatus(int orderId, const QString &status) override;
    QStringList topPlants() const override;
private:
    QSqlQuery run(const QString &sql, const QVariantList &args = {}) const;
    void init();
    QSqlDatabase db_;
};
