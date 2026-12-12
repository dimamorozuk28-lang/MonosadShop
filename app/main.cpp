#include <QtWidgets>
#include "core.h"

static QTableWidget *makeTable(const QStringList &headers) {
    auto *t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    return t;
}
static void addRow(QTableWidget *t, const QStringList &cells) {
    const int r = t->rowCount();
    t->insertRow(r);
    for (int c = 0; c < cells.size(); ++c) t->setItem(r, c, new QTableWidgetItem(cells[c]));
}

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(IRepository &repo) : repo_(repo) {
        setWindowTitle("Monosad — магазин рослин");
        resize(950, 600);
        auto *tabs = new QTabWidget;
        setCentralWidget(tabs);
        auto page = [tabs](const QString &title) {
            auto *w = new QWidget;
            tabs->addTab(w, title);
            return new QVBoxLayout(w);
        };
        auto button = [this](QLayout *l, const QString &text, auto slot) {
            auto *b = new QPushButton(text);
            l->addWidget(b);
            connect(b, &QPushButton::clicked, this, slot);
        };

        auto *cat = page("Каталог");
        search_ = new QLineEdit;
        search_->setPlaceholderText("Пошук за назвою, типом або освітленням");
        cat->addWidget(search_);
        catalog_ = makeTable({"Назва", "Латинська", "Тип", "Світло", "Висота, см", "Ціна, грн", "Залишок"});
        cat->addWidget(catalog_);
        qty_ = new QSpinBox;
        qty_->setRange(1, 1000);
        cat->addWidget(qty_);
        button(cat, "Додати в кошик", [this] {
            const int r = catalog_->currentRow();
            if (r < 0) return;
            if (!cart_.add(shown_[r], qty_->value())) warn("Недостатньо рослин на складі");
            refresh();
        });
        button(cat, "Порівняти вибрані (2–4)", [this] { compare(); });
        button(cat, "Адмін: змінити ціну й залишок", [this] { edit(); });
        connect(search_, &QLineEdit::textChanged, this, [this] { refresh(); });

        auto *cart = page("Кошик");
        cartTable_ = makeTable({"Рослина", "Кількість", "Сума, грн"});
        cart->addWidget(cartTable_);
        button(cart, "Прибрати позицію", [this] { cart_.remove(cartTable_->currentRow()); refresh(); });
        sum_ = new QLabel;
        cart->addWidget(sum_);
        auto *form = new QFormLayout;
        auto *name = new QLineEdit, *phone = new QLineEdit, *address = new QLineEdit;
        form->addRow("Ім’я", name);
        form->addRow("Телефон (0XXXXXXXXX)", phone);
        form->addRow("Відділення Нової Пошти", address);
        cart->addLayout(form);
        button(cart, "Оформити замовлення", [this, name, phone, address] {
            const QString n = repo_.createOrder(cart_, name->text(), phone->text(), address->text());
            if (n.isEmpty()) return warn("Перевірте кошик, дані клієнта та залишки");
            cart_.clear();
            refresh();
            QMessageBox::information(this, "Замовлення", "Оформлено: " + n);
        });

        auto *calc = page("Живопліт");
        auto *cf = new QFormLayout;
        calc->addLayout(cf);
        auto *kind = new QComboBox;
        kind->addItem("Туї та інші хвойні (0,6 м)", 0.6);
        kind->addItem("Кущі (0,8 м)", 0.8);
        kind->addItem("Злаки (0,3 м)", 0.3);
        auto *len = new QDoubleSpinBox;
        len->setRange(0, 1000);
        len->setSuffix(" м");
        auto *result = new QLabel("—");
        cf->addRow("Рослини", kind);
        cf->addRow("Довжина", len);
        cf->addRow("Потрібно", result);
        calc->addStretch();
        auto count = [=] { result->setText(QString("%1 шт.").arg(hedgeCount(len->value(), kind->currentData().toDouble()))); };
        connect(len, &QDoubleSpinBox::valueChanged, this, count);
        connect(kind, &QComboBox::currentIndexChanged, this, count);

        auto *ord = page("Замовлення (адмін)");
        orderTable_ = makeTable({"Номер", "Клієнт", "Телефон", "Відділення", "Статус", "Сума, грн"});
        ord->addWidget(orderTable_);
        const QList<QPair<QString, QString>> actions{{"Підтвердити", "confirmed"}, {"Відправлено", "shipped"},
                                                     {"Виконано", "completed"}, {"Скасувати", "cancelled"}};
        for (const auto &a : actions)
            button(ord, a.first, [this, s = a.second] {
                const int r = orderTable_->currentRow();
                if (r < 0) return;
                if (!repo_.setStatus(orders_[r].id, s)) warn("Такий перехід статусу неможливий");
                refresh();
            });
        top_ = new QLabel;
        ord->addWidget(top_);
        refresh();
    }
private:
    void warn(const QString &text) { QMessageBox::warning(this, "Увага", text); }
    void refresh() {
        const QString s = search_->text();
        shown_.clear();
        catalog_->setRowCount(0);
        for (const auto &p : repo_.plants()) {
            if (!(p.name + ' ' + p.latin + ' ' + p.type + ' ' + p.lighting).contains(s, Qt::CaseInsensitive)) continue;
            shown_ << p;
            addRow(catalog_, {p.name, p.latin, p.type, p.lighting, QString::number(p.heightCm),
                              QString::number(p.finalPrice()), QString::number(p.stock)});
        }
        cartTable_->setRowCount(0);
        for (const auto &i : cart_.items())
            addRow(cartTable_, {i.plant.name, QString::number(i.qty), QString::number(i.plant.finalPrice() * i.qty)});
        sum_->setText(QString("Товари: %1 грн · Доставка: %2 грн · Разом: %3 грн")
                          .arg(cart_.subtotal()).arg(cart_.delivery()).arg(cart_.total()));
        orders_ = repo_.orders();
        orderTable_->setRowCount(0);
        for (const auto &o : orders_)
            addRow(orderTable_, {o.number, o.customer, o.phone, o.address, o.status, QString::number(o.total)});
        top_->setText("Популярні рослини:\n" + repo_.topPlants().join('\n'));
    }
    void compare() {
        const auto rows = catalog_->selectionModel()->selectedRows();
        if (rows.size() < 2 || rows.size() > 4) return warn("Виберіть від 2 до 4 рослин (Ctrl+клік)");
        QString text;
        for (const auto &i : rows) {
            const Plant &p = shown_[i.row()];
            text += QString("%1: %2 грн, %3 см, %4\n").arg(p.name).arg(p.finalPrice()).arg(p.heightCm).arg(p.lighting);
        }
        QMessageBox::information(this, "Порівняння", text);
    }
    void edit() {
        const int r = catalog_->currentRow();
        if (r < 0) return;
        const Plant p = shown_[r];
        bool ok = false;
        const int price = QInputDialog::getInt(this, p.name, "Базова ціна, грн", p.price, 1, 1000000, 1, &ok);
        if (!ok) return;
        const int stock = QInputDialog::getInt(this, p.name, "Залишок", p.stock, 0, 100000, 1, &ok);
        if (!ok) return;
        repo_.updatePlant(p.id, price, stock);
        cart_.clear();
        refresh();
    }
    IRepository &repo_;
    Cart cart_;
    QList<Plant> shown_;
    QList<Order> orders_;
    QTableWidget *catalog_, *cartTable_, *orderTable_;
    QLineEdit *search_;
    QSpinBox *qty_;
    QLabel *sum_, *top_;
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("MonosadShop");
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    SqliteRepository repo(argc > 1 ? app.arguments().at(1) : dir + "/shop.db");
    if (!repo.isOpen()) {
        QMessageBox::critical(nullptr, "Помилка", "Не вдалося відкрити базу даних");
        return 1;
    }
    MainWindow w(repo);
    w.show();
    return app.exec();
}
