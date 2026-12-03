// main.cpp: Менеджер установленных и загруженных модулей ядра
// Автор: Елчинян Арен Артурович, 2026
// Архитектура: x86_64 и AArch64, ABI: SynAPI и Qt6
// Подсистема: менеджер модулей, первое и последнее изменение: 03.12.2026
// Доступ: общедоступный
#include "module-file.h"
#include <synapse/management-api.h>
#include <QApplication>
#include <QAction>
#include <QMap>
#include <QComboBox>
#include <QCryptographicHash>
#include <QMainWindow>
#include <QTableWidget>
#include <QHeaderView>
#include <QToolBar>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QProcess>
#include <QMessageBox>
#include <QFileDialog>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <unistd.h>
#include <cstdio>
#include <cerrno>

struct ModuleRow {
    QString name, version, arch, path, error, sourceText, sha256;
    uint32_t sourceKind = 0;
    uint64_t fileBytes = 0;
    uint32_t abi = 0, flags = 0, references = 0, state = 0;
    bool loaded = false, valid = false, nameLoaded = false;
};

// Отображать состояние реестра без адресов ядра
static QString moduleState(uint32_t state) {
    switch (state) {
    case 1: return "Загружается";
    case 2: return "Подготовлен";
    case 3: return "Работает";
    case 4: return "Ошибка";
    case 5: return "Выгружается";
    default: return "Не загружен";
    }
}

// Хранить файлы и экземпляры раздельно, ядро не сообщает имя загруженного файла
static bool moduleRows(QVector<ModuleRow> &rows, QString &error) {
    QMap<QString, syn_module_info_v1> registry;
    QVector<syn_module_source_v1> sourceItems(4096);
    const long sourceCount = syn_module_sources(sourceItems.data(), size_t(sourceItems.size()));
    if (sourceCount < 0 || sourceCount > sourceItems.size()) {
        error = sourceCount < 0 ? QString::fromLocal8Bit(strerror(errno)) : "Повреждён снимок источников";
        return false;
    }
    QMap<QString, syn_module_source_v1> sources;
    for (long index = 0; index < sourceCount; index++) {
        const auto &source = sourceItems[index];
        if (source.version != 1 || source.size != sizeof(source) || source.reserved != 0 ||
            !memchr(source.module.name, 0, sizeof(source.module.name)) ||
            source.module.version != 1 || source.module.size != sizeof(source.module) ||
            !memchr(source.module.module_version, 0, sizeof(source.module.module_version)) ||
            !memchr(source.module.arch, 0, sizeof(source.module.arch)) || !memchr(source.path, 0, sizeof(source.path)) ||
            source.kind < SYN_MODULE_SOURCE_BOOT || source.kind > SYN_MODULE_SOURCE_MEMORY) {
            error = "Неподдерживаемая запись источника SynAPI";
            return false;
        }
        sources.insert(QString::fromUtf8(source.module.name), source);
        registry.insert(QString::fromUtf8(source.module.name), source.module);
    }
    rows.clear();
    QDirIterator files(SYN_MODULE_DIRECTORY, {"*.skm"}, QDir::Files | QDir::NoSymLinks,
                       QDirIterator::Subdirectories);
    while (files.hasNext()) {
        if (rows.size() >= 4096) {
            error = "Слишком много файлов модулей";
            return false;
        }
        ModuleRow row;
        row.path = files.next();
        row.name = QFileInfo(row.path).completeBaseName();
        syn_module_file_info_v1 info = {};
        QByteArray bytes;
        row.valid = moduleFile(row.path, info, bytes, row.error);
        if (row.valid) {
            row.name = QString::fromUtf8(info.name);
            row.version = QString::fromUtf8(info.version);
            row.arch = QString::fromUtf8(info.arch);
            row.abi = info.abi;
            row.flags = info.flags;
        }
        row.nameLoaded = registry.contains(row.name);
        rows.append(row);
    }
    for (auto it = registry.cbegin(); it != registry.cend(); ++it) {
        const auto &entry = it.value();
        ModuleRow row;
        row.name = it.key();
        row.version = QString::fromUtf8(entry.module_version);
        row.arch = QString::fromUtf8(entry.arch);
        row.abi = entry.abi;
        row.flags = entry.flags;
        row.references = entry.references;
        row.state = entry.state;
        if (!sources.contains(row.name)) {
            error = "Реестр модулей изменился во время чтения";
            return false;
        }
        const auto &source = sources[row.name];
        row.path = QString::fromUtf8(source.path);
        row.sourceKind = source.kind;
        row.fileBytes = source.file_bytes;
        row.sha256 = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(source.sha256), 32).toHex());
        row.sourceText = source.kind == SYN_MODULE_SOURCE_BOOT ? "Загрузочный раздел" :
            source.kind == SYN_MODULE_SOURCE_FILE ? "Файл" : "Память";
        if (source.kind == SYN_MODULE_SOURCE_FILE) {
            syn_module_file_info_v1 info = {};
            QByteArray bytes;
            QString fileError;
            row.valid = moduleFile(row.path, info, bytes, fileError);
            if (!row.valid) {
                row.error = "Исходный файл недоступен: " + fileError;
            } else if (QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) !=
                       row.sha256) {
                row.error = "Файл на диске изменён после загрузки";
            }
        }
        row.loaded = true;
        row.nameLoaded = true;
        rows.append(row);
    }
    error.clear();
    return true;
}

// Получить опубликованные роли через нативный интерфейс
static QString moduleRoles(const QString &provider) {
    QVector<syn_module_service_info_v1> roles(4096);
    const long count = syn_module_services_snapshot(roles.data(), size_t(roles.size()));
    if (count < 0 || count > roles.size()) {
        return "Не удалось получить роли: " + QString::fromLocal8Bit(strerror(errno));
    }
    QStringList result;
    for (long index = 0; index < count; index++) {
        const auto &role = roles[index];
        if (role.version != 1 || role.size != sizeof(role) ||
            !memchr(role.provider, 0, sizeof(role.provider)) || !memchr(role.tag, 0, sizeof(role.tag))) {
            return "Неподдерживаемая запись роли";
        }
        if (provider == QString::fromUtf8(role.provider)) {
            result.append(QString("%1 | ABI %2").arg(QString::fromUtf8(role.tag)).arg(role.interface_abi));
        }
    }
    return result.isEmpty() ? "Нет опубликованных ролей" : result.join("\n");
}

// Объяснить ограничение выгрузки до запроса к ядру
static QString unloadBlock(const ModuleRow &row) {
    if (geteuid() != 0) {
        return "Нужны права администратора";
    }
    if (!row.loaded || row.state != 3) {
        return "Модуль не работает";
    }
    if (!(row.flags & 1U)) {
        return "Модуль не разрешает выгрузку";
    }
    if (row.references > 1) {
        return "Модуль используется";
    }
    return {};
}

// Выполнить изменение в отдельном процессе, передавая ядру проверенный буфер
static int moduleOperation(const QByteArray &operation, const QString &argument, const QString &replacement) {
    if (operation == "--unload") {
        if (!moduleName(argument)) {
            return 2;
        }
        if (syn_module_unload_name(argument.toUtf8().constData()) == 0) {
            return 0;
        }
    } else if (operation == "--load" || operation == "--restart") {
        syn_module_file_info_v1 info = {};
        QByteArray bytes;
        QString error;
        if (!moduleFile(operation == "--load" ? argument : replacement, info, bytes, error) ||
            (operation == "--restart" && argument != QString::fromUtf8(info.name))) {
            fprintf(stderr, "%s\n", qPrintable(error.isEmpty() ? "Имя нового модуля не совпадает" : error));
            return 2;
        }
        if (operation == "--restart" && syn_module_unload_name(argument.toUtf8().constData()) != 0) {
            perror("SynAPI unload");
            return 1;
        }
        if (syn_module_load_file((operation == "--load" ? argument : replacement).toUtf8().constData()) == 0) {
            return 0;
        }
        if (operation == "--restart") {
            fprintf(stderr, "Прежний экземпляр выгружен, загрузить новый не удалось\n");
        }
    } else {
        return 2;
    }
    perror("SynAPI module");
    return 1;
}

class ModuleWindow : public QMainWindow {
    QVector<ModuleRow> rows_;
    QTableWidget *table_;
    QPlainTextEdit *details_;
    QPlainTextEdit *events_;
    QLineEdit *search_;
    QComboBox *scope_;
    QAction *load_, *unload_, *restart_;
    QProcess *process_;
    QString output_;

    // Вернуть копию выбранной записи до любого вложенного цикла сообщений Qt
    ModuleRow selection() const {
        const int row = table_->currentRow();
        if (row < 0 || row >= rows_.size()) {
            return {};
        }
        return rows_[row];
    }

    // Уточнить сведения и разрешённые действия для выбранного модуля
    void select() {
        const auto row = selection();
        const bool idle = process_->state() == QProcess::NotRunning;
        load_->setEnabled(idle && geteuid() == 0 && row.valid && !row.nameLoaded);
        const QString block = unloadBlock(row);
        unload_->setEnabled(idle && block.isEmpty());
        restart_->setEnabled(idle && block.isEmpty());
        unload_->setToolTip(block);
        restart_->setToolTip(block);
        if (row.name.isEmpty()) {
            details_->clear();
            return;
        }
        details_->setPlainText(QString("Модуль: %1\nФайл: %2\nВерсия: %3\nАрхитектура: %4\nABI: %5\n"
            "Ссылки: %6\nВыгрузка: %7\n%8\n\nРоли\n%9").arg(row.name,
                row.sourceKind == SYN_MODULE_SOURCE_MEMORY ? "Загрузка из памяти" : row.path, row.version, row.arch)
            .arg(row.abi).arg(row.references).arg(block.isEmpty() ? "Разрешена" : block)
            .arg(row.error).arg(row.loaded ? moduleRoles(row.name) : "Модуль не загружен") +
            (row.loaded ? QString("\n\nИсточник: %1\nРазмер файла: %2 байт\nSHA-256: %3")
                .arg(row.sourceText).arg(row.fileBytes).arg(row.sha256) : QString()));
    }

    // Сохранить выбор и фильтр после обновления реестра
    void rebuild(const QString &name = {}, const QString &path = {}) {
        auto selected = selection();
        if (!name.isEmpty()) {
            selected.name = name;
            selected.path = path;
        }
        table_->setRowCount(rows_.size());
        int next = -1;
        for (int index = 0; index < rows_.size(); index++) {
            const auto &row = rows_[index];
            const QString state = row.loaded ? moduleState(row.state) :
                !row.valid ? "Ошибка файла" : row.nameLoaded ? "Файл на диске" : "Не загружен";
            const QStringList values = {row.name, state, row.version, row.arch, QString::number(row.abi),
                                        QString::number(row.references), row.sourceKind == SYN_MODULE_SOURCE_MEMORY ? "Память" : row.path};
            for (int column = 0; column < values.size(); column++) {
                table_->setItem(index, column, new QTableWidgetItem(values[column]));
            }
            table_->setRowHidden(index, !(row.name + row.path + state).contains(search_->text(), Qt::CaseInsensitive) ||
                (scope_->currentIndex() == 0 ? !row.loaded : row.loaded));
            if (row.name == selected.name && row.path == selected.path && row.loaded == selected.loaded) {
                next = index;
            }
        }
        if (next >= 0 && table_->isRowHidden(next)) {
            next = -1;
        }
        if (next < 0) {
            for (int index = 0; index < table_->rowCount(); index++) {
                if (!table_->isRowHidden(index)) {
                    next = index;
                    break;
                }
            }
        }
        if (next >= 0) {
            table_->setCurrentCell(next, 0);
        }
        select();
    }

    // Прочитать снимок без подмены ошибок пустым списком
    void refresh() {
        QVector<ModuleRow> current;
        QString error;
        if (!moduleRows(current, error)) {
            statusBar()->showMessage("Ошибка чтения: " + error);
            return;
        }
        const auto selected = selection();
        table_->blockSignals(true);
        rows_ = current;
        rebuild(selected.name, selected.path);
        table_->blockSignals(false);
        qsizetype loadedCount = 0;
        for (const auto &row : rows_) {
            if (row.loaded) {
                loadedCount++;
            }
        }
        statusBar()->showMessage(QString("SynAPI | Загружено: %1 | Файлов: %2 | /synapse/modules/")
            .arg(loadedCount).arg(rows_.size() - loadedCount));
    }

    // Запустить действие с копией выбранного имени и пути, не используя оболочку
    void operate(const QByteArray &operation, const QString &path = {}) {
        const auto row = selection();
        if (process_->state() != QProcess::NotRunning || geteuid() != 0) {
            return;
        }
        QString file = path.isEmpty() ? row.path : path;
        if (operation == "--restart" && (file.isEmpty() || row.sourceKind == SYN_MODULE_SOURCE_BOOT)) {
            file = QFileDialog::getOpenFileName(this, "Файл для перезапуска модуля",
                QString(SYN_MODULE_DIRECTORY) + row.name + SYN_MODULE_SUFFIX, "Модули SynapseOS (*.skm)");
            if (file.isEmpty()) {
                return;
            }
        }
        const QString question = operation == "--restart" ?
            "Перезапустить модуль? Если новый экземпляр не загрузится, прежний останется выгруженным." :
            operation == "--unload" ? "Выгрузить выбранный модуль?" : "Загрузить выбранный модуль?";
        if (QMessageBox::question(this, "Управление модулем", question + "\n" +
            (operation == "--load" ? file : row.name)) != QMessageBox::Yes) {
            return;
        }
        QStringList arguments{QString::fromLatin1(operation), operation == "--load" ? file : row.name};
        if (operation == "--restart") {
            arguments.append(file);
        }
        output_.clear();
        process_->start("/bin/synapse-modules", arguments);
        select();
    }

public:
    // Создать отдельное окно менеджера без привязки к выбранному устройству
    ModuleWindow() {
        setWindowTitle("Менеджер модулей");
        resize(1120, 740);
        auto *tools = addToolBar("Модули");
        tools->setMovable(false);
        auto *refreshAction = tools->addAction("Обновить");
        load_ = tools->addAction("Загрузить");
        unload_ = tools->addAction("Выгрузить");
        restart_ = tools->addAction("Перезапустить");
        auto *open = tools->addAction("Открыть файл…");
        scope_ = new QComboBox(this);
        scope_->addItems({"Загруженные", "Файлы на диске"});
        tools->addWidget(scope_);
        search_ = new QLineEdit(this);
        search_->setPlaceholderText("Поиск модуля");
        tools->addWidget(search_);
        auto *split = new QSplitter(Qt::Vertical, this);
        table_ = new QTableWidget(split);
        table_->setColumnCount(7);
        table_->verticalHeader()->hide();
        table_->setHorizontalHeaderLabels({"Модуль", "Состояние", "Версия", "Архитектура", "ABI", "Ссылки", "Файл"});
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setSelectionMode(QAbstractItemView::SingleSelection);
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
        details_ = new QPlainTextEdit(split);
        details_->setReadOnly(true);
        events_ = new QPlainTextEdit(split);
        events_->setReadOnly(true);
        events_->setMaximumBlockCount(200);
        split->setSizes({400, 220, 80});
        setCentralWidget(split);
        process_ = new QProcess(this);
        process_->setProcessChannelMode(QProcess::MergedChannels);
        connect(process_, &QProcess::readyReadStandardOutput, this, [this]() {
            output_ += QString::fromUtf8(process_->readAllStandardOutput());
            output_ = output_.right(65536);
        });
        connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
            events_->appendPlainText(QString("Код завершения: %1\n%2").arg(code).arg(output_));
            refresh();
        });
        connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
            events_->appendPlainText(process_->errorString());
            select();
        });
        connect(refreshAction, &QAction::triggered, this, [this]() { refresh(); });
        connect(load_, &QAction::triggered, this, [this]() { operate("--load"); });
        connect(unload_, &QAction::triggered, this, [this]() { operate("--unload"); });
        connect(restart_, &QAction::triggered, this, [this]() { operate("--restart"); });
        connect(open, &QAction::triggered, this, [this]() {
            const QString path = QFileDialog::getOpenFileName(this, "Модуль ядра", SYN_MODULE_DIRECTORY,
                                                             "Модули SynapseOS (*.skm)");
            if (!path.isEmpty()) {
                operate("--load", path);
            }
        });
        connect(table_, &QTableWidget::currentCellChanged, this, [this]() { select(); });
        connect(search_, &QLineEdit::textChanged, this, [this]() { rebuild(); });
        connect(scope_, &QComboBox::currentIndexChanged, this, [this]() { rebuild(); });
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this]() { refresh(); });
        timer->start(3000);
        refresh();
    }

    // Проверить работу списка, выделения и фильтра в гостевом сеансе
    bool selfTest() {
        if (rows_.isEmpty()) {
            return false;
        }
        int visible = -1;
        for (int index = 0; index < table_->rowCount(); index++) {
            if (!table_->isRowHidden(index)) {
                visible = index;
                break;
            }
        }
        if (visible < 0) {
            return false;
        }
        table_->setCurrentCell(visible, 0);
        if (details_->toPlainText().isEmpty()) {
            return false;
        }
        search_->setText("no-module-matches-this-query");
        for (int index = 0; index < table_->rowCount(); index++) {
            if (!table_->isRowHidden(index)) {
                return false;
            }
        }
        search_->clear();
        scope_->setCurrentIndex(1);
        bool haveFile = false;
        for (int index = 0; index < table_->rowCount(); index++) {
            haveFile = haveFile || !table_->isRowHidden(index);
        }
        scope_->setCurrentIndex(0);
        return haveFile && table_->rowCount() == rows_.size();
    }
};

// Обслужить действия без графики или открыть менеджер модулей
int main(int argc, char **argv) {
    if (argc == 3 && QByteArray(argv[1]) == "--check-file") {
        syn_module_file_info_v1 info = {};
        QByteArray bytes;
        QString error;
        const bool ok = moduleFile(QString::fromLocal8Bit(argv[2]), info, bytes, error, false);
        fprintf(ok ? stdout : stderr, "%s\n", ok ? "MODULE_FILE_PASS" : qPrintable(error));
        return ok ? 0 : 1;
    }
    if (argc == 3 || argc == 4) {
        return moduleOperation(argv[1], QString::fromLocal8Bit(argv[2]),
                               argc == 4 ? QString::fromLocal8Bit(argv[3]) : QString());
    }
    if (argc == 2 && QByteArray(argv[1]) == "--list") {
        QVector<ModuleRow> rows;
        QString error;
        if (!moduleRows(rows, error)) {
            fprintf(stderr, "%s\n", qPrintable(error));
            return 1;
        }
        QJsonArray result;
        for (const auto &row : rows) {
            result.append(QJsonObject{{"name", row.name}, {"path", row.path}, {"loaded", row.loaded},
                {"valid", row.valid}, {"version", row.version}, {"abi", int(row.abi)}, {"error", row.error},
                {"sourceKind", int(row.sourceKind)}, {"source", row.sourceText}, {"sha256", row.sha256},
                {"fileBytes", qint64(row.fileBytes)}});
        }
        const auto bytes = QJsonDocument(result).toJson();
        fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout);
        return 0;
    }
    QApplication app(argc, argv);
    ModuleWindow window;
    window.show();
    if (argc == 2 && QByteArray(argv[1]) == "--self-test") {
        QTimer::singleShot(500, &window, [&app, &window]() {
            const bool ok = window.selfTest();
            puts(ok ? "MODULE_MANAGER_GUI_PASS" : "MODULE_MANAGER_GUI_FAIL");
            app.exit(ok ? 0 : 1);
        });
    }
    return app.exec();
}
