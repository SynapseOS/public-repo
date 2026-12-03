// main.cpp: Лаунчер DOS-профиля и отдельного терминала
// Автор: Елчинян Арен Артурович, 2026, архитектура AMD64 и ARM64, ABI Qt6 и POSIX
// Подсистема: графические приложения, первое и последнее изменение: 03.12.2026, доступ: общедоступный
#include "terminal.h"
#include <QApplication>
#include <QMainWindow>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QSettings>
#include <QProcess>
#include <QDir>
#include <QMessageBox>

// Открыть лаунчер либо конкретную программу в собственном DOS-терминале
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    app.setApplicationName("SynapseOS DOS");
    const QString config = qEnvironmentVariable("SYNDOS_CONFIG",
        QDir::homePath() + "/.config/synapse/dos.ini");
    QSettings settings(config, QSettings::IniFormat);
    QMainWindow window;
    window.setWindowTitle(QStringLiteral("DOS"));
    window.resize(620, 340);
    auto *page = new QWidget(&window);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(16);
    layout->setContentsMargins(24, 24, 24, 24);
    auto *title = new QLabel(QStringLiteral("Программы DOS"), page);
    title->setStyleSheet("font-size:24px;font-weight:600");
    layout->addWidget(title);
    auto *description = new QLabel(QStringLiteral(
        "Отдельный DOS-терминал, программы COM и EXE. Общие каталоги подключаются как диск D:"), page);
    description->setWordWrap(true);
    layout->addWidget(description);
    auto *root = new QLineEdit(settings.value("DOS/RootC",
        QDir::homePath() + "/.local/share/synapse/dos/default").toString(), page);
    layout->addWidget(new QLabel(QStringLiteral("Каталог диска C:"), page));
    layout->addWidget(root);
    auto *arguments = new QLineEdit(page);
    arguments->setPlaceholderText(QStringLiteral("Например: -nosound -warp 1 1"));
    layout->addWidget(new QLabel(QStringLiteral("Аргументы программы"), page));
    layout->addWidget(arguments);
    auto *browse = new QPushButton(QStringLiteral("Выбрать каталог"), page);
    layout->addWidget(browse);
    QObject::connect(browse, &QPushButton::clicked, page, [=]() {
        const QString path = QFileDialog::getExistingDirectory(page, QStringLiteral("Диск C:"), root->text());
        if (!path.isEmpty()) {
            root->setText(path);
        }
    });
    auto open = [&](const QString &program, const QStringList &args) {
        settings.sync();
        if (!settings.value("DOS/Enabled", true).toBool()) {
            QMessageBox::information(page, "DOS", QStringLiteral("Подсистема отключена в настройках"));
            return;
        }
        if (!QDir().mkpath(root->text())) {
            QMessageBox::warning(page, "DOS", QStringLiteral("Не удалось открыть каталог профиля"));
            return;
        }
        settings.setValue("DOS/RootC", root->text());
        settings.sync();
        auto *terminal = new DosTerminal(root->text(), program, args);
        terminal->show();
    };
    auto *terminal = new QPushButton(QStringLiteral("Открыть DOS-терминал"), page);
    layout->addWidget(terminal);
    QObject::connect(terminal, &QPushButton::clicked, page, [&]() { open({}, {}); });
    auto *launch = new QPushButton(QStringLiteral("Запустить программу"), page);
    layout->addWidget(launch);
    QObject::connect(launch, &QPushButton::clicked, page, [&]() {
        const QString file = QFileDialog::getOpenFileName(page, QStringLiteral("Программа DOS"),
            root->text(), "DOS (*.exe *.EXE *.com *.COM)");
        if (!file.isEmpty()) {
            open(file, QProcess::splitCommand(arguments->text()));
        }
    });
    auto *controls = new QPushButton(QStringLiteral("Настройки DOS"), page);
    layout->addWidget(controls);
    QObject::connect(controls, &QPushButton::clicked, page, []() {
        QProcess::startDetached("/bin/synapse-desktop", {"--subsystem=dos"});
    });
    layout->addStretch();
    window.setCentralWidget(page);
    window.show();
    const QStringList args = app.arguments();
    if (args.size() >= 3 && args[1] == "--program") {
        open(args[2], args.mid(3));
    } else if (args.contains("--terminal")) {
        open({}, {});
    }
    return app.exec();
}
