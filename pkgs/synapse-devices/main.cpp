// main.cpp: Графический диспетчер устройств SynapseOS
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64, ABI: Qt6 и POSIX
// Подсистема: диспетчер устройств
// Первое изменение: 03.12.2026, последнее изменение: 03.12.2026
// Доступ: общедоступный
#include "inventory.h"
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <unistd.h>
#include <cstdio>

// Отображать реальные записи ядра и сохранять выбор при обновлении снимка
class DeviceWindow : public QMainWindow {
    QString source_;
    QVector<DeviceRecord> records_;
    QMap<QString, QString> previous_;
    QTreeWidget *tree_;
    QTableWidget *properties_;
    QPlainTextEdit *events_;
    QPlainTextEdit *modules_;
    QLineEdit *search_;
    QComboBox *moduleChoice_;
    QComboBox *view_;
    QMap<QString, QStringList> moduleInfo_;
    QCheckBox *disconnected_;
    QLabel *summary_;
    QProcess *process_;
    QPushButton *inputButton_;
    QString output_;
    bool first_ = true;

    // Добавить событие наблюдения, ограничив объём журнала текущего сеанса
    void appendEvent(const QString &text) {
        events_->appendPlainText(QDateTime::currentDateTime().toString(Qt::ISODate) + "  " + text);
    }

    // Обновить таблицу свойств выбранного устройства
    void select() {
        properties_->setRowCount(0);
        inputButton_->setEnabled(false);
        inputButton_->setText("Управление вводом недоступно");
        auto *item = tree_->currentItem();
        if (!item) {
            return;
        }
        const QString id = item->data(0, Qt::UserRole).toString();
        for (const auto &d : records_) {
            if (d.id != id) {
                continue;
            }
            for (auto it = d.properties.cbegin(); it != d.properties.cend(); ++it) {
                const int row = properties_->rowCount();
                properties_->insertRow(row);
                properties_->setItem(row, 0, new QTableWidgetItem(it.key()));
                properties_->setItem(row, 1, new QTableWidgetItem(it.value()));
            }
            inputButton_->setEnabled(d.inputControl && geteuid() == 0);
            inputButton_->setText(d.inputControl ? (d.inputPaused ? "Включить ввод" : "Отключить ввод") :
                "Управление вводом недоступно");
            summary_->setText(d.name + "\n" + d.id + "\nСостояние обнаружения: " + d.state);
            return;
        }
    }

    // Менять только обработку HID-ввода через проверенный нативный интерфейс
    void toggleInput() {
        auto *item = tree_->currentItem();
        if (!item) {
            return;
        }
        const auto id = item->data(0, Qt::UserRole).toString();
        for (const auto &device : records_) {
            if (device.id != id || !device.inputControl) {
                continue;
            }
            // Таймер может обновить records_ во время модального окна
            const bool wasPaused = device.inputPaused;
            const QString question = wasPaused ? "Возобновить обработку ввода?" :
                "Приостановить ввод этого USB-устройства? Клавиши и кнопки будут отпущены. "
                "Контроллер USB и другие функции устройства продолжат работать.";
            if (QMessageBox::question(this, "Обработка ввода", question) != QMessageBox::Yes) {
                return;
            }
            if (syn_device_input_enable(id.toUtf8().constData(), wasPaused ? 1 : 0) != 0) {
                QMessageBox::warning(this, "Обработка ввода", QString::fromLocal8Bit(strerror(errno)));
                return;
            }
            appendEvent(id + (wasPaused ? " ввод включён" : " ввод приостановлен"));
            refresh();
            return;
        }
    }

    // Сохранить отчёт без выполнения команд из содержимого снимка
    void exportReport() {
        const auto path = QFileDialog::getSaveFileName(this, "Экспорт отчёта", "devices.json", "JSON (*.json)");
        if (path.isEmpty()) {
            return;
        }
        QJsonArray rows;
        for (const auto &d : records_) {
            QJsonObject row;
            for (auto it = d.properties.cbegin(); it != d.properties.cend(); ++it) {
                row.insert(it.key(), it.value());
            }
            rows.append(row);
        }
        QSaveFile file(path);
        const auto data = QJsonDocument(QJsonObject{{"schema", 1}, {"devices", rows},
            {"observedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}}).toJson();
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            QMessageBox::warning(this, "Экспорт", file.errorString());
        }
    }

    // Загружать модуль только явным выбором файла и штатной проверкой mod
    void loadModule() {
        if (geteuid() != 0) {
            QMessageBox::information(this, "Права доступа", "Загрузка модуля требует запуска от администратора");
            return;
        }
        const auto path = QFileDialog::getOpenFileName(this, "Загрузить модуль", "/lib/modules", "Модули (*.so)");
        if (path.isEmpty() || process_->state() != QProcess::NotRunning) {
            return;
        }
        if (QMessageBox::question(this, "Загрузка модуля", "Загрузить выбранный модуль ядра?\n" + path) !=
            QMessageBox::Yes) {
            return;
        }
        output_.clear();
        process_->start("/bin/synapse-devices", {"--module-load", path});
    }

    // Проверить доступность штатной операции, ядро повторно проверяет ссылки и контракт выгрузки
    void moduleAction(const QString &command) {
        const QString name = moduleChoice_->currentData().toString();
        if (name.isEmpty() || process_->state() != QProcess::NotRunning) {
            return;
        }
        if (command != "info") {
            const auto fields = moduleInfo_.value(name);
            if (geteuid() != 0 || fields.size() < 9 || fields[8] != "1" || fields[4] != "Live" ||
                fields[2].toULongLong() > 1U) {
                QMessageBox::information(this, "Операция недоступна",
                    "Нужны права администратора, работающий модуль с контрактом выгрузки и отсутствием внешних ссылок");
                return;
            }
            if (QMessageBox::question(this, "Управление модулем",
                "Выполнить " + command + " для " + name + "? Это может затронуть несколько устройств") !=
                QMessageBox::Yes) {
                return;
            }
        }
        output_.clear();
        process_->start("/bin/synapse-devices", {"--module-" + command, name});
    }

public:
    // Создать дерево устройств, вкладки свойств и наблюдение за изменениями
    explicit DeviceWindow(QString source) : source_(std::move(source)) {
        setWindowTitle("Диспетчер устройств");
        resize(1120, 740);
        auto *tools = addToolBar("Устройства");
        tools->setMovable(false);
        auto *refreshAction = tools->addAction("Обновить список");
        auto *exportAction = tools->addAction("Экспорт отчёта");
        auto *load = tools->addAction("Загрузить модуль…");
        tools->addSeparator();
        view_ = new QComboBox(this);
        view_->addItems({"По категориям", "По подключениям"});
        tools->addWidget(view_);
        search_ = new QLineEdit(this);
        search_->setPlaceholderText("Поиск по названию, идентификатору и состоянию");
        search_->setMinimumWidth(280);
        tools->addWidget(search_);
        disconnected_ = new QCheckBox("Отключённые", this);
        tools->addWidget(disconnected_);
        auto *split = new QSplitter(this);
        tree_ = new QTreeWidget(split);
        tree_->setHeaderLabels({"Устройства", "Состояние"});
        tree_->setMinimumWidth(370);
        tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        auto *right = new QWidget(split);
        auto *layout = new QVBoxLayout(right);
        summary_ = new QLabel("Выберите устройство", right);
        summary_->setWordWrap(true);
        summary_->setTextFormat(Qt::PlainText);
        layout->addWidget(summary_);
        inputButton_ = new QPushButton("Управление вводом недоступно", right);
        inputButton_->setEnabled(false);
        layout->addWidget(inputButton_);
        connect(inputButton_, &QPushButton::clicked, this, [this]() { toggleInput(); });
        auto *tabs = new QTabWidget(right);
        layout->addWidget(tabs);
        properties_ = new QTableWidget(tabs);
        properties_->setColumnCount(2);
        properties_->setHorizontalHeaderLabels({"Свойство", "Значение"});
        properties_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        properties_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        properties_->setWordWrap(true);
        tabs->addTab(properties_, "Сведения и ресурсы");
        modules_ = new QPlainTextEdit(tabs);
        modules_->setReadOnly(true);
        auto *modulePage = new QWidget(tabs);
        auto *moduleLayout = new QVBoxLayout(modulePage);
        moduleChoice_ = new QComboBox(modulePage);
        moduleLayout->addWidget(moduleChoice_);
        auto *moduleTools = new QToolBar(modulePage);
        moduleLayout->addWidget(moduleTools);
        for (const auto &operation : {QString("info"), QString("unload"), QString("restart")}) {
            const QString title = operation == "info" ? "Сведения" :
                operation == "unload" ? "Выгрузить модуль" : "Перезапустить модуль";
            auto *action = moduleTools->addAction(title);
            connect(action, &QAction::triggered, this, [this, operation]() { moduleAction(operation); });
        }
        moduleLayout->addWidget(modules_);
        tabs->addTab(modulePage, "Модули ядра");
        events_ = new QPlainTextEdit(tabs);
        events_->setReadOnly(true);
        events_->setMaximumBlockCount(2000);
        tabs->addTab(events_, "События сеанса");
        auto *notice = new QLabel("Список модулей не означает привязку к выбранному устройству. "
            "Отключение, перезапуск, обновление и откат драйвера требуют отдельного контракта "
            "устройства с ядром.", right);
        notice->setWordWrap(true);
        layout->addWidget(notice);
        setCentralWidget(split);
        split->setStretchFactor(1, 1);
        process_ = new QProcess(this);
        process_->setProcessChannelMode(QProcess::MergedChannels);
        connect(process_, &QProcess::readyReadStandardOutput, this, [this]() {
            output_ += QString::fromUtf8(process_->readAllStandardOutput());
            if (output_.size() > 65536) {
                output_ = output_.right(65536);
            }
        });
        connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus state) {
            appendEvent(QString("Операция с модулем: код %1, завершение %2").arg(code).arg(int(state)));
            QMessageBox::information(this, "Результат операции", output_);
            this->refresh();
        });
        connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
            appendEvent(process_->errorString());
        });
        connect(refreshAction, &QAction::triggered, this, [this]() { this->refresh(); });
        connect(exportAction, &QAction::triggered, this, [this]() { exportReport(); });
        connect(load, &QAction::triggered, this, [this]() { loadModule(); });
        connect(tree_, &QTreeWidget::currentItemChanged, this, [this]() { select(); });
        connect(search_, &QLineEdit::textChanged, this, [this]() { rebuild(); });
        connect(view_, &QComboBox::currentIndexChanged, this, [this]() { rebuild(); });
        connect(disconnected_, &QCheckBox::toggled, this, [this]() { rebuild(); });
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this]() { refresh(); });
        timer->start(2000);
        refresh();
    }

    // Перестроить представление, сохранив идентификатор выбранной записи
    void rebuild() {
        const auto *selected = tree_->currentItem();
        const QString id = selected ? selected->data(0, Qt::UserRole).toString() : QString();
        tree_->clear();
        QMap<QString, QTreeWidgetItem *> groups;
        QMap<QString, QTreeWidgetItem *> items;
        QTreeWidgetItem *next = nullptr;
        for (const auto &d : records_) {
            if (!disconnected_->isChecked() && d.state == "disconnected") {
                continue;
            }
            if (!(d.name + d.id + d.state).contains(search_->text(), Qt::CaseInsensitive)) {
                continue;
            }
            const QString group = view_->currentIndex() == 0 ? d.category : d.bus.toUpper();
            if (!groups.contains(group)) {
                groups[group] = new QTreeWidgetItem(tree_, {group});
                groups[group]->setExpanded(true);
            }
            auto *item = new QTreeWidgetItem(groups[group], {d.name, d.state});
            items[d.id] = item;
            item->setData(0, Qt::UserRole, d.id);
            item->setToolTip(0, d.id);
            if (d.id == id) {
                next = item;
            }
        }
        if (view_->currentIndex() == 1) {
            for (const auto &d : records_) {
                auto *child = items.value(d.id, nullptr);
                auto *parent = items.value(d.parent, nullptr);
                if (!child || !parent || child == parent) {
                    continue;
                }
                bool cycle = false;
                for (auto *ancestor = parent; ancestor; ancestor = ancestor->parent()) {
                    cycle = cycle || ancestor == child;
                }
                if (!cycle) {
                    child->parent()->removeChild(child);
                    parent->addChild(child);
                    parent->setExpanded(true);
                }
            }
        }
        if (next) {
            tree_->setCurrentItem(next);
        }
        select();
    }

    // Проверить дерево, выбор, свойства и фильтрацию в реальном графическом сеансе
    bool selfTest() {
        if (records_.isEmpty()) {
            return false;
        }
        QTreeWidgetItem *item = nullptr;
        for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
            if (!(*it)->data(0, Qt::UserRole).toString().isEmpty()) {
                item = *it;
                break;
            }
        }
        if (!item) {
            return false;
        }
        tree_->setCurrentItem(item);
        const QString id = item->data(0, Qt::UserRole).toString();
        if (properties_->rowCount() < 13) {
            return false;
        }
        view_->setCurrentIndex(1);
        if (!tree_->currentItem() || tree_->currentItem()->data(0, Qt::UserRole).toString() != id) {
            return false;
        }
        search_->setText("no-device-matches-this-query");
        if (tree_->topLevelItemCount() != 0) {
            return false;
        }
        search_->clear();
        view_->setCurrentIndex(0);
        refresh();
        return tree_->topLevelItemCount() > 0 && !records_.isEmpty();
    }

    // Читать снимок атомарно и сообщать о пропавших устройствах, не стирая данные при ошибке
    void refresh() {
        QVector<DeviceRecord> current;
        QString error;
        if (!readInventory(source_, current, error)) {
            statusBar()->showMessage("Ошибка чтения устройств: " + error);
            return;
        }
        QMap<QString, QString> now;
        for (const auto &d : current) {
            now[d.id] = d.state;
            if (!first_ && (!previous_.contains(d.id) || previous_[d.id] != d.state)) {
                appendEvent(d.id + "  " + d.state);
            }
        }
        if (!first_) {
            for (auto it = previous_.cbegin(); it != previous_.cend(); ++it) {
                if (!now.contains(it.key())) {
                    appendEvent(it.key() + "  больше не присутствует в снимке");
                }
            }
        }
        first_ = false;
        previous_ = now;
        records_ = current;
        rebuild();
        QVector<syn_module_info_v1> snapshot(4096);
        const long count = syn_modules_snapshot(snapshot.data(), size_t(snapshot.size()));
        QString modules;
        static const QStringList states = {"Unloaded", "Loading", "Loaded", "Live", "Failed", "Unloading"};
        if (count < 0) {
            modules = QStringLiteral("SynAPI: ") + QString::fromLocal8Bit(strerror(errno));
        } else if (count <= snapshot.size()) {
            for (long index = 0; index < count; index++) {
                const auto &item = snapshot[index];
                if (item.version != 1 || item.size != sizeof(item)) {
                    continue;
                }
                const QString name = QString::fromUtf8(item.name, strnlen(item.name, sizeof(item.name)));
                const QString version = QString::fromUtf8(item.module_version,
                    strnlen(item.module_version, sizeof(item.module_version)));
                const QString arch = QString::fromUtf8(item.arch, strnlen(item.arch, sizeof(item.arch)));
                modules += QString("%1 %2 %3 - %4 - %5 - %6 %7 %8\n").arg(name).arg(item.image_bytes)
                    .arg(item.references).arg(states.value(int(item.state), "Unknown")).arg(version)
                    .arg(item.flags & 1U).arg(arch).arg(item.abi);
            }
        }
        QVector<syn_module_service_info_v1> services(128);
        const long serviceCount = syn_module_services_snapshot(services.data(), size_t(services.size()));
        QString roles = "\nИнтерфейсы модулей (тег | ABI | провайдер)\n";
        if (serviceCount >= 0 && serviceCount <= services.size()) {
            for (long index = 0; index < serviceCount; index++) {
                const auto &entry = services[index];
                roles += QString("%1 | %2 | %3\n")
                    .arg(QString::fromUtf8(entry.tag, strnlen(entry.tag, sizeof(entry.tag))))
                    .arg(entry.interface_abi)
                    .arg(QString::fromUtf8(entry.provider, strnlen(entry.provider, sizeof(entry.provider))));
            }
            if (serviceCount == 0) {
                roles += "Пока нет опубликованных интерфейсов\n";
            }
        } else {
            roles += QString::fromLocal8Bit(strerror(errno));
        }
        modules_->setPlainText(modules + roles);
        const auto selectedModule = moduleChoice_->currentData().toString();
        moduleChoice_->clear();
        moduleInfo_.clear();
        for (const auto &line : modules.split('\n')) {
            const auto fields = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
            if (fields.size() < 9 || !QRegularExpression("^[A-Za-z0-9_-]{1,63}$").match(fields[0]).hasMatch()) {
                continue;
            }
            moduleInfo_[fields[0]] = fields;
            moduleChoice_->addItem(fields[0] + " | " + fields[6] + " | " + fields[4], fields[0]);
        }
        const int moduleIndex = moduleChoice_->findData(selectedModule);
        if (moduleIndex >= 0) {
            moduleChoice_->setCurrentIndex(moduleIndex);
        }
        statusBar()->showMessage(QString("SynAPI | Устройств: %1 | Обновление каждые 2 секунды").arg(records_.size()));
    }
};

// Выполнить операцию SynAPI в дочернем процессе, не блокируя графическое окно
static int moduleCommand(const QByteArray &command, const QString &argument) {
    if (command == "--module-info") {
        QVector<syn_module_info_v1> items(4096);
        const long count = syn_modules_snapshot(items.data(), size_t(items.size()));
        if (count < 0) {
            perror("SynAPI module snapshot");
            return 1;
        }
        for (long i = 0; i < count && i < items.size(); i++) {
            if (argument == QString::fromUtf8(items[i].name, strnlen(items[i].name, sizeof(items[i].name)))) {
                fprintf(stdout, "Module: %s\nState: %u\nReferences: %u\nABI: %u\nUnload contract: %u\n",
                    qPrintable(argument), items[i].state, items[i].references, items[i].abi, items[i].flags & 1U);
                return 0;
            }
        }
        return 1;
    }
    if (command == "--module-unload") {
        if (syn_module_unload_name(argument.toUtf8().constData()) == 0) {
            return 0;
        }
        perror("SynAPI module unload");
        return 1;
    }
    QString path = argument;
    if (command == "--module-restart") {
        if (!QRegularExpression("^[A-Za-z0-9_-]{1,63}$").match(argument).hasMatch()) {
            return 1;
        }
        path = "/lib/modules/" + argument + ".so";
    } else if (command != "--module-load" || !path.startsWith('/')) {
        return 1;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > 8 * 1024 * 1024) {
        fprintf(stderr, "Cannot read bounded module image\n");
        return 1;
    }
    const QByteArray image = file.read(8 * 1024 * 1024 + 1);
    if (image.size() != file.size()) {
        return 1;
    }
    if (command == "--module-restart" && syn_module_unload_name(argument.toUtf8().constData()) != 0) {
        perror("SynAPI module unload");
        return 1;
    }
    if (syn_module_load_image(image.constData(), size_t(image.size())) != 0) {
        perror("SynAPI module load");
        return 1;
    }
    fprintf(stdout, "SynAPI module operation completed\n");
    return 0;
}

// Запустить диспетчер устройств или проверку формата снимка без графического сеанса
int main(int argc, char **argv) {
    if (argc == 3 && QByteArray(argv[1]).startsWith("--module-")) {
        return moduleCommand(QByteArray(argv[1]), QString::fromLocal8Bit(argv[2]));
    }
    if (argc == 3 && QByteArray(argv[1]) == "--check-inventory") {
        QVector<DeviceRecord> records;
        QString error;
        const bool ok = readInventory(QString::fromLocal8Bit(argv[2]), records, error);
        fprintf(ok ? stdout : stderr, "%s\n", ok ? "DEVICE_INVENTORY_PASS" : qPrintable(error));
        return ok ? 0 : 1;
    }
    QApplication app(argc, argv);
    const QString source = argc == 3 && QByteArray(argv[1]) == "--inventory" ?
        QString::fromLocal8Bit(argv[2]) : QStringLiteral("/proc/device-inventory");
    DeviceWindow window(source);
    window.show();
    if (argc == 2 && QByteArray(argv[1]) == "--self-test") {
        QTimer::singleShot(500, &window, [&app, &window]() {
            const bool ok = window.selfTest();
            fprintf(stdout, "%s\n", ok ? "DEVICE_MANAGER_GUI_PASS" : "DEVICE_MANAGER_GUI_FAIL");
            app.exit(ok ? 0 : 1);
        });
    }
    return app.exec();
}
