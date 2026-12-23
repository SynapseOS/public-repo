/*
    main.cpp: Меню программ и графические настройки SynapseOS
    Автор: Елчинян Арен Артурович, 2026
    Архитектура: x86_64, ABI: synapse-x86_64-v1

    Описание: Запуск установленных программ и изменение общих настроек системы
    Подсистема: рабочий стол
    Первое изменение: 25.10.2026
    Последнее изменение: 17.12.2026
    Доступ: общедоступный
*/

#include "../labwc/render-status.h"
#if __has_include(<synapse/display-inventory.h>)
#include <synapse/display-inventory.h>
#endif
#include <algorithm>
#include <ctime>
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QFontComboBox>
#include <QDateTimeEdit>
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListView>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QAbstractItemView>
#include <QTemporaryFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSocketNotifier>
#include <QMainWindow>
#include <QMessageBox>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QShowEvent>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStandardItemModel>
#include <QStorageInfo>
#include <QStyle>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QShortcut>
#include <QSlider>
#include <QPlainTextEdit>
#include <QSysInfo>
#include <QSettings>
#include <QSize>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTabWidget>
#include <QAbstractEventDispatcher>
#include <QElapsedTimer>
#include <QImageReader>
#include <QThreadPool>
#include <QTimer>
#include <utility>
#include <memory>
#include <QToolButton>
#include <cstring>
#include <fcntl.h>
#include <cerrno>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unistd.h>

#define SYS_SYN_GA_VGPU_SET_MAX_FPS 104100L
#define SYS_SYN_GA_VGPU_GET_MAX_FPS 104101L
#include <lumine/bthci.h>
#include <lumine/wifi.h>
#include <synapse/gpu.h>
#include <QVBoxLayout>
#include <QWidget>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <iterator>
#include <pwd.h>
#include <grp.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static bool runPrivileged(QWidget *parent, const QString &program, const QStringList &arguments,
                          const QByteArray &input, QString &output);

#include "subsystems.h"
#include "display-settings.h"

struct ApplicationEntry {
	const char *name;
	const char *category;
	const char *path;
	const char *argument;
	const char *icon;
};

static const ApplicationEntry applications[] = {
	{"Файлы", "Система", "/bin/synapse-files", nullptr, "/usr/share/weston/home.png"},
	{"Терминал", "Система", "/bin/weston-terminal", nullptr, "/usr/share/weston/terminal.png"},
	{"DOS", "Система", "/bin/dos-launcher", nullptr, "/usr/share/weston/terminal.png"},
	{"Настройки", "Система", "/bin/synapse-desktop", "--settings", "/usr/share/weston/settings-icon.png"},
	{"Магазин программ", "Система", "/bin/synapse-store", nullptr, "/usr/share/weston/synapse-logo.png"},
	{"Системный монитор", "Система", "/bin/synapse-desktop", "--monitor", "/usr/share/weston/utilities-system-monitor.png"},
	{"Midnight Commander", "Система", "/bin/weston-terminal", "--shell=/bin/mc", nullptr},
	{"Редактор nano", "Система", "/bin/weston-terminal", "--shell=/bin/nano", nullptr},
	{"Занятое место (ncdu)", "Система", "/bin/weston-terminal", "--shell=/bin/ncdu", nullptr},
	{"Python 3", "Система", "/bin/weston-terminal", "--shell=/bin/python3", nullptr},
	{"Lua", "Система", "/bin/weston-terminal", "--shell=/bin/lua", nullptr},
	{"SQLite", "Система", "/bin/weston-terminal", "--shell=/bin/sqlite3", nullptr},
	{"Оболочка Zsh", "Система", "/bin/weston-terminal", "--shell=/bin/zsh", nullptr},
	{"RimWorld", "Игры", "/bin/rimworld-profile", nullptr, "/usr/share/pixmaps/rimworld.png"},
	{"Mindustry", "Игры", "/bin/mindustry", nullptr, "/usr/share/weston/mindustry-icon.png"},
	{"VLC медиаплеер", "Мультимедиа", "/bin/vlc", nullptr, "/usr/share/icons/hicolor/48x48/apps/vlc.png"},
	{"Запись экрана", "Мультимедиа", "/bin/recorder-desktop", nullptr, "/usr/share/icons/hicolor/128x128/apps/synapse-recorder.png"},
	{"Камера", "Мультимедиа", "/bin/synapse-camera", nullptr, "/usr/share/icons/hicolor/128x128/apps/synapse-camera.png"},
	{"Диктофон", "Мультимедиа", "/bin/synapse-dictaphone", nullptr, "/usr/share/icons/hicolor/128x128/apps/synapse-dictaphone.png"},
};

// Прочитать поля приложения из одного файла Flatpak
static QHash<QString, QString> flatpakFields(const QString &path) {
	QHash<QString, QString> fields;
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return fields;
	}

	bool desktopEntry = false;
	while (!file.atEnd()) {
		QString line = QString::fromUtf8(file.readLine()).trimmed();
		if (line.startsWith(QLatin1Char('['))) {
			desktopEntry = line == QStringLiteral("[Desktop Entry]");
			continue;
		}

		if (desktopEntry) {
			const qsizetype separator = line.indexOf(QLatin1Char('='));
			if (separator > 0) {
				const QString key = line.left(separator);
				if (!fields.contains(key)) {
					fields.insert(key, line.mid(separator + 1));
				}
			}
		}
	}

	return fields;
}

// Найти каталоги, в которых Flatpak публикует программы
static QStringList flatpakExportPaths() {
	return {QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share/applications"),
	        QStringLiteral("/var/lib/flatpak/exports/share/applications")};
}

// Программа из обычного .desktop файла
struct DesktopAppEntry {
	QString title;
	QString group;
	QString iconName;
	QString program;
	QStringList arguments;
	bool operator==(const DesktopAppEntry &) const = default;
};

// Разобрать команду Exec, убрав коды подстановки полей
static QStringList desktopExecArguments(const QString &exec) {
	QStringList command = QProcess::splitCommand(exec);
	QStringList result;

	for (const QString &part : command) {
		if (part == QStringLiteral("%%")) {
			result.append(QStringLiteral("%"));
		} else if (!part.startsWith(QLatin1Char('%'))) {
			result.append(part);
		}
	}

	return result;
}

// Отнести XDG-категории .desktop файла к группе меню
static QString desktopGroup(const QString &categories) {
	const QStringList parts = categories.split(QLatin1Char(';'), Qt::SkipEmptyParts);

	if (parts.contains(QStringLiteral("X-Android"))) {
		return QStringLiteral("Android");
	}

	for (const QString &part : parts) {
		if (part == QStringLiteral("Game")) {
			return QStringLiteral("Игры");
		}
	}

	for (const QString &part : parts) {
		if (part.startsWith(QStringLiteral("Audio")) || part.startsWith(QStringLiteral("Video"))) {
			return QStringLiteral("Мультимедиа");
		}
	}

	for (const QString &part : parts) {
		if (part.startsWith(QStringLiteral("Office"))) {
			return QStringLiteral("Офис");
		}

		if (part.startsWith(QStringLiteral("Development"))) {
			return QStringLiteral("Разработка");
		}

		if (part.startsWith(QStringLiteral("Network"))) {
			return QStringLiteral("Сеть");
		}
	}

	return QStringLiteral("Система");
}

// Собрать программы из .desktop файлов стандартных каталогов приложений
static QList<DesktopAppEntry> scanDesktopEntries(const QSet<QString> &flatpakIds) {
	QList<DesktopAppEntry> entries;
	QSet<QString> seen;

	const QStringList directories =
	    QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);

	for (const QString &directory : directories) {
		const QDir dir(directory);
		const QFileInfoList files = dir.entryInfoList({QStringLiteral("*.desktop")}, QDir::Files,
		                                            QDir::Name);

		for (const QFileInfo &info : files) {
			const QHash<QString, QString> fields = flatpakFields(info.absoluteFilePath());
			if (flatpakIds.contains(fields.value(QStringLiteral("X-Flatpak")))) {
				continue;
			}
			if (fields.value(QStringLiteral("Type")) != QStringLiteral("Application") ||
			    fields.value(QStringLiteral("NoDisplay")) == QStringLiteral("true") ||
			    fields.value(QStringLiteral("Hidden")) == QStringLiteral("true") ||
			    fields.value(QStringLiteral("Terminal")) == QStringLiteral("true")) {
				continue;
			}

			const QString tryExec = fields.value(QStringLiteral("TryExec"));
			if (!tryExec.isEmpty() && !QFileInfo(tryExec).isExecutable()) {
				continue;
			}

			const QStringList command = desktopExecArguments(fields.value(QStringLiteral("Exec")));
			if (command.isEmpty()) {
				continue;
			}

			QString program = command.first();
			if (!program.contains(QLatin1Char('/'))) {
				program = QStandardPaths::findExecutable(program);
				if (program.isEmpty()) {
					continue;
				}
			}

			if (!QFileInfo(program).isExecutable()) {
				continue;
			}

			const QStringList arguments = command.mid(1);
			bool covered = false;
			for (const ApplicationEntry &builtin : applications) {
				const QString builtinArgument = builtin.argument == nullptr ?
				    QString() : QString::fromUtf8(builtin.argument);
				if (program == QLatin1String(builtin.path) &&
				    (builtin.argument == nullptr ? arguments.isEmpty() :
				     arguments == QStringList{builtinArgument})) {
					covered = true;
					break;
				}
			}

			if (covered) {
				continue;
			}

			QString key = program + QLatin1Char(' ') + arguments.join(QLatin1Char(' '));
			if (seen.contains(key)) {
				continue;
			}

			seen.insert(key);
			DesktopAppEntry entry;
			entry.title = fields.value(QStringLiteral("Name"),
			                            info.completeBaseName());
			entry.group = desktopGroup(fields.value(QStringLiteral("Categories")));
			entry.iconName = fields.value(QStringLiteral("Icon"));
			entry.program = program;
			entry.arguments = arguments;
			entries.append(entry);
		}
	}

	return entries;
}

// Найти каталоги значков приложений один раз за обновление списка
static QStringList menuIconDirectories(bool flatpak, QStringList roots = {}) {
	if (roots.isEmpty() && flatpak) {
		roots = {QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share"),
		         QStringLiteral("/var/lib/flatpak/exports/share")};
	} else if (roots.isEmpty()) {
		roots = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
	}
	QStringList directories;
	for (const QString &root : roots) {
		const auto theme = root + QStringLiteral("/icons/hicolor/");
		if (QDir(theme).exists()) {
			for (const char *size : {"64x64", "48x48", "32x32", "128x128", "256x256", "scalable", "16x16"}) {
				const QString path = theme + QLatin1String(size) + QStringLiteral("/apps/");
				if (QDir(path).exists()) {
					directories.append(path);
				}
			}
		}
		if (!flatpak) {
			directories.append(root + QStringLiteral("/pixmaps/"));
		}
	}
	return directories;
}

// Разрешить имя значка без обращения к глобальному кэшу QIcon из другого потока
static QString menuIconPath(const QString &name, const QStringList &directories) {
	if (name.isEmpty() || name.contains(QLatin1Char('/'))) {
		return name;
	}

	for (const QString &dir : directories) {
		for (const char *suffix : {".png", ".svg", ".xpm"}) {
			const auto path = dir + name + QLatin1String(suffix);
			if (QFileInfo(path).isFile()) {
				return path;
			}
		}
	}
	return {};
}

// Декодировать только уменьшенные копии значков, QPixmap создаёт поток окна
static QImage readMenuIcon(const QString &path) {
	if (path.isEmpty() || !QFileInfo(path).isFile()) {
		return {};
	}
	QImageReader reader(path);
	const auto size = reader.size();
	if (!size.isValid() || size.width() > 4096 || size.height() > 4096) {
		return {};
	}
	if (size.width() > 56 || size.height() > 56) {
		reader.setScaledSize(size.scaled(56, 56, Qt::KeepAspectRatio));
	}
	return reader.read();
}

// Прочитать настройку через службу для пользователя или напрямую для root
static QString readSetting(const QString &key) {
	QString fallback;
	if (key == QStringLiteral("System.Language")) {
		fallback = QStringLiteral("ru");
	} else if (key == QStringLiteral("System.Timezone")) {
		fallback = QStringLiteral("Europe/Moscow");
	} else if (key == QStringLiteral("Boot.DefaultShell")) {
		fallback = QStringLiteral("/bin/sh");
	} else if (key == QStringLiteral("Network.Mode")) {
		fallback = QStringLiteral("DHCP");
	} else if (key == QStringLiteral("DNS.1")) {
		fallback = QStringLiteral("77.88.8.8");
	} else if (key == QStringLiteral("Display.Resolution")) {
		fallback = QStringLiteral("auto");
	}

	QString path = key;
	path.replace(QLatin1Char('.'), QLatin1Char('/'));
	if (geteuid() != 0) {
		QProcess command;
		command.start(QStringLiteral("/bin/synapse-store-control"), {QStringLiteral("--get-setting"), key});
		if (!command.waitForStarted(5000)) {
			return fallback;
		}
		command.closeWriteChannel();
		if (command.waitForFinished(5000) && command.exitCode() == 0) {
			const QString value = QString::fromUtf8(command.readAllStandardOutput()).trimmed();
			return value.isEmpty() ? fallback : value;
		}
		return fallback;
	}
	QSettings settings(QStringLiteral("/etc/settings.ini"), QSettings::IniFormat);
	return settings.value(path, fallback).toString().trimmed();
}

// Выбор действует на новые приложения, запущенные из меню текущего пользователя.
static QString intelVulkanManifest() {
    for (const auto &path : {QStringLiteral("/usr/share/vulkan/icd.d/intel_icd.x86_64.json"),
                            QStringLiteral("/usr/share/vulkan/icd.d/intel_icd.json")}) {
        if (QFileInfo(path).isReadable()) return path;
    }
    return {};
}

static bool intelVulkanAvailable() {
    const QString manifest = intelVulkanManifest();
    if (manifest.isEmpty()) return false;
    QProcess probe;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove(QStringLiteral("VK_ADD_DRIVER_FILES"));
    environment.remove(QStringLiteral("VK_ICD_FILENAMES"));
    environment.insert(QStringLiteral("VK_DRIVER_FILES"), manifest);
    probe.setProcessEnvironment(environment);
    probe.start(QStringLiteral("/bin/rimworld-vulkan-device"), {QStringLiteral("--submit")});
    if (!probe.waitForFinished(4000)) {
        if (probe.state() != QProcess::NotRunning) {
            probe.kill();
            probe.waitForFinished(1000);
        }
        return false;
    }
    return probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0 &&
        probe.readAllStandardOutput().contains("INTEL_VULKAN_TRANSFER_PASS");
}

static QSettings renderSettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("SynapseOS"), QStringLiteral("graphics"));
}

// Проверить, что PID относится к доступному композитору текущего сеанса
static bool isSessionCompositor(int pid) {
	if (pid <= 1 || kill(pid, 0) != 0) {
		return false;
	}

	const QString executable = QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget();
	return executable == QStringLiteral("/usr/libexec/labwc/labwc");
}

// Найти композитор текущего сеанса, если переменная окружения не передана
static int sessionCompositorPid() {
	bool valid = false;
	const int configured = qgetenv("LABWC_PID").toInt(&valid);
	if (valid && isSessionCompositor(configured)) {
		return configured;
	}

	const QDir proc(QStringLiteral("/proc"));
	for (const QString &entry : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		const int candidate = entry.toInt(&valid);
		if (valid && isSessionCompositor(candidate)) {
			return candidate;
		}
	}

	return -1;
}

// Завершить композитор, чтобы менеджер вернул экран входа
static bool endDesktopSession() {
	const int pid = sessionCompositorPid();
	if (pid < 0 || kill(pid, SIGTERM) != 0) {
		return false;
	}

	for (int attempt = 0; attempt < 10; attempt++) {
		if (!isSessionCompositor(pid)) {
			return true;
		}

		usleep(100000);
	}

	// Менеджер очистит старый сеанс, если Labwc не ответил на SIGTERM
	return isSessionCompositor(pid) && kill(pid, SIGKILL) == 0;
}

static bool numberedUsbWifi(const QByteArray &path) {
    return path.size() == 14 && path.startsWith("/dev/wifi-usb") &&
        path.back() >= '1' && path.back() <= '7';
}

struct PrivilegedCommand {
	QString program;
	QStringList arguments;
	QByteArray input;
};

// Подготовить одну операцию root-службы без shell и без сохранения пароля в файлы
static bool preparePrivileged(QWidget *, const QString &program, const QStringList &arguments,
                              const QByteArray &input, PrivilegedCommand &command) {
	// Утилита сама проверяет запрос и атомарно сохраняет профиль при принятии команды
	if (program == QStringLiteral("/bin/wifi") && arguments.size() == 2 &&
	    arguments[0] == QStringLiteral("--connect-stdin") &&
	    (arguments[1] == QStringLiteral("usb") || arguments[1] == QStringLiteral("onboard") ||
	     arguments[1] == QStringLiteral("auto") ||
             numberedUsbWifi(QByteArray("/dev/wifi-") + arguments[1].toLatin1())) && input.size() == sizeof(syn_wifi_connect)) {
		command = {program, arguments, input};
		if (geteuid() != 0) {
			command.arguments.prepend(program);
			command.arguments.prepend(QStringLiteral("--"));
			command.arguments.prepend(QStringLiteral("-n"));
			command.program = QStringLiteral("/bin/sudo");
		}
		return true;
	}
	if (program == QStringLiteral("/bin/clock-settime") && arguments.size() == 1) {
		command.program = QStringLiteral("/bin/synapse-store-control");
		command.arguments = {QStringLiteral("--set-time"), arguments[0]};
	} else if (program == QStringLiteral("/bin/ntpdate") && arguments.isEmpty()) {
		command.program = QStringLiteral("/bin/synapse-store-control");
		command.arguments = {QStringLiteral("--sync-time")};
	} else if (program == QStringLiteral("/bin/setup") && arguments == QStringList{QStringLiteral("auto")}) {
		command.program = QStringLiteral("/bin/synapse-store-control");
		command.arguments = {QStringLiteral("--setup"), QStringLiteral("auto")};
	} else {
		command.program.clear();
	}
	if (geteuid() == 0) {
		if (command.program.isEmpty()) {
			command = {program, arguments, input};
		} else {
			command.input = input;
		}
		return true;
	}
	if (command.program.isEmpty()) {
		if (program == QStringLiteral("/bin/settings") && arguments.size() == 3) {
			command.arguments = {QStringLiteral("--setting"), arguments[1] + QStringLiteral("=") + arguments[2]};
		} else if (program == QStringLiteral("/bin/tee") && arguments.size() == 1 &&
		           arguments[0] == QStringLiteral("/proc/power-profile")) {
			command.arguments = {QStringLiteral("--power-profile"), QString::fromUtf8(input).trimmed()};
		} else if (program == QStringLiteral("/bin/setup")) {
			command.arguments = {QStringLiteral("--setup")};
			command.arguments.append(arguments);
		} else if (program == QStringLiteral("/bin/useradd") && arguments.size() == 4) {
			command.arguments = {QStringLiteral("--useradd"), arguments[3], arguments[2]};
		} else if (program == QStringLiteral("/bin/usermod") && arguments.size() == 3) {
			command.arguments = {QStringLiteral("--usermod-shell"), arguments[2], arguments[1]};
		} else if (program == QStringLiteral("/bin/passwd") && arguments.size() == 2) {
			command.arguments = {QStringLiteral("--passwd"), arguments[1]};
		} else {
			return false;
		}
	}
	command.arguments.prepend(QStringLiteral("/bin/synapse-store-control"));
	command.arguments.prepend(QStringLiteral("--"));
	command.arguments.prepend(QStringLiteral("-n"));
	command.program = QStringLiteral("/bin/sudo");
	command.input = input;
	return true;
}

// Выполнить ограниченную привилегированную операцию с выводом ошибки
static bool runPrivileged(QWidget *parent, const QString &program, const QStringList &arguments,
                          const QByteArray &input, QString &output) {
	PrivilegedCommand prepared;
	if (!preparePrivileged(parent, program, arguments, input, prepared)) {
		return false;
	}
	QProcess command;
	command.setProcessChannelMode(QProcess::MergedChannels);
	command.start(prepared.program, prepared.arguments);
	if (!command.waitForStarted(5000)) {
		output = command.errorString();
		return false;
	}
	if (!prepared.input.isEmpty()) {
		command.write(prepared.input);
	}
	command.closeWriteChannel();
	prepared.input.fill(0);
	if (!command.waitForFinished(120000)) {
		command.kill();
		command.waitForFinished(1000);
		output = QStringLiteral("Превышено время ожидания операции");
		return false;
	}
	output = QString::fromUtf8(command.readAllStandardOutput()).trimmed();
	return command.exitStatus() == QProcess::NormalExit && command.exitCode() == 0;
}

// Сохранить настройку через тот же обработчик, что использует консоль
static bool writeSetting(QWidget *parent, const QString &key, const QString &value) {
	QString output;
	if (!runPrivileged(parent, QStringLiteral("/bin/settings"), {QStringLiteral("--set"), key, value}, {}, output)) {
		if (output.isEmpty()) {
			output = QStringLiteral("Не удалось сохранить настройку или подтвердить доступ");
		}
		QMessageBox::warning(parent, QStringLiteral("Настройки SynapseOS"), output);
		return false;
	}
	return true;
}

struct DesktopThemeSpec {
	const char *name;
	const char *label;
	const char *background;
	const char *base;
	const char *surface;
	const char *foreground;
	const char *accent;
	bool light;
};

static const DesktopThemeSpec desktopThemes[] = {
	{"synapse-classic", "Светлая SynapseOS", "#f8f7ef", "#ffffff", "#f4f6f7", "#30363a", "#006699", true},
	{"Synapse-Midnight", "Тёмная SynapseOS", "#10161e", "#151e28", "#223142", "#edf4fb", "#4c9aff", false},
	{"Synapse-Graphite", "Графит", "#202124", "#292a2d", "#3c4043", "#f1f3f4", "#a8c7fa", false},
	{"Synapse-Ocean", "Океан", "#102a34", "#153642", "#1e4b5a", "#ecfeff", "#38bdf8", false},
	{"Synapse-Light", "Светлая", "#f3f5f8", "#ffffff", "#e1e7ef", "#172033", "#2563eb", true},
	{"Synapse-Dracula", "Ночная", "#282a36", "#1e1f29", "#44475a", "#f8f8f2", "#bd93f9", false},
	{"Numix-Clone", "Тёмно-серая", "#303238", "#26282d", "#41434a", "#f3f4f5", "#d65d3a", false},
	{"Arc-Clone", "Серо-голубая", "#e7e9ed", "#ffffff", "#d9e0e7", "#202a34", "#4388c5", true},
	{"Penumbra", "Сине-серая", "#243842", "#1b2e37", "#304b57", "#f3f4f5", "#769fb4", false},
	{"SynapseOS-Dark", "Тёмная", "#1b2027", "#141920", "#29333d", "#f3f4f5", "#4388c5", false},
};

static const DesktopThemeSpec &desktopThemeSpec(const QString &name) {
	for (const auto &theme : desktopThemes) {
		if (name == QLatin1String(theme.name)) {
			return theme;
		}
	}
	return desktopThemes[0];
}

// Применить единую палитру и читаемые размеры элементов Qt
static void applyDesktopPalette(const QString &theme) {
	const auto &spec = desktopThemeSpec(theme);
	const QSettings preferences(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
	auto color = [&preferences](const QString &name, const char *fallback) {
		const QString value = preferences.value(QStringLiteral("appearance/") + name,
		    QString::fromLatin1(fallback)).toString();
		return QColor(value).isValid() ? QColor(value).name() : QString::fromLatin1(fallback);
	};
	const QString background = color(QStringLiteral("background"), spec.background);
	const QString base = color(QStringLiteral("base"), spec.base);
	const QString surface = color(QStringLiteral("surface"), spec.surface);
	const QString foreground = color(QStringLiteral("foreground"), spec.foreground);
	const QString accent = color(QStringLiteral("accent"), spec.accent);
	QPalette palette;
	palette.setColor(QPalette::Window, QColor(background));
	palette.setColor(QPalette::WindowText, QColor(foreground));
	palette.setColor(QPalette::Base, QColor(base));
	palette.setColor(QPalette::AlternateBase, QColor(surface));
	palette.setColor(QPalette::Text, QColor(foreground));
	palette.setColor(QPalette::Button, QColor(surface));
	palette.setColor(QPalette::ButtonText, QColor(foreground));
	palette.setColor(QPalette::Highlight, QColor(accent));
	palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
	const QColor disabled(spec.light ? QStringLiteral("#596872") : QStringLiteral("#9aa8b4"));
	palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
	palette.setColor(QPalette::Disabled, QPalette::Text, disabled);
	palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
	palette.setColor(QPalette::PlaceholderText, QColor(spec.light ? QStringLiteral("#63717d") :
	                                                  QStringLiteral("#aab4be")));
	QApplication::setPalette(palette);
	QFont font = QApplication::font();
	font.setFamily(preferences.value(QStringLiteral("appearance/font-family"),
	    QStringLiteral("DejaVu Sans Mono")).toString());
	font.setPointSize(preferences.value(QStringLiteral("appearance/font-size"), 10).toInt());
	QApplication::setFont(font);

	const QString radius = QStringLiteral("0");
	const QString padding = preferences.value(QStringLiteral("appearance/padding"), 6).toString();
	QString style = QStringLiteral(
	    "QMainWindow, QDialog { background-color: %1; color: %4; }"
	    "QLineEdit, QListWidget, QComboBox, QSpinBox, QDoubleSpinBox, QDateTimeEdit, QPlainTextEdit, QTableWidget, QTreeView {"
	    " background-color: %2; color: %4; border: 1px solid %3; border-radius: %6px; padding: %7px 7px;"
	    " min-height: 24px; selection-background-color: %5; selection-color: white; }"
	    "QLineEdit:hover, QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover { border-color: %5; }"
	    "QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus { border: 1px solid %5; }"
	    "QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled {"
	    " background-color: %1; color: #7f8b98; }"
	    "QListWidget::item { border: 1px solid transparent; border-radius: %6px; padding: 5px 7px; }"
	    "QListWidget::item:hover { background-color: %3; }"
	    "QListWidget::item:selected, QTableWidget::item:selected { background-color: %5; color: white; }"
	    "QPushButton, QToolButton { background-color: %2; color: %4; border: 1px solid %3;"
	    " border-radius: %6px; padding: 4px 12px; min-height: 24px; }"
	    "QPushButton:hover, QToolButton:hover { border-color: %5; background-color: %2; color: %4; }"
	    "QPushButton:pressed, QToolButton:pressed { background-color: %5; color: white; }"
	    "QPushButton:focus, QToolButton:focus { border-color: %5; }"
	    "QPushButton:disabled, QToolButton:disabled { color: #7f8b98; background-color: %1; }"
	    "QTabWidget::pane { border: 0; }"
	    "QTabBar::tab { background-color: %1; color: %4; padding: 8px 14px; border: 0; }"
	    "QTabBar::tab:selected { background-color: %5; color: white; }"
	    "QGroupBox { border: 1px solid %3; border-radius: %6px; margin-top: 14px; padding: 14px 10px 10px 10px; }"
	    "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; font-weight: bold; }"
	    "QLabel#settingsHeading { font-size: 13px; font-weight: 700; padding: 8px 0 0 2px; }"
	    "QFrame#settingsCard { background-color: %2; border: 1px solid %3; border-radius: %6px; }"
	    "QHeaderView::section { background-color: %3; color: %4; border: 0; padding: 8px; }"
	    "QProgressBar { background-color: %2; border: 1px solid %3; border-radius: %6px; text-align: center; }"
	    "QProgressBar::chunk { background-color: %5; border-radius: %6px; }"
	    "QScrollBar:vertical { background: %1; width: 12px; margin: 0; }"
	    "QScrollBar::handle:vertical { background: %3; min-height: 28px; border-radius: %6px; }"
	    "QScrollBar::handle:vertical:hover { background: %5; }"
	    "QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }"
	    "QWidget#settingsSidebar { background-color: %2; border-right: 1px solid %3; }"
	    "QListWidget#settingsSections { background-color: %2; border: 0; border-radius: 0; padding: 0; }"
	    "QListWidget#settingsSections::item { border-radius: %6px; padding: 7px 9px; }"
	    "QListWidget#settingsSections::item:selected { background-color: %5; color: white; }"
	    "QTabWidget#settingsPages, QScrollArea { border: 0; background-color: %1; }"
	    "QWidget#menuHeader, QWidget#menuFooter { background-color: %2; }"
	    "QWidget#menuHeader { border-bottom: 1px solid %3; }"
	    "QWidget#menuFooter { border-top: 1px solid %3; }"
	    "QLabel#menuTitle { font-size: 22px; font-weight: 600; }"
	    "QLabel#menuSubtitle, QLabel#menuCount { color: %4; }"
	    "QListWidget#menuCategories { background-color: %2; border: 1px solid %3; border-radius: %6px; padding: 6px; }"
	    "QListWidget#menuCategories::item { padding: 7px 9px; }"
	    "QListWidget#menuApplications { background-color: %1; border: 0; padding: 0; }"
	    "QListWidget#menuApplications::item { padding: 6px 10px; border-radius: %6px; }"
	    "QListWidget#menuApplications::item:selected { background-color: %5; color: white; }"
	    "QWidget#notificationPopup { background-color: %2; border: 1px solid %3; border-left: 3px solid %5; border-radius: 0; }"
	    "QLabel#notificationSource { color: %4; font-size: 10px; }"
	    "QToolButton#notificationDismiss { border: 0; background: transparent; border-radius: 0; }"
	    "QToolButton#notificationDismiss:hover { background-color: %3; }"
	    "QToolTip { background-color: %2; color: %4; border: 1px solid %5; padding: 5px; }"
	    ).arg(background, base, surface, foreground, accent, radius, padding);
	if (theme == QStringLiteral("synapse-classic")) {
		style += QStringLiteral(
		    "QWidget#settingsSidebar, QListWidget#settingsSections { background-color: #f4f6f7; }"
		    "QListWidget#settingsSections::item:selected, QListWidget#menuCategories::item:selected {"
		    " background-color: #dfe8ee; color: #006699; border-left: 3px solid #006699; }"
		    "QListWidget#menuApplications::item:selected { background-color: #dfe8ee; color: #006699; }"
		    "QTabWidget#settingsPages, QScrollArea { background-color: #ffffff; }");
	}
	qApp->setStyleSheet(style);
}

// Прочитать тему из настройки Labwc до показа меню
static QString desktopTheme() {
	QString path = QDir::homePath() + QStringLiteral("/.config/labwc/rc.xml");
	if (!QFileInfo::exists(path)) {
		path = QStringLiteral("/etc/xdg/labwc/rc.xml");
	}

	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return QStringLiteral("Numix-Clone");
	}

	const QString config = QString::fromUtf8(file.readAll());
	const qsizetype theme = config.indexOf(QStringLiteral("<theme>"));
	const qsizetype start = config.indexOf(QStringLiteral("<name>"), theme);
	const qsizetype end = config.indexOf(QStringLiteral("</name>"), start);
	if (theme < 0 || start < 0 || end < 0) {
		return QStringLiteral("Numix-Clone");
	}

	return config.mid(start + 6, end - start - 6).trimmed();
}

// Панель и настройки не зависят от обхода тем диска при первом показе.
static QIcon shellIcon(QStyle::StandardPixmap id) {
	QPixmap image(48, 48);
	image.fill(Qt::transparent);
	QPainter p(&image);
	p.scale(2, 2);
	p.setRenderHint(QPainter::Antialiasing);
	const auto ink = QApplication::palette().color(QPalette::Window).lightness() < 128
	    ? QColor(120, 194, 255) : QColor(25, 95, 169);
	p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	switch (id) {
	case QStyle::SP_ComputerIcon:
		p.drawRoundedRect(2, 4, 20, 13, 2, 2);
		p.drawLine(12, 17, 12, 21);
		p.drawLine(8, 21, 16, 21);
		break;
	case QStyle::SP_FileDialogDetailedView:
		for (int y : {5, 12, 19}) {
			p.drawRoundedRect(3, y - 2, 18, 4, 1, 1);
			p.drawPoint(6, y);
		}
		break;
	case QStyle::SP_DriveNetIcon:
		for (int r : {6, 11, 16}) p.drawArc(12 - r, 20 - r, 2*r, 2*r, 45*16, 90*16);
		p.drawEllipse(11, 19, 2, 2);
		break;
	case QStyle::SP_MediaVolume:
		p.drawPolygon(QPolygon({{3, 9}, {7, 9}, {12, 5}, {12, 19}, {7, 15}, {3, 15}}));
		for (int r : {5, 9}) p.drawArc(11 - r, 12 - r, 2*r, 2*r, -40*16, 80*16);
		break;
	case QStyle::SP_DesktopIcon:
		p.drawRoundedRect(2, 4, 20, 16, 2, 2);
		p.drawEllipse(6, 7, 3, 3);
		p.drawPolyline(QPolygon({{3, 18}, {9, 13}, {12, 16}, {17, 10}, {22, 16}}));
		break;
	case QStyle::SP_DirHomeIcon:
		p.drawEllipse(8, 3, 8, 8);
		p.drawArc(4, 14, 16, 12, 0, 180*16);
		break;
	case QStyle::SP_MessageBoxInformation:
		p.drawEllipse(3, 3, 18, 18);
		p.drawPoint(12, 8);
		p.drawLine(12, 11, 12, 16);
		break;
	case QStyle::SP_LineEditClearButton:
		p.drawLine(6, 6, 18, 18);
		p.drawLine(6, 18, 18, 6);
		break;
	case QStyle::SP_DialogCloseButton:
		p.drawPolyline(QPolygon({{11, 4}, {4, 4}, {4, 20}, {11, 20}}));
		p.drawLine(10, 12, 21, 12);
		p.drawPolyline(QPolygon({{17, 8}, {21, 12}, {17, 16}}));
		break;
	case QStyle::SP_MediaPlay:
		p.drawPolygon(QPolygon({{6, 4}, {20, 12}, {6, 20}}));
		break;
	case QStyle::SP_FileIcon:
		p.drawPolygon(QPolygon({{5, 3}, {14, 3}, {19, 8}, {19, 21}, {5, 21}}));
		p.drawLine(9, 12, 15, 12);
		p.drawLine(9, 16, 13, 16);
		break;
	default:
		for (int x : {3, 14})
			for (int y : {3, 14}) p.drawRoundedRect(x, y, 7, 7, 1, 1);
	}
	p.end();
	return QIcon(image);
}

class MenuWindow final : public QMainWindow {
	QPointer<QMainWindow> settingsWindow;
	void openSettings();

public:
	// Показать системное меню с разделами, поиском и быстрыми действиями
	MenuWindow() {
		setWindowTitle(QStringLiteral("Программы SynapseOS"));
		setWindowIcon(shellIcon(QStyle::SP_ComputerIcon));
		setObjectName(QStringLiteral("applicationMenu"));
		resize(660, 570);
		setMinimumSize(520, 440);

		QWidget *content = new QWidget(this);
		content->setObjectName(QStringLiteral("menuRoot"));
		QVBoxLayout *layout = new QVBoxLayout(content);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(0);

		QWidget *body = new QWidget(content);
		body->setObjectName(QStringLiteral("menuBody"));
		QVBoxLayout *bodyLayout = new QVBoxLayout(body);
		bodyLayout->setContentsMargins(10, 10, 10, 10);
		bodyLayout->setSpacing(10);
		search = new QLineEdit(body);
		search->setObjectName(QStringLiteral("menuSearch"));
		search->setPlaceholderText(QStringLiteral("Поиск по названию или команде   Ctrl+F"));
		auto *clear = search->addAction(shellIcon(QStyle::SP_LineEditClearButton), QLineEdit::TrailingPosition);
		clear->setText(QStringLiteral("Очистить поиск"));
		clear->setVisible(false);
		connect(clear, &QAction::triggered, search, &QLineEdit::clear);
		connect(search, &QLineEdit::textChanged, clear, [clear](const QString &text) {
			clear->setVisible(!text.isEmpty());
		});
		search->setMinimumHeight(38);
		auto *toolbar = new QHBoxLayout;
		toolbar->addWidget(search, 1);
		pin = new QPushButton(body);
		pin->setMinimumHeight(38);
		pin->setMinimumWidth(158);
		pin->setToolTip(QStringLiteral("Добавить или убрать из избранного (Ctrl+D)"));
		toolbar->addWidget(pin);
		bodyLayout->addLayout(toolbar);

		QHBoxLayout *browser = new QHBoxLayout();
		browser->setSpacing(10);
		category = new QListWidget(body);
		category->setObjectName(QStringLiteral("menuCategories"));
		category->setFixedWidth(200);
		category->setSpacing(2);
		category->setIconSize(QSize(22, 22));
		category->setUniformItemSizes(true);
		category->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		category->addItems({QStringLiteral("Все программы"), QStringLiteral("Система"),
		                    QStringLiteral("Офис"), QStringLiteral("Мультимедиа"), QStringLiteral("Игры"),
		                    QStringLiteral("Разработка"), QStringLiteral("Сеть"), QStringLiteral("Flatpak"),
		                    QStringLiteral("Android")});
		const QStyle::StandardPixmap fallbackIcons[] = {QStyle::SP_ComputerIcon, QStyle::SP_ComputerIcon,
		    QStyle::SP_FileDialogDetailedView, QStyle::SP_MediaPlay, QStyle::SP_ComputerIcon,
		    QStyle::SP_FileDialogNewFolder, QStyle::SP_DirIcon, QStyle::SP_DirIcon, QStyle::SP_DesktopIcon};
		for (int index = 0; index < category->count(); ++index) {
			QListWidgetItem *item = category->item(index);
			item->setIcon(shellIcon(fallbackIcons[index]));
			item->setSizeHint(QSize(0, 38));
		}
		favoritesTab = new QListWidgetItem(QStringLiteral("★  Избранное"));
		favoritesTab->setSizeHint(QSize(0, 38));
		category->insertItem(1, favoritesTab);
		category->setCurrentRow(0);
		browser->addWidget(category);

		list = new QListWidget(body);
		list->setObjectName(QStringLiteral("menuApplications"));
		list->setViewMode(QListView::ListMode);
		list->setIconSize(QSize(28, 28));
		list->setResizeMode(QListView::Adjust);
		list->setMovement(QListView::Static);
		list->setWordWrap(false);
		list->setSpacing(0);
		list->setUniformItemSizes(true);
		list->setAlternatingRowColors(false);
		list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		browser->addWidget(list, 1);
		empty = new QLabel(body);
		empty->setAlignment(Qt::AlignCenter);
		empty->setWordWrap(true);
		browser->addWidget(empty, 1);
		bodyLayout->addLayout(browser, 1);
		layout->addWidget(body, 1);

		QWidget *footer = new QWidget(content);
		footer->setObjectName(QStringLiteral("menuFooter"));
		QHBoxLayout *actions = new QHBoxLayout(footer);
		actions->setContentsMargins(18, 10, 18, 10);
		count = new QLabel(footer);
		count->setObjectName(QStringLiteral("menuCount"));
		QPushButton *settings = new QPushButton(QStringLiteral("Настройки"), footer);
		settings->setIcon(shellIcon(QStyle::SP_FileDialogDetailedView));
		// Завершение сеанса одинаково в обоих режимах входа.
		auto *logout = new QPushButton(QStringLiteral("Завершить сеанс"), footer);
		logout->setIcon(shellIcon(QStyle::SP_DialogCloseButton));
		actions->addWidget(count);
		actions->addStretch();
		actions->addWidget(settings);
		actions->addWidget(logout);
		layout->addWidget(footer);
		setCentralWidget(content);

		connect(search, &QLineEdit::textChanged, this, [this]() { filterMenu(); });
		connect(category, &QListWidget::currentRowChanged, this, [this]() { filterMenu(); });
		connect(list, &QListWidget::currentItemChanged, this, [this]() { updatePin(); });
		connect(pin, &QPushButton::clicked, this, &MenuWindow::toggleFavorite);
		auto shortcut = [this](const QKeySequence &keys, auto action) {
			connect(new QShortcut(keys, this), &QShortcut::activated, this, action);
		};
		shortcut(QKeySequence::Find, [this] { search->setFocus(); search->selectAll(); });
		shortcut(QKeySequence("Ctrl+D"), [this] { toggleFavorite(); });
		shortcut(QKeySequence(Qt::Key_Escape), [this] {
			if (!search->text().isEmpty()) {
				search->clear();
				search->setFocus();
			} else {
				hide();
			}
		});
		auto *down = new QShortcut(QKeySequence(Qt::Key_Down), search);
		down->setContext(Qt::WidgetShortcut);
		connect(down, &QShortcut::activated, this, [this] {
			if (list->currentItem()) {
				list->setFocus();
			}
		});
		connect(search, &QLineEdit::returnPressed, this, [this]() {
			if (!search->text().trimmed().isEmpty() && list->currentItem()) {
				launch(list->currentItem());
			}
		});
		connect(list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
			launch(item);
		});
		connect(settings, &QPushButton::clicked, this, &MenuWindow::openSettings);
		connect(logout, &QPushButton::clicked, this, [this]() {
			if (!endDesktopSession()) {
				QMessageBox::warning(this, QStringLiteral("Сеанс SynapseOS"),
				                     QStringLiteral("Не удалось вернуться к экрану входа"));
			}
		});
		// В очередь попадает только одна проверка, даже при повторном открытии
		worker.setMaxThreadCount(1);
		connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { worker.waitForDone(); });
		search->installEventFilter(this);
		connect(&heartbeat, &QTimer::timeout, this, [this] {
			maxGap = std::max(maxGap, tick.restart());
			if (shown.elapsed() >= 3000 || !isVisible()) {
				heartbeat.stop();
				std::fprintf(stderr, "menu: tick_ms=25 max_gap_ms=%lld\n", static_cast<long long>(maxGap));
			}
		});
		filterMenu();
		search->setFocus();
	}

	// Подготовить скрытое окно один раз, не создавая поверхности Wayland
	void prepare() {
		ensurePolished();
		prepared = true;
		refresh();
	}

	// Проверить готовность каталога и значков в гостевой системе
	bool ready() const {
		return populated && !refreshing && list->count() > 0;
	}

	// Проверить ввод до обработки очереди с результатами фонового чтения
	void startSearchTest() {
		search->insert(QStringLiteral("syn"));
	}

	// Убедиться, что публикация сохранила запрос и фильтр, затем вернуть весь список
	bool finishSearchTest() {
		if (!ready() || search->text() != QStringLiteral("syn")) {
			return false;
		}
		for (int i = 0; i < list->count(); ++i) {
			const auto *item = list->item(i);
			if (item->isHidden() == item->data(Terms).toString().contains(search->text())) {
				return false;
			}
		}

		search->clear();
		return list->currentItem() == list->item(0) && !list->item(0)->isHidden();
	}

	// Не допустить отправку событий в уже уничтоженное окно
	~MenuWindow() override {
		worker.waitForDone();
	}

protected:
	// Записать время обработки первого ввода без текста запроса
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (watched == search && event->type() == QEvent::KeyPress && firstInput && isVisible()) {
			firstInput = false;
			const auto elapsed = shown.elapsed();
			QElapsedTimer input;
			input.start();
			QTimer::singleShot(0, this, [elapsed, input] {
				std::fprintf(stderr, "menu: first_input_ms=%lld dispatch_ms=%lld\n",
				             static_cast<long long>(elapsed), static_cast<long long>(input.elapsed()));
			});
		}
		return QMainWindow::eventFilter(watched, event);
	}

	// Пока идёт проверка новых пакетов, прежний список остаётся доступен
	void showEvent(QShowEvent *event) override {
		QMainWindow::showEvent(event);
		search->setFocus();
		search->selectAll();
		firstInput = true;
		shown.start();
		tick.start();
		maxGap = 0;
		heartbeat.start(25);
		// Только первый показ может использовать недавно подготовленный каталог
		if (!prepared || !snapshot.isValid() || snapshot.elapsed() >= 10000) {
			refresh();
		}
		prepared = false;
	}

private:
	struct FlatpakEntry {
		QString id;
		QString title;
		QString path;
		QString iconName;
		bool userInstall;
		bool operator==(const FlatpakEntry &) const = default;
	};

	struct ExportStamp {
		bool exists = false;
		dev_t device = 0;
		ino_t inode = 0;
		timespec modified = {};
		timespec changed = {};
	};

	QLineEdit *search = nullptr;
	QListWidget *category = nullptr;
	QListWidget *list = nullptr;
	QLabel *count = nullptr;
	struct Catalog {
		QList<int> builtins;
		QList<DesktopAppEntry> desktopEntries;
		QList<FlatpakEntry> flatpakEntries;
		std::array<ExportStamp, 2> exportStamps = {};
		bool exportsReady = false;
	};

	Catalog catalog;
	QThreadPool worker;
	bool refreshing = false;
	bool populated = false;
	bool prepared = false;
	QElapsedTimer snapshot;
	bool firstInput = false;
	QElapsedTimer shown;
	QElapsedTimer tick;
	QTimer heartbeat;
	qint64 maxGap = 0;

	// Перечитать экспорт Flatpak только после изменения каталога приложений
	static void updateFlatpakEntries(Catalog &next) {
		const QStringList paths = flatpakExportPaths();
		std::array<ExportStamp, 2> current = {};
		for (int index = 0; index < 2; index++) {
			struct stat details;
			if (stat(QFile::encodeName(paths[index]).constData(), &details) == 0 &&
			    S_ISDIR(details.st_mode)) {
				current[index] = {true, details.st_dev, details.st_ino,
				                  details.st_mtim, details.st_ctim};
			}
		}

		bool changed = !next.exportsReady;
		for (int index = 0; index < 2; index++) {
			const ExportStamp &before = next.exportStamps[index];
			const ExportStamp &after = current[index];
			changed |= before.exists != after.exists || before.device != after.device ||
			           before.inode != after.inode || before.modified.tv_sec != after.modified.tv_sec ||
			           before.modified.tv_nsec != after.modified.tv_nsec ||
			           before.changed.tv_sec != after.changed.tv_sec ||
			           before.changed.tv_nsec != after.changed.tv_nsec;
		}

		if (!changed) {
			return;
		}

		next.exportStamps = current;
		next.exportsReady = true;
		next.flatpakEntries.clear();
		QSet<QString> listed;
		for (int location = 0; location < paths.size(); location++) {
			const QDir exports(paths[location]);
			for (const QFileInfo &file : exports.entryInfoList({QStringLiteral("*.desktop")}, QDir::Files)) {
				QString id = file.fileName();
				id.chop(QStringLiteral(".desktop").size());
				if (listed.contains(id)) {
					continue;
				}

				listed.insert(id);
				const QString path = file.absoluteFilePath();
				const QHash<QString, QString> fields = flatpakFields(path);
				QString title = fields.value(QStringLiteral("Name[ru]"));
				if (title.isEmpty()) {
					title = fields.value(QStringLiteral("Name"));
				}

				if (title.isEmpty() || fields.value(QStringLiteral("Type")) != QStringLiteral("Application") ||
				    fields.value(QStringLiteral("Terminal")) == QStringLiteral("true") ||
				    fields.value(QStringLiteral("Hidden")) == QStringLiteral("true") ||
				    fields.value(QStringLiteral("NoDisplay")) == QStringLiteral("true")) {
					continue;
				}

				next.flatpakEntries.append({id, title, path, fields.value(QStringLiteral("Icon")), location == 0});
			}
		}
	}

	enum { Group = Qt::UserRole + 4, Key, Title, Terms };
	QStringList favorites;
	QPushButton *pin = nullptr;
	QLabel *empty = nullptr;
	QListWidgetItem *favoritesTab = nullptr;

	void identify(QListWidgetItem *item, const QString &group, const QString &key, const QString &alias) {
		const QString title = item->text();
		item->setData(Group, group);
		item->setData(Key, key);
		item->setData(Title, title);
		item->setData(Terms, (title + ' ' + alias).toCaseFolded());
		if (favorites.contains(key)) {
			item->setText(QStringLiteral("★  ") + title);
		}
	}

	void updatePin() {
		const auto *item = list->currentItem();
		const bool valid = item && !item->isHidden();
		pin->setEnabled(valid);
		pin->setText(valid && favorites.contains(item->data(Key).toString()) ?
		    QStringLiteral("★  Убрать") : QStringLiteral("☆  В избранное"));
	}

	void toggleFavorite() {
		auto *item = list->currentItem();
		if (!item || item->isHidden()) {
			return;
		}
		const auto key = item->data(Key).toString();
		auto next = favorites;
		const bool adding = !next.removeAll(key);
		if (adding) {
			next.append(key);
		}
		QSettings prefs("SynapseOS", "Desktop");
		prefs.setValue("menu/favorites", next);
		prefs.sync();
		if (prefs.status() != QSettings::NoError) {
			QMessageBox::warning(this, windowTitle(), QStringLiteral("Не удалось сохранить избранное"));
			return;
		}
		favorites = next;
		item->setText((adding ? QStringLiteral("★  ") : QString()) + item->data(Title).toString());
		filterMenu(key);
	}

	// При наборе текста меняется только видимость строк. Индексы запуска неизменны.
	void filterMenu(const QString &keep = {}) {
		const QStringList words = search->text().simplified().toCaseFolded().split(' ', Qt::SkipEmptyParts);
		const auto *group = category->currentItem();
		const bool pinned = group == favoritesTab;
		QListWidgetItem *current = nullptr;
		int visible = 0;
		for (int i = 0; i < list->count(); ++i) {
			auto *item = list->item(i);
			const QString key = item->data(Key).toString();
			bool show = pinned ? favorites.contains(key) :
			    category->currentRow() == 0 || item->data(Group).toString() == group->text();
			const QString terms = item->data(Terms).toString();
			for (const auto &word : words) {
				if (!terms.contains(word)) {
					show = false;
					break;
				}
			}
			if (item->isHidden() == show) {
				item->setHidden(!show);
			}
			if (show) {
				++visible;
				if (!current || key == keep) {
					current = item;
				}
			}
		}
		list->setCurrentItem(current);
		if (current) {
			list->scrollToItem(current, QAbstractItemView::EnsureVisible);
		}
		empty->setText(!populated ? QStringLiteral("Загрузка программ…") : pinned && words.isEmpty() ?
		    QStringLiteral("Здесь будут избранные программы.\nВыберите программу в общем списке и нажмите Ctrl+D.") :
		    QStringLiteral("Совпадений нет.\nИзмените запрос или выберите другой раздел."));
		empty->setVisible(!current);
		list->setVisible(current != nullptr);
		count->setText(QString::number(visible));
		count->setToolTip(QStringLiteral("Программ: %1").arg(visible));
		count->setAccessibleName(count->toolTip());
		updatePin();
	}

	// Собрать метаданные без чтения значков и доступа к объектам окна
	static void readCatalog(Catalog &next) {
		next.builtins.clear();
		QHash<QString, bool> available;
		auto executable = [&available](const char *name) {
			const QString path = QString::fromUtf8(name);
			if (!available.contains(path)) {
				available.insert(path, QFileInfo(path).isExecutable());
			}
			return available.value(path);
		};
		for (int index = 0; index < static_cast<int>(std::size(applications)); ++index) {
			const auto &entry = applications[index];
			if (executable(entry.path) && (!entry.argument || std::strncmp(entry.argument, "--shell=", 8) ||
			    executable(entry.argument + 8))) {
				next.builtins.append(index);
			}
		}

		QSet<QString> flatpakIds;
		if (executable("/bin/flatpak")) {
			updateFlatpakEntries(next);
			for (const auto &entry : std::as_const(next.flatpakEntries)) {
				flatpakIds.insert(entry.id);
			}
		} else {
			next.exportsReady = false;
			next.flatpakEntries.clear();
		}
		next.desktopEntries = scanDesktopEntries(flatpakIds);
		std::sort(next.desktopEntries.begin(), next.desktopEntries.end(),
		          [](const DesktopAppEntry &a, const DesktopAppEntry &b) {
			return QString::localeAwareCompare(a.title, b.title) < 0;
		});
	}

	// Читать значки после публикации названий, сохраняя порядок строк
	static QList<QImage> readIcons(const Catalog &data) {
		QList<QImage> icons;
		QHash<QString, QImage> cached;
		const auto directories = menuIconDirectories(false);
		const auto exports = data.flatpakEntries.isEmpty() ? QStringList{} : menuIconDirectories(true);
		auto append = [&](const QString &path) {
			if (!cached.contains(path)) {
				cached.insert(path, readMenuIcon(path));
			}
			icons.append(cached.value(path));
		};
		for (int index : data.builtins) {
			append(QString::fromUtf8(applications[index].icon));
		}
		for (const auto &entry : data.desktopEntries) {
			append(menuIconPath(entry.iconName, directories));
		}
		for (const auto &entry : data.flatpakEntries) {
			const QString &name = entry.iconName;
			auto path = menuIconPath(name, exports);
			if (path.isEmpty() && !name.isEmpty()) {
				const QString active = QStringLiteral("/var/lib/flatpak/app/") + name +
				                       QStringLiteral("/current/active/export/share");
				path = menuIconPath(name, menuIconDirectories(true, {active}));
			}
			append(path.isEmpty() ? menuIconPath(name, directories) : path);
		}
		return icons;
	}

	// При наборе текста строки только скрываются, поэтому их индексы сохраняются
	void loadIcons() {
		worker.start([this, data = catalog] {
			QElapsedTimer elapsed;
			elapsed.start();
			const auto icons = readIcons(data);
			const auto ms = elapsed.elapsed();
			QMetaObject::invokeMethod(this, [this, icons, ms] {
				QElapsedTimer ui;
				ui.start();
				for (int i = 0; i < icons.size(); ++i) {
					if (!icons[i].isNull()) {
						list->item(i)->setIcon(QIcon(QPixmap::fromImage(icons[i])));
					}
				}
				refreshing = false;
				std::fprintf(stderr, "menu: icons_ms=%lld install_ms=%lld\n",
				             static_cast<long long>(ms), static_cast<long long>(ui.elapsed()));
			}, Qt::QueuedConnection);
		});
	}

	// Только поток окна заменяет список и его индексы запуска
	void refresh() {
		if (refreshing) {
			return;
		}
		refreshing = true;
		worker.start([this, next = catalog, first = !populated]() mutable {
			QElapsedTimer elapsed;
			elapsed.start();
			const auto pinned = first ?
			    QSettings("SynapseOS", "Desktop").value("menu/favorites").toStringList() : QStringList{};
			readCatalog(next);
			const auto ms = elapsed.elapsed();
			QMetaObject::invokeMethod(this, [this, next, pinned, ms] {
				QElapsedTimer ui;
				ui.start();
				const bool changed = !populated || next.builtins != catalog.builtins ||
				    next.desktopEntries != catalog.desktopEntries || next.flatpakEntries != catalog.flatpakEntries;
				if (!populated) {
					favorites = pinned;
				}
				catalog = next;
				populated = true;
				snapshot.start();
				if (changed) {
					publish();
					loadIcons();
				} else {
					refreshing = false;
				}
				std::fprintf(stderr, "menu: catalog_ms=%lld publish_ms=%lld rows=%d changed=%d\n",
				             static_cast<long long>(ms), static_cast<long long>(ui.elapsed()), list->count(), changed);
			}, Qt::QueuedConnection);
		});
	}

	// Показать новый список с текущим запросом и выбранной категорией
	void publish() {
		const auto keep = list->currentItem() ? list->currentItem()->data(Key).toString() : QString();
		const QSignalBlocker guard(list);
		const QIcon fallback = shellIcon(QStyle::SP_FileIcon);
		list->clear();

		for (int index : std::as_const(catalog.builtins)) {
			const ApplicationEntry &entry = applications[index];
			const QString title = QString::fromUtf8(entry.name);
			const QString group = QString::fromUtf8(entry.category);
			auto *item = new QListWidgetItem(fallback, title, list);
			item->setToolTip(QStringLiteral("%1\n%2").arg(title, group));
			item->setSizeHint(QSize(0, 44));
			item->setData(Qt::UserRole, index);
			const auto path = QString::fromUtf8(entry.path);
			const auto argument = QString::fromUtf8(entry.argument ? entry.argument : "");
			identify(item, group, "builtin:" + path + ' ' + argument, QFileInfo(path).fileName() + ' ' + argument);
		}

		for (int index = 0; index < catalog.desktopEntries.size(); ++index) {
			const auto &entry = catalog.desktopEntries.at(index);
			auto *item = new QListWidgetItem(fallback, entry.title, list);
			item->setToolTip(QStringLiteral("%1\n%2").arg(entry.title, entry.group));
			item->setSizeHint(QSize(0, 44));
			item->setData(Qt::UserRole, index);
			item->setData(Qt::UserRole + 3, QStringLiteral("desktop"));
			identify(item, entry.group, "desktop:" + entry.program + ' ' + entry.arguments.join(QChar(31)),
			         QFileInfo(entry.program).fileName());
		}

		for (const auto &entry : std::as_const(catalog.flatpakEntries)) {
			auto *item = new QListWidgetItem(fallback, entry.title, list);
			item->setToolTip(QStringLiteral("Flatpak: %1").arg(entry.id));
			item->setSizeHint(QSize(0, 44));
			item->setData(Qt::UserRole, entry.id);
			item->setData(Qt::UserRole + 1, entry.path);
			item->setData(Qt::UserRole + 2, entry.userInstall);
			identify(item, "Flatpak", "flatpak:" + entry.id, entry.id);
		}

		filterMenu(keep);
	}

	// Запустить выбранную программу отдельным процессом
	void launch(QListWidgetItem *item) {
		if (item->data(Qt::UserRole + 3).toString() == QStringLiteral("desktop")) {
			const int desktopIndex = item->data(Qt::UserRole).toInt();
			if (desktopIndex < 0 || desktopIndex >= catalog.desktopEntries.size()) {
				return;
			}

			const DesktopAppEntry entry = catalog.desktopEntries.at(desktopIndex);
			QProcess process;
			QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
			if (!environment.contains(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))) {
				const QString runtime = environment.value(QStringLiteral("XDG_RUNTIME_DIR"));
				const QString bus = runtime.isEmpty() ?
				                    QStringLiteral("/var/run/labwc-runtime/bus") :
				                    runtime + QStringLiteral("/bus");
				environment.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
				                   QStringLiteral("unix:path=") + bus);
			}

			if (renderSettings().value(QStringLiteral("vulkan")).toString() == QStringLiteral("intel")) {
				if (!intelVulkanAvailable()) {
					QMessageBox::warning(this, QStringLiteral("SynapseOS"),
					    QStringLiteral("Рендер Intel Vulkan недоступен. Проверьте драйвер или выберите системный режим."));
					return;
				}
				environment.remove(QStringLiteral("VK_ADD_DRIVER_FILES"));
				environment.remove(QStringLiteral("VK_ICD_FILENAMES"));
				environment.insert(QStringLiteral("VK_DRIVER_FILES"), intelVulkanManifest());
			}
			process.setProcessEnvironment(environment);
			process.setProgram(entry.program);
			process.setArguments(entry.arguments);
			if (!process.startDetached()) {
				QMessageBox::warning(this, QStringLiteral("SynapseOS"),
				                     QStringLiteral("Не удалось запустить %1").arg(entry.title));
				return;
			}

			close();
			return;
		}

		bool isBuiltIn = false;
		int index = item->data(Qt::UserRole).toInt(&isBuiltIn);
		if (!isBuiltIn) {
			QString id = item->data(Qt::UserRole).toString();
			QString path = item->data(Qt::UserRole + 1).toString();
			bool userInstall = item->data(Qt::UserRole + 2).toBool();
			const auto fields = flatpakFields(path);
			const QString appId = fields.value(QStringLiteral("X-Flatpak"), id);
			const QStringList command = QProcess::splitCommand(fields.value(QStringLiteral("Exec")));
			const qsizetype appIndex = command.indexOf(appId);
			QStringList arguments = {QStringLiteral("run"),
			                         userInstall ? QStringLiteral("--user") : QStringLiteral("--system"),
			                         QStringLiteral("--socket=session-bus"),
			                         QStringLiteral("--no-a11y-bus")};
			for (qsizetype part = 2; part < appIndex; ++part) {
				const QString &option = command[part];
				if (option.startsWith(QStringLiteral("--arch=")) || option.startsWith(QStringLiteral("--branch=")) ||
				    option.startsWith(QStringLiteral("--command="))) {
					arguments.append(option);
				}
			}
			arguments.append(appId);

			for (int part = appIndex + 1; appIndex >= 0 && part < command.size(); part++) {
				if (command[part].startsWith(QLatin1Char('%')) ||
				    command[part].startsWith(QStringLiteral("@@"))) {
					continue;
				}

				arguments.append(command[part]);
			}

			QProcess process;
			QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
			if (!environment.contains(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))) {
				const QString runtime = environment.value(QStringLiteral("XDG_RUNTIME_DIR"));
				const QString bus = runtime.isEmpty() ?
				                    QStringLiteral("/var/run/labwc-runtime/bus") :
				                    runtime + QStringLiteral("/bus");
				environment.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
				                   QStringLiteral("unix:path=") + bus);
			}

			if (renderSettings().value(QStringLiteral("vulkan")).toString() == QStringLiteral("intel")) {
				QMessageBox::warning(this, QStringLiteral("SynapseOS"),
				    QStringLiteral("Выбор Intel Vulkan пока доступен для нативных приложений. Для Flatpak выберите системный режим."));
				return;
			}
			process.setProcessEnvironment(environment);
			process.setProgram(QStringLiteral("/bin/flatpak"));
			process.setArguments(arguments);
			if (!process.startDetached()) {
				QMessageBox::warning(this, QStringLiteral("SynapseOS"),
				                     QStringLiteral("Не удалось запустить %1").arg(id));
				return;
			}

			close();
			return;
		}

		if (index < 0 || index >= static_cast<int>(std::size(applications))) {
			return;
		}

		const ApplicationEntry &entry = applications[index];
		if (std::strcmp(entry.path, "/bin/synapse-desktop") == 0 &&
		    (entry.argument == nullptr || std::strcmp(entry.argument, "--monitor") != 0)) {
			openSettings();
			return;
		}
		QStringList arguments;

		if (entry.argument != nullptr) {
			arguments.append(QString::fromUtf8(entry.argument));
		}

		QProcess process;
		// Профиль RimWorld проверяет Intel через отдельный runtime glibc
		if (std::strcmp(entry.path, "/bin/rimworld-profile") != 0 &&
		    renderSettings().value(QStringLiteral("vulkan")).toString() == QStringLiteral("intel")) {
			if (!intelVulkanAvailable()) {
				QMessageBox::warning(this, QStringLiteral("SynapseOS"),
				    QStringLiteral("Рендер Intel Vulkan недоступен. Проверьте драйвер или выберите системный режим."));
				return;
			}
			auto environment = QProcessEnvironment::systemEnvironment();
			environment.remove(QStringLiteral("VK_ADD_DRIVER_FILES"));
			environment.remove(QStringLiteral("VK_ICD_FILENAMES"));
			environment.insert(QStringLiteral("VK_DRIVER_FILES"), intelVulkanManifest());
			process.setProcessEnvironment(environment);
		}
		process.setProgram(QString::fromUtf8(entry.path));
		process.setArguments(arguments);
		if (!process.startDetached()) {
			QMessageBox::warning(this, QStringLiteral("SynapseOS"),
			                     QStringLiteral("Не удалось запустить %1").arg(QString::fromUtf8(entry.name)));
			return;
		}

		close();
	}
};

// Прочитать небольшой системный отчёт без запуска внешней программы
static QByteArray monitorFile(const QString &path, qint64 limit = 4 * 1024 * 1024) {
	QFile file(path);
	QByteArray result;
	if (!file.open(QIODevice::ReadOnly)) return result;
	// В procfs размер часто равен нулю до чтения. Читаем до EOF с общим лимитом.
	char block[4096];
	while (result.size() < limit) {
		const qint64 count = file.read(block, qMin<qint64>(sizeof(block), limit - result.size()));
		if (count <= 0) break;
		result.append(block, count);
	}
	return result;
}

// Представить байты в удобных единицах измерения
static QString formatByteCount(qulonglong bytes) {
	if (bytes >= 1024ULL * 1024 * 1024 * 1024) {
		return QStringLiteral("%1 ТиБ").arg(bytes / (1024.0 * 1024 * 1024 * 1024), 0, 'f', 1);
	}
	if (bytes >= 1024ULL * 1024 * 1024) {
		return QStringLiteral("%1 ГиБ").arg(bytes / (1024.0 * 1024 * 1024), 0, 'f', 1);
	}
	if (bytes >= 1024ULL * 1024) {
		return QStringLiteral("%1 МиБ").arg(bytes / (1024.0 * 1024), 0, 'f', 1);
	}
	return QStringLiteral("%1 КиБ").arg(bytes / 1024.0, 0, 'f', 1);
}

// Сравнивать числовые значения таблицы без лексикографического порядка строк
class NumericTableItem final : public QTableWidgetItem {
public:
	NumericTableItem(const QString &text, double value) : QTableWidgetItem(text), value_(value) {}

	bool operator<(const QTableWidgetItem &other) const override {
		const auto *numeric = dynamic_cast<const NumericTableItem *>(&other);
		return numeric ? value_ < numeric->value_ : QTableWidgetItem::operator<(other);
	}

private:
	double value_;
};

// График последних показаний системного монитора
class MetricGraph final : public QWidget {
public:
	explicit MetricGraph(const QString &title, QWidget *parent = nullptr) : QWidget(parent), title_(title) {
		setMinimumHeight(150);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	}

	void addValue(double value) {
		values_.append(qBound(0.0, value, 100.0));
		while (values_.size() > 120) {
			values_.removeFirst();
		}
		update();
	}

protected:
	void paintEvent(QPaintEvent *event) override {
		Q_UNUSED(event);
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		const QRectF area = rect().adjusted(12, 32, -12, -24);
		painter.fillRect(rect(), palette().color(QPalette::Base));
		painter.setPen(palette().color(QPalette::WindowText));
		QFont font = painter.font();
		font.setBold(true);
		painter.setFont(font);
		painter.drawText(14, 22, title_);
		painter.setPen(palette().color(QPalette::Mid));
		for (int line = 0; line <= 4; ++line) {
			const qreal y = area.top() + area.height() * line / 4;
			painter.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
		}
		painter.drawText(area.left(), height() - 7, QStringLiteral("2 минуты назад"));
		painter.drawText(area.right() - 45, height() - 7, QStringLiteral("сейчас"));
		if (values_.isEmpty()) {
			return;
		}
		QPainterPath path;
		for (int index = 0; index < values_.size(); ++index) {
			const qreal x = area.left() + (values_.size() == 1 ? 0 :
			    area.width() * index / (values_.size() - 1));
			const qreal y = area.bottom() - area.height() * values_[index] / 100;
			if (index == 0) {
				path.moveTo(x, y);
			} else {
				path.lineTo(x, y);
			}
		}
		painter.setPen(QPen(QColor(QStringLiteral("#4da3ff")), 2));
		painter.drawPath(path);
		painter.drawText(area.right() - 65, area.top() + 18,
		    QStringLiteral("%1%").arg(values_.last(), 0, 'f', 1));
	}

private:
	QString title_;
	QVector<double> values_;
};

// Стандартный сервис уведомлений рабочего стола без генератора кода D-Bus
class DesktopNotifications final : public QDBusVirtualObject {
public:
	explicit DesktopNotifications(QObject *parent = nullptr) : QDBusVirtualObject(parent) {}

	bool start() {
		auto bus = QDBusConnection::sessionBus();
		if (!bus.isConnected() || !bus.registerVirtualObject(QStringLiteral("/org/freedesktop/Notifications"), this)) {
			return false;
		}
		if (!bus.registerService(QStringLiteral("org.freedesktop.Notifications"))) {
			bus.unregisterObject(QStringLiteral("/org/freedesktop/Notifications"));
			return false;
		}
		return true;
	}

	QString introspect(const QString &) const override {
		return QStringLiteral(
		    "<node><interface name='org.freedesktop.Notifications'>"
		    "<method name='Notify'><arg type='s'/><arg type='u'/><arg type='s'/><arg type='s'/><arg type='s'/>"
		    "<arg type='as'/><arg type='a{sv}'/><arg type='i'/><arg type='u' direction='out'/></method>"
		    "<method name='CloseNotification'><arg type='u'/></method>"
		    "<method name='GetCapabilities'><arg type='as' direction='out'/></method>"
		    "<method name='GetServerInformation'><arg type='s' direction='out'/><arg type='s' direction='out'/>"
		    "<arg type='s' direction='out'/><arg type='s' direction='out'/></method>"
		    "<signal name='NotificationClosed'><arg type='u'/><arg type='u'/></signal>"
		    "<signal name='ActionInvoked'><arg type='u'/><arg type='s'/></signal>"
		    "</interface></node>");
	}

	bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override {
		const QString method = message.member();
		const QVariantList arguments = message.arguments();
		if (method == QStringLiteral("GetCapabilities")) {
			connection.send(message.createReply(QVariantList{QStringList{QStringLiteral("actions"), QStringLiteral("body"),
			    QStringLiteral("body-plaintext"), QStringLiteral("persistence")}}));
			return true;
		}
		if (method == QStringLiteral("GetServerInformation")) {
			connection.send(message.createReply(QVariantList{QStringLiteral("SynapseOS"),
			    QStringLiteral("SynapseOS"), QStringLiteral("1.0"), QStringLiteral("1.2")}));
			return true;
		}
		if (method == QStringLiteral("CloseNotification") && !arguments.isEmpty()) {
			close(arguments[0].toUInt(), 3, connection);
			connection.send(message.createReply());
			return true;
		}
		if (method != QStringLiteral("Notify") || arguments.size() < 8) {
			return false;
		}
		const quint32 id = arguments[1].toUInt() ? arguments[1].toUInt() : nextId_++;
		show(id, arguments[0].toString(), arguments[3].toString(), arguments[4].toString(),
		     arguments[5].toStringList(),
		     arguments[7].toInt(), connection);
		connection.send(message.createReply(QVariantList{id}));
		return true;
	}

private:
	quint32 nextId_ = 1;
	QHash<quint32, QPointer<QWidget>> popups_;
	QList<quint32> popupOrder_;

	// Расположить уведомления над панелью без наложения
	void arrange() {
		QScreen *screen = QGuiApplication::primaryScreen();
		if (screen == nullptr) {
			return;
		}
		const QRect available = screen->availableGeometry();
		int bottom = available.bottom() - 12;
		for (quint32 id : popupOrder_) {
			if (QWidget *popup = popups_.value(id)) {
				popup->move(available.right() - popup->width() - 12, bottom - popup->height());
				bottom -= popup->height() + 8;
			}
		}
	}

	void close(quint32 id, quint32 reason, const QDBusConnection &connection) {
		if (QWidget *popup = popups_.take(id)) {
			popup->close();
		}
		popupOrder_.removeAll(id);
		arrange();
		auto signal = QDBusMessage::createSignal(QStringLiteral("/org/freedesktop/Notifications"),
		    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("NotificationClosed"));
		signal.setArguments({id, reason});
		connection.send(signal);
	}

	void show(quint32 id, const QString &source, const QString &title, const QString &body,
	          const QStringList &actions,
	          int timeout, const QDBusConnection &connection) {
		QSettings preferences(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
		QStringList history = preferences.value(QStringLiteral("notifications/history")).toStringList();
		history.prepend(QDateTime::currentDateTime().toString(Qt::ISODate) + QStringLiteral("  ") +
		                title + QStringLiteral(": ") + body);
		while (history.size() > 50) {
			history.removeLast();
		}
		preferences.setValue(QStringLiteral("notifications/history"), history);
		if (!preferences.value(QStringLiteral("notifications/enabled"), true).toBool() ||
		    preferences.value(QStringLiteral("notifications/quiet"), false).toBool()) {
			return;
		}
		if (QWidget *previous = popups_.take(id)) {
			previous->close();
			popupOrder_.removeAll(id);
		}
		auto *popup = new QFrame(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
		popup->setObjectName(QStringLiteral("notificationPopup"));
		popup->setWindowTitle(QStringLiteral("Synapse Notification"));
		popup->setFixedWidth(360);
		popup->setAttribute(Qt::WA_DeleteOnClose);
		auto *layout = new QVBoxLayout(popup);
		layout->setContentsMargins(14, 10, 10, 12);
		layout->setSpacing(5);
		auto *header = new QHBoxLayout();
		const QString appName = source == QStringLiteral("synapse-desktop") ? QStringLiteral("SynapseOS") : source;
		auto *app = new QLabel(appName.isEmpty() ? QStringLiteral("Система") : appName, popup);
		app->setObjectName(QStringLiteral("notificationSource"));
		app->setTextFormat(Qt::PlainText);
		header->addWidget(app, 1);
		auto *time = new QLabel(QTime::currentTime().toString(QStringLiteral("HH:mm")), popup);
		time->setObjectName(QStringLiteral("notificationSource"));
		header->addWidget(time);
		auto *dismiss = new QToolButton(popup);
		dismiss->setObjectName(QStringLiteral("notificationDismiss"));
		dismiss->setText(QStringLiteral("×"));
		dismiss->setToolTip(QStringLiteral("Закрыть уведомление"));
		dismiss->setFixedSize(24, 24);
		header->addWidget(dismiss);
		layout->addLayout(header);
		auto *heading = new QLabel(title.isEmpty() ? QStringLiteral("SynapseOS") : title, popup);
		heading->setTextFormat(Qt::PlainText);
		heading->setWordWrap(true);
		QFont font = heading->font();
		font.setBold(true);
		heading->setFont(font);
		layout->addWidget(heading);
		auto *text = new QLabel(body, popup);
		text->setTextFormat(Qt::PlainText);
		text->setWordWrap(true);
		text->setTextInteractionFlags(Qt::TextSelectableByMouse);
		if (!body.isEmpty()) {
			layout->addWidget(text);
		}
		connect(dismiss, &QToolButton::clicked, popup, [this, id, connection]() { close(id, 2, connection); });

		if (actions.size() > 1) {
			auto *buttons = new QHBoxLayout();
			buttons->addStretch();
			for (int index = 0; index + 1 < actions.size(); index += 2) {
				auto *action = new QPushButton(actions[index + 1], popup);
				buttons->addWidget(action);
				const QString actionId = actions[index];
				connect(action, &QPushButton::clicked, popup, [this, id, actionId, connection]() {
					auto signal = QDBusMessage::createSignal(QStringLiteral("/org/freedesktop/Notifications"),
					    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("ActionInvoked"));
					signal.setArguments({id, actionId});
					connection.send(signal);
					close(id, 2, connection);
				});
			}
			layout->addLayout(buttons);
		}
		popup->adjustSize();
		popups_.insert(id, popup);
		popupOrder_.prepend(id);
		arrange();
		popup->show();
		const int delay = timeout > 0 ? timeout :
		    preferences.value(QStringLiteral("notifications/duration"), 7).toInt() * 1000;
		QTimer::singleShot(qMax(1000, delay), popup, [this, id, connection]() { close(id, 1, connection); });
	}
};

static long long startupMicros(bool enabled);

static void monitorStartupMark(const char *phase) {
	if (std::getenv("SYNAPSE_PI_WINDOW_TIMING"))
		std::fprintf(stderr, "MONITOR_PHASE pid=%ld phase=%s time_us=%lld\n",
		             static_cast<long>(getpid()), phase, startupMicros(true));
}

// Наглядный монитор процессов, памяти, накопителей и сети
class MonitorWindow final : public QMainWindow {
public:
	MonitorWindow() {
		monitorStartupMark("constructor");
		setWindowTitle(QStringLiteral("Системный монитор SynapseOS"));
		resize(1120, 720);
		setMinimumSize(800, 520);
		auto *central = new QWidget(this);
		auto *layout = new QVBoxLayout(central);
		auto *controls = new QHBoxLayout();
		auto *title = new QLabel(QStringLiteral("Системный монитор"), central);
		QFont font = title->font();
		font.setPointSize(font.pointSize() + 5);
		font.setBold(true);
		title->setFont(font);
		controls->addWidget(title);
		controls->addStretch();
		controls->addWidget(new QLabel(QStringLiteral("Интервал"), central));
		monitorStartupMark("controls-before-combo");
		auto *interval = new QComboBox(central);
		interval->addItem(QStringLiteral("1 секунда"), 1000);
		interval->addItem(QStringLiteral("2 секунды"), 2000);
		interval->addItem(QStringLiteral("5 секунд"), 5000);
		controls->addWidget(interval);
		monitorStartupMark("controls-combo-ready");
		auto *refreshButton = new QPushButton(QStringLiteral("Обновить"), central);
		controls->addWidget(refreshButton);
		layout->addLayout(controls);
		tabs_ = new QTabWidget(central);
		layout->addWidget(tabs_, 1);
		monitorStartupMark("overview-begin");
		buildOverview();
		monitorStartupMark("processes-begin");
		buildProcesses();
		monitorStartupMark("performance-begin");
		buildPerformance();
		monitorStartupMark("storage-begin");
		buildStorage();
		monitorStartupMark("network-begin");
		buildNetwork();
		monitorStartupMark("subsystems-begin");
		buildSubsystems();
		monitorStartupMark("tabs-ready");
		setCentralWidget(central);
		timer_ = new QTimer(this);
		connect(timer_, &QTimer::timeout, this, &MonitorWindow::refresh);
		connect(interval, &QComboBox::currentIndexChanged, this, [this, interval]() {
			timer_->start(interval->currentData().toInt());
		});
		connect(refreshButton, &QPushButton::clicked, this, &MonitorWindow::refresh);
		// Let Qt show the window before collecting the first system snapshot.
		QTimer::singleShot(0, this, [this]() {
			monitorStartupMark("event-loop");
			refresh();
			timer_->start(1000);
		});
	}

	bool ready() const {
		return tabs_ && tabs_->count() == 6 && processTable_ && processTable_->columnCount() == 8;
	}

private:
	QTabWidget *tabs_ = nullptr;
	QTimer *timer_ = nullptr;
	bool firstRefresh_ = true;
	QLabel *cpuLabel_ = nullptr;
	QLabel *memoryLabel_ = nullptr;
	QLabel *systemLabel_ = nullptr;
	MetricGraph *cpuGraph_ = nullptr;
	MetricGraph *memoryGraph_ = nullptr;
	QTableWidget *processTable_ = nullptr;
	QLineEdit *processSearch_ = nullptr;
	QPlainTextEdit *cpuDetails_ = nullptr;
	QTableWidget *coreTable_ = nullptr;
	QTableWidget *temperatureTable_ = nullptr;
	QProcess *temperatureProcess_ = nullptr;
	qint64 lastTemperatureRefresh_ = 0;
	quint64 temperatureRequest_ = 0;
	QTableWidget *storageTable_ = nullptr;
	QTableWidget *networkTable_ = nullptr;
	QPlainTextEdit *subsystems_ = nullptr;
	QString cpuModel_;
	quint64 previousTotal_ = 0;
	quint64 previousIdle_ = 0;
	QHash<int, QPair<quint64, quint64>> processTimes_;
	QHash<QString, quint64> networkTimes_;

	static QTableWidget *makeTable(QWidget *parent, const QStringList &columns) {
		auto *table = new QTableWidget(parent);
		table->setColumnCount(columns.size());
		table->setHorizontalHeaderLabels(columns);
		table->verticalHeader()->hide();
		table->setAlternatingRowColors(true);
		table->setShowGrid(false);
		table->setSelectionBehavior(QAbstractItemView::SelectRows);
		table->setSelectionMode(QAbstractItemView::SingleSelection);
		table->setEditTriggers(QAbstractItemView::NoEditTriggers);
		table->setSortingEnabled(true);
		table->horizontalHeader()->setStretchLastSection(true);
		return table;
	}

	void buildOverview() {
		auto *page = new QWidget(tabs_);
		auto *layout = new QVBoxLayout(page);
		systemLabel_ = new QLabel(page);
		systemLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
		layout->addWidget(systemLabel_);
		auto *graphs = new QHBoxLayout();
		auto *cpuBox = new QGroupBox(QStringLiteral("Процессор"), page);
		auto *cpuLayout = new QVBoxLayout(cpuBox);
		cpuLabel_ = new QLabel(cpuBox);
		cpuLayout->addWidget(cpuLabel_);
		cpuGraph_ = new MetricGraph(QStringLiteral("Загрузка CPU"), cpuBox);
		cpuLayout->addWidget(cpuGraph_);
		graphs->addWidget(cpuBox, 1);
		auto *memoryBox = new QGroupBox(QStringLiteral("Память"), page);
		auto *memoryLayout = new QVBoxLayout(memoryBox);
		memoryLabel_ = new QLabel(memoryBox);
		memoryLayout->addWidget(memoryLabel_);
		memoryGraph_ = new MetricGraph(QStringLiteral("Использование ОЗУ"), memoryBox);
		memoryLayout->addWidget(memoryGraph_);
		graphs->addWidget(memoryBox, 1);
		layout->addLayout(graphs, 1);
		tabs_->addTab(page, QStringLiteral("Обзор"));
	}

	void buildProcesses() {
		auto *page = new QWidget(tabs_);
		auto *layout = new QVBoxLayout(page);
		auto *controls = new QHBoxLayout();
		processSearch_ = new QLineEdit(page);
		processSearch_->setPlaceholderText(QStringLiteral("Поиск по PID, имени или пользователю"));
		auto *clearSearch = processSearch_->addAction(QIcon(QStringLiteral("/usr/share/weston/sign_close.png")),
		    QLineEdit::TrailingPosition);
		clearSearch->setText(QStringLiteral("Очистить поиск"));
		clearSearch->setVisible(false);
		connect(clearSearch, &QAction::triggered, processSearch_, &QLineEdit::clear);
		connect(processSearch_, &QLineEdit::textChanged, clearSearch,
		    [clearSearch](const QString &text) { clearSearch->setVisible(!text.isEmpty()); });
		controls->addWidget(processSearch_, 1);
		auto *terminate = new QPushButton(QStringLiteral("Завершить процесс"), page);
		controls->addWidget(terminate);
		layout->addLayout(controls);
		processTable_ = makeTable(page, {QStringLiteral("PID"), QStringLiteral("Пользователь"),
		    QStringLiteral("Процесс"), QStringLiteral("Состояние"), QStringLiteral("CPU, %"),
		    QStringLiteral("ОЗУ"), QStringLiteral("Потоки"), QStringLiteral("Виртуальная память")});
		processTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
		layout->addWidget(processTable_, 1);
		connect(processSearch_, &QLineEdit::textChanged, this, &MonitorWindow::refresh);
		connect(processTable_, &QTableWidget::itemActivated, this, [this](QTableWidgetItem *item) {
			showProcessDetails(item->text().toInt());
		});
		connect(terminate, &QPushButton::clicked, this, [this]() {
			const int row = processTable_->currentRow();
			if (row < 0) {
				return;
			}
			const int pid = processTable_->item(row, 0)->text().toInt();
			const QString name = processTable_->item(row, 2)->text();
			if (pid <= 1 || QMessageBox::question(this, QStringLiteral("Завершение процесса"),
			    QStringLiteral("Отправить SIGTERM процессу %1 (%2)?").arg(name).arg(pid)) != QMessageBox::Yes) {
				return;
			}
			if (kill(pid, SIGTERM) != 0) {
				QMessageBox::warning(this, QStringLiteral("Завершение процесса"),
				    QString::fromLocal8Bit(strerror(errno)));
			}
			QTimer::singleShot(300, this, &MonitorWindow::refresh);
		});
		tabs_->addTab(page, QStringLiteral("Процессы"));
	}

	// Показать подробную карточку процесса без переменных окружения и секретов
	void showProcessDetails(int pid) {
		if (pid <= 0) {
			return;
		}
		const QString base = QStringLiteral("/proc/%1").arg(pid);
		auto *dialog = new QDialog(this);
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		dialog->setWindowTitle(QStringLiteral("Процесс %1").arg(pid));
		dialog->resize(760, 560);
		auto *layout = new QFormLayout(dialog);
		auto add = [dialog, layout](const QString &name, const QString &value) {
			auto *label = new QLabel(value.isEmpty() ? QStringLiteral("Недоступно") : value, dialog);
			label->setWordWrap(true);
			label->setTextInteractionFlags(Qt::TextSelectableByMouse);
			layout->addRow(name, label);
		};
		add(QStringLiteral("Исполняемый файл"), QFileInfo(base + QStringLiteral("/exe")).symLinkTarget());
		add(QStringLiteral("Рабочий каталог"), QFileInfo(base + QStringLiteral("/cwd")).symLinkTarget());
		add(QStringLiteral("Командная строка"),
		    QString::fromUtf8(monitorFile(base + QStringLiteral("/cmdline")).replace('\0', ' ')).trimmed());
		add(QStringLiteral("Состояние и память"), QString::fromUtf8(monitorFile(base + QStringLiteral("/status"))).trimmed());
		add(QStringLiteral("Ожидание"), QString::fromUtf8(monitorFile(base + QStringLiteral("/wchan"))).trimmed());
		add(QStringLiteral("Дисковый I/O"), QString::fromUtf8(monitorFile(base + QStringLiteral("/io"))).trimmed());
		dialog->show();
	}

	void buildPerformance() {
		auto *page = new QWidget(tabs_);
		auto *layout = new QVBoxLayout(page);
		coreTable_ = makeTable(page, {QStringLiteral("Процессор"), QStringLiteral("User"),
		    QStringLiteral("System"), QStringLiteral("Idle"), QStringLiteral("I/O wait")});
		coreTable_->setMaximumHeight(250);
		layout->addWidget(coreTable_);
		auto *temperatures = new QGroupBox(QStringLiteral("Температуры устройств"), page);
		auto *temperatureLayout = new QVBoxLayout(temperatures);
		temperatureTable_ = makeTable(temperatures, {QStringLiteral("Устройство"),
		    QStringLiteral("Датчик"), QStringLiteral("Температура")});
		temperatureTable_->setMaximumHeight(220);
		temperatureTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
		temperatureLayout->addWidget(temperatureTable_);
		layout->addWidget(temperatures);
		temperatureProcess_ = new QProcess(this);
		connect(temperatureProcess_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
			if (error != QProcess::FailedToStart) return;
			temperatureTable_->setRowCount(1);
			temperatureTable_->setItem(0, 0, new QTableWidgetItem(QStringLiteral("Не удалось запустить чтение датчиков")));
		});
		connect(temperatureProcess_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
		    this, [this](int exitCode, QProcess::ExitStatus status) {
			const QByteArray output = temperatureProcess_->readAllStandardOutput();
			temperatureTable_->setSortingEnabled(false);
			temperatureTable_->setRowCount(0);
			if (status == QProcess::NormalExit && exitCode == 0) {
				for (const QByteArray &line : output.split('\n')) {
					const QList<QByteArray> fields = line.split('\t');
					if (fields.size() != 3) continue;
					bool valid = false;
					const qlonglong milli = fields[2].toLongLong(&valid);
					if (!valid || milli < -50000 || milli > 200000) continue;
					const int row = temperatureTable_->rowCount();
					temperatureTable_->insertRow(row);
					temperatureTable_->setItem(row, 0, new QTableWidgetItem(QString::fromUtf8(fields[0])));
					temperatureTable_->setItem(row, 1, new QTableWidgetItem(QString::fromUtf8(fields[1])));
					temperatureTable_->setItem(row, 2, new QTableWidgetItem(
					    QStringLiteral("%1 °C").arg(milli / 1000.0, 0, 'f', 1)));
				}
			}
			if (!temperatureTable_->rowCount()) {
				temperatureTable_->insertRow(0);
				temperatureTable_->setItem(0, 0, new QTableWidgetItem(
				    status == QProcess::NormalExit && exitCode == 0 ?
				    QStringLiteral("Нет доступных показаний") : QStringLiteral("Не удалось прочитать датчики")));
			}
			temperatureTable_->setSortingEnabled(true);
		});
		cpuDetails_ = new QPlainTextEdit(page);
		cpuDetails_->setReadOnly(true);
		layout->addWidget(cpuDetails_, 1);
		tabs_->addTab(page, QStringLiteral("Ресурсы"));
	}

	void buildStorage() {
		auto *page = new QWidget(tabs_);
		auto *layout = new QVBoxLayout(page);
		storageTable_ = makeTable(page, {QStringLiteral("Устройство"), QStringLiteral("Точка монтирования"),
		    QStringLiteral("Файловая система"), QStringLiteral("Размер"), QStringLiteral("Занято"),
		    QStringLiteral("Свободно"), QStringLiteral("Использовано")});
		storageTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
		layout->addWidget(storageTable_, 1);
		tabs_->addTab(page, QStringLiteral("Диски"));
	}

	void buildNetwork() {
		auto *page = new QWidget(tabs_);
		auto *layout = new QVBoxLayout(page);
		networkTable_ = makeTable(page, {QStringLiteral("Интерфейс"), QStringLiteral("Принято"),
		    QStringLiteral("Приём, КиБ/с"), QStringLiteral("Отправлено"), QStringLiteral("Передача, КиБ/с"),
		    QStringLiteral("Пакеты RX/TX"), QStringLiteral("Ошибки RX/TX")});
		layout->addWidget(networkTable_, 1);
		tabs_->addTab(page, QStringLiteral("Сеть"));
	}

	void buildSubsystems() {
		auto *page = new QWidget(tabs_);
		auto *layout = new QVBoxLayout(page);
		subsystems_ = new QPlainTextEdit(page);
		subsystems_->setReadOnly(true);
		layout->addWidget(subsystems_, 1);
		tabs_->addTab(page, QStringLiteral("Подсистемы и оборудование"));
	}

	static QHash<QByteArray, qulonglong> memoryValues() {
		QHash<QByteArray, qulonglong> values;
		for (const QByteArray &line : monitorFile(QStringLiteral("/proc/meminfo")).split('\n')) {
			const QList<QByteArray> fields = line.simplified().split(' ');
			if (fields.size() >= 2) {
				values.insert(fields[0], fields[1].toULongLong() * 1024);
			}
		}
		return values;
	}

	void refresh() {
		if (firstRefresh_) monitorStartupMark("poll-begin");
		quint64 total = 0, idle = 0;
		const QList<QByteArray> rows = monitorFile(QStringLiteral("/proc/stat")).split('\n');
		if (!rows.isEmpty()) {
			const QList<QByteArray> fields = rows[0].simplified().split(' ');
			for (int index = 1; index < fields.size(); ++index) {
				total += fields[index].toULongLong();
			}
			if (fields.size() > 4) {
				idle = fields[4].toULongLong() + fields.value(5).toULongLong();
			}
		}
		double cpu = 0;
		const quint64 elapsed = previousTotal_ && total > previousTotal_ ? total - previousTotal_ : 0;
		if (elapsed && idle >= previousIdle_ && idle - previousIdle_ <= elapsed) {
			cpu = 100.0 * (elapsed - (idle - previousIdle_)) / elapsed;
		}
		previousTotal_ = total;
		previousIdle_ = idle;
		cpuGraph_->addValue(cpu);
		cpuLabel_->setText(QStringLiteral("Общая загрузка: %1%").arg(cpu, 0, 'f', 1));
		const auto memory = memoryValues();
		const qulonglong ram = memory.value("MemTotal:");
		const qulonglong available = memory.value("MemAvailable:");
		const double used = ram ? 100.0 * (ram - available) / ram : 0;
		memoryGraph_->addValue(used);
		const qulonglong kernel = memory.value("KernelHeap:") + memory.value("PageTables:") +
		    memory.value("Drivers:") + memory.value("OtherUsed:");
		memoryLabel_->setText(QStringLiteral(
		    "Занято %1 из %2, доступно %3\nПроцессы: %4  |  Ядро и драйверы: %5\nКэш: %6  |  Общие страницы: %7\nSwap: %8")
		    .arg(formatByteCount(ram - available), formatByteCount(ram), formatByteCount(available))
		    .arg(formatByteCount(memory.value("UserAnon:")), formatByteCount(kernel))
		    .arg(formatByteCount(memory.value("Cached:") + memory.value("Buffers:")),
		         formatByteCount(memory.value("Shmem:")),
		         formatByteCount(memory.value("SwapTotal:") - memory.value("SwapFree:"))));
		qsizetype cores = 0;
		for (const QByteArray &row : rows) {
			if (row.size() > 3 && row.startsWith("cpu") && row[3] >= '0' && row[3] <= '9') {
				++cores;
			}
		}
		if (cpuModel_.isEmpty()) {
			for (const QByteArray &line : monitorFile(QStringLiteral("/proc/cpuinfo")).split('\n')) {
				if (line.startsWith("model name")) {
					cpuModel_ = QString::fromUtf8(line.mid(line.indexOf(':') + 1).trimmed());
					break;
				}
			}
		}
		if (firstRefresh_) monitorStartupMark("proc-enumeration-begin");
		const auto processes = QDir(QStringLiteral("/proc")).entryList({QStringLiteral("[0-9]*")},
		    QDir::Dirs | QDir::NoSymLinks, QDir::Unsorted);
		const QStringList uptime = QString::fromUtf8(monitorFile(QStringLiteral("/proc/uptime"))).split(QLatin1Char(' '));
		const double seconds = uptime.value(0).toDouble();
		if (firstRefresh_) monitorStartupMark("proc-enumeration-ready");
		systemLabel_->setText(QStringLiteral("%1\nЛогических CPU: %2  |  Время работы: %3 ч %4 мин  |  Процессов: %5")
		    .arg(cpuModel_).arg(cores).arg(static_cast<int>(seconds / 3600))
		    .arg(static_cast<int>(seconds) / 60 % 60).arg(processes.size()));
		if (firstRefresh_) monitorStartupMark("system-proc-ready");
		if (processTable_->isVisibleTo(tabs_)) {
			refreshProcesses(elapsed, processes);
		} else {
			processTimes_.clear();
		}
		if (coreTable_->isVisibleTo(tabs_)) refreshCores(rows);
		if (temperatureTable_->isVisibleTo(tabs_)) refreshTemperatures();
		if (storageTable_->isVisibleTo(tabs_)) refreshStorage();
		refreshNetwork();
		if (subsystems_->isVisibleTo(tabs_)) refreshSubsystems();
		if (firstRefresh_) {
			firstRefresh_ = false;
			monitorStartupMark("poll-end");
		}
	}

	void refreshSubsystems() {
		QStringList state;
		for (const QString &path : {QStringLiteral("/proc/power-profile"), QStringLiteral("/proc/media"),
		     QStringLiteral("/proc/storage"), QStringLiteral("/proc/thermal"),
		     QStringLiteral("/synapse/subsys/android/enabled"),
		     QStringLiteral("/synapse/subsys/android/api-profile")}) {
			const QByteArray data = monitorFile(path, 65536);
			if (!data.isEmpty()) {
				state << QStringLiteral("=== %1 ===").arg(path) << QString::fromUtf8(data).trimmed();
			}
		}
		subsystems_->setPlainText(state.join(QStringLiteral("\n\n")));
	}

	void refreshProcesses(quint64 elapsed, const QStringList &entries) {
		const QString query = processSearch_->text().trimmed();
		const long pageSize = sysconf(_SC_PAGE_SIZE);
		QHash<int, QPair<quint64, quint64>> currentTimes;
		processTable_->setSortingEnabled(false);
		processTable_->setRowCount(0);
		const bool trace = firstRefresh_ && std::getenv("SYNAPSE_PI_WINDOW_TIMING");
		long long statMicros = 0, ownerMicros = 0;
		QHash<uint, QString> owners;
		for (const QString &entry : entries) {
			bool number = false;
			const int pid = entry.toInt(&number);
			if (!number || pid <= 0) {
				continue;
			}
			const auto statStart = startupMicros(trace);
			const QByteArray stat = monitorFile(QStringLiteral("/proc/%1/stat").arg(pid), 4096);
			statMicros += startupMicros(trace) - statStart;
			const int end = stat.lastIndexOf(") ");
			const int begin = stat.indexOf('(');
			if (begin < 0 || end < begin) {
				continue;
			}
			const QList<QByteArray> fields = stat.mid(end + 2).simplified().split(' ');
			if (fields.size() < 22) {
				continue;
			}
			const quint64 work = fields[11].toULongLong() + fields[12].toULongLong();
			const quint64 started = fields[19].toULongLong();
			currentTimes.insert(pid, {started, work});
			const auto previous = processTimes_.constFind(pid);
			double cpu = 0;
			if (elapsed && previous != processTimes_.cend() &&
			    previous->first == started && work >= previous->second) {
				cpu = 100.0 * (work - previous->second) / elapsed;
			}
			const QString name = QString::fromUtf8(stat.mid(begin + 1, end - begin - 1));
			const auto ownerStart = startupMicros(trace);
			const QFileInfo info(QStringLiteral("/proc/%1").arg(pid));
			const uint uid = info.ownerId();
			auto owner = owners.constFind(uid);
			if (owner == owners.cend()) {
				QString name = info.owner();
				if (name.isEmpty() && uid != uint(-2))
					name = QString::number(uid);
				owners.insert(uid, name);
				owner = owners.constFind(uid);
			}
			const QString user = owner.value();
			ownerMicros += startupMicros(trace) - ownerStart;
			if (!query.isEmpty() && !entry.contains(query) && !name.contains(query, Qt::CaseInsensitive) &&
			    !user.contains(query, Qt::CaseInsensitive)) {
				continue;
			}
			const int row = processTable_->rowCount();
			processTable_->insertRow(row);
			processTable_->setItem(row, 0, new NumericTableItem(entry, pid));
			processTable_->setItem(row, 1, new QTableWidgetItem(user));
			processTable_->setItem(row, 2, new QTableWidgetItem(name));
			processTable_->setItem(row, 3, new QTableWidgetItem(QString::fromLatin1(fields[0])));
			processTable_->setItem(row, 4, new NumericTableItem(QString::number(cpu, 'f', 1), cpu));
			processTable_->setItem(row, 5, new NumericTableItem(formatByteCount(fields[21].toULongLong() * pageSize),
			    fields[21].toULongLong() * pageSize));
			processTable_->setItem(row, 6, new NumericTableItem(QString::fromUtf8(fields[17]), fields[17].toInt()));
			processTable_->setItem(row, 7, new NumericTableItem(formatByteCount(fields[20].toULongLong()),
			    fields[20].toULongLong()));
		}
		processTimes_ = currentTimes;
		processTable_->setSortingEnabled(true);
		if (trace) {
			std::fprintf(stderr, "MONITOR_PHASE phase=process-table-ready time_us=%lld rows=%d stat_us=%lld owner_us=%lld\n",
			             startupMicros(true), processTable_->rowCount(), statMicros, ownerMicros);
		}
	}

	void refreshCores(const QList<QByteArray> &rows) {
		coreTable_->setRowCount(0);
		for (const QByteArray &row : rows) {
			if (!row.startsWith("cpu") || row.startsWith("cpu ")) {
				continue;
			}
			const QList<QByteArray> fields = row.simplified().split(' ');
			if (fields.size() < 6) {
				continue;
			}
			const int index = coreTable_->rowCount();
			coreTable_->insertRow(index);
			for (int column = 0; column < 5; ++column) {
				coreTable_->setItem(index, column, new QTableWidgetItem(QString::fromUtf8(fields[column])));
			}
		}
		cpuDetails_->setPlainText(QString::fromUtf8(monitorFile(QStringLiteral("/proc/cpuinfo"))));
	}

	void refreshTemperatures() {
		if (temperatureProcess_->state() != QProcess::NotRunning) return;
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (now - lastTemperatureRefresh_ < 5000) return;
		lastTemperatureRefresh_ = now;
		const quint64 request = ++temperatureRequest_;
		temperatureProcess_->start(QStringLiteral("/bin/synapse-temperatures"));
		QTimer::singleShot(12000, this, [this, request]() {
			if (request == temperatureRequest_ && temperatureProcess_->state() != QProcess::NotRunning)
				temperatureProcess_->kill();
		});
	}

	void refreshStorage() {
		storageTable_->setRowCount(0);
		for (const QStorageInfo &volume : QStorageInfo::mountedVolumes()) {
			if (!volume.isReady() || volume.bytesTotal() <= 0) {
				continue;
			}
			const int row = storageTable_->rowCount();
			storageTable_->insertRow(row);
			const qulonglong total = volume.bytesTotal();
			const qulonglong available = volume.bytesAvailable();
			storageTable_->setItem(row, 0, new QTableWidgetItem(QString::fromUtf8(volume.device())));
			storageTable_->setItem(row, 1, new QTableWidgetItem(volume.rootPath()));
			storageTable_->setItem(row, 2, new QTableWidgetItem(QString::fromUtf8(volume.fileSystemType())));
			storageTable_->setItem(row, 3, new QTableWidgetItem(formatByteCount(total)));
			storageTable_->setItem(row, 4, new QTableWidgetItem(formatByteCount(total - available)));
			storageTable_->setItem(row, 5, new QTableWidgetItem(formatByteCount(available)));
			auto *bar = new QProgressBar(storageTable_);
			bar->setRange(0, 100);
			bar->setValue(static_cast<int>((total - available) * 100 / total));
			storageTable_->setCellWidget(row, 6, bar);
		}
	}

	void refreshNetwork() {
		const QList<QByteArray> rows = monitorFile(QStringLiteral("/proc/net/dev")).split('\n').mid(2);
		networkTable_->setRowCount(0);
		QHash<QString, quint64> current;
		for (const QByteArray &row : rows) {
			const int colon = row.indexOf(':');
			if (colon < 0) {
				continue;
			}
			const QString name = QString::fromUtf8(row.left(colon).trimmed());
			const QList<QByteArray> fields = row.mid(colon + 1).simplified().split(' ');
			if (fields.size() < 16) {
				continue;
			}
			const quint64 rx = fields[0].toULongLong();
			const quint64 tx = fields[8].toULongLong();
			const QString rxKey = name + QStringLiteral(":rx");
			const QString txKey = name + QStringLiteral(":tx");
			const double seconds = qMax(1, timer_->interval()) / 1000.0;
			const double rxRate = networkTimes_.contains(rxKey) ? (rx - networkTimes_.value(rxKey)) / seconds : 0;
			const double txRate = networkTimes_.contains(txKey) ? (tx - networkTimes_.value(txKey)) / seconds : 0;
			current.insert(rxKey, rx);
			current.insert(txKey, tx);
			const int index = networkTable_->rowCount();
			networkTable_->insertRow(index);
			networkTable_->setItem(index, 0, new QTableWidgetItem(name));
			networkTable_->setItem(index, 1, new QTableWidgetItem(formatByteCount(rx)));
			networkTable_->setItem(index, 2, new QTableWidgetItem(QString::number(rxRate / 1024.0, 'f', 1)));
			networkTable_->setItem(index, 3, new QTableWidgetItem(formatByteCount(tx)));
			networkTable_->setItem(index, 4, new QTableWidgetItem(QString::number(txRate / 1024.0, 'f', 1)));
			networkTable_->setItem(index, 5, new QTableWidgetItem(QStringLiteral("%1 / %2")
			    .arg(fields[1].toULongLong()).arg(fields[9].toULongLong())));
			networkTable_->setItem(index, 6, new QTableWidgetItem(QStringLiteral("%1 / %2")
			    .arg(fields[2].toULongLong()).arg(fields[10].toULongLong())));
		}
		networkTimes_ = current;
	}
};


static void settingsStartupMark(const char *phase) {
	if (std::getenv("SYNAPSE_PI_WINDOW_TIMING")) {
		std::fprintf(stderr, "SETTINGS_PHASE pid=%ld phase=%s time_us=%lld\n",
		             static_cast<long>(getpid()), phase, startupMicros(true));
	}
}

// Все команды выполняет владелец сеанса. Не блокировать цикл событий Qt.
template<class Callback>
static void audioCommand(QObject *parent, const QStringList &args, Callback done) {
    auto *cmd = new QProcess(parent);
    // A short-lived pactl can exit before Qt drains the entire pipe.
    // Use a private file for metadata only. Never store audio here.
    auto *output = new QTemporaryFile(cmd);
    if (!output->open()) {
        cmd->deleteLater();
        return done(false, QByteArray());
    }
    cmd->setStandardOutputFile(output->fileName());
    QObject::connect(cmd, &QProcess::finished, parent, [cmd, output, done](int code, QProcess::ExitStatus status) {
        cmd->deleteLater();
        done(!code && status == QProcess::NormalExit, output->readAll().trimmed());
    });
    QObject::connect(cmd, &QProcess::errorOccurred, parent, [cmd, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            cmd->deleteLater();
            done(false, QByteArray());
        }
    });
    QTimer::singleShot(2500, cmd, [cmd] { if (cmd->state() != QProcess::NotRunning) cmd->kill(); });
    cmd->start("/usr/bin/pactl", args);
}

static void watchUsbAudio(QObject *owner, QByteArray path, QByteArray name, bool output, int channels) {
    const QByteArray module = output ? "module-pipe-sink" : "module-pipe-source";
    const QByteArray option = (output ? "sink_name=" : "source_name=") + name;
    const QByteArray file = "file=" + path;
    auto *timer = new QTimer(owner);
    QObject::connect(timer, &QTimer::timeout, timer, [=, known = false, present = false, skip = 0]() mutable {
        int fd = ::open(path.constData(), (output ? O_WRONLY : O_RDONLY) | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd >= 0) ::close(fd);
        if (known && present == (fd >= 0) && (!present || skip-- > 0)) return;
        present = fd >= 0;
        skip = 4;
        timer->stop();
        auto finish = [timer, &known](bool ok, const QByteArray &) {
            known = ok;
            timer->start(ok ? 2000 : 5000);
        };
        audioCommand(timer, {"list", "short", "modules"}, [=](bool ok, const QByteArray &list) {
            if (!ok) return finish(false, {});
            for (const auto &row : list.split('\n')) {
                const auto cols = row.split('\t');
                if (cols.size() < 3 || cols[1] != module ||
                    !cols[2].split(' ').contains(option) ||
                    !cols[2].split(' ').contains(file)) continue;
                if (!present) return audioCommand(timer, {"unload-module", QString::number(cols[0].toUInt())}, finish);
                return finish(true, {});
            }
            if (!present) return finish(true, {});
            audioCommand(timer, {"load-module", QString::fromLatin1(module), QString::fromLatin1(option),
                         QString::fromLatin1(file), name == "hollyland" ? "format=s24le" : "format=s16le",
                         "rate=48000", "channels=" + QString::number(channels)},
                [=](bool loaded, const QByteArray &) {
                    if (!loaded) return finish(false, {});
                    const QSettings prefs("SynapseOS", "Desktop");
                    const auto key = output ? "playback/sink" : "recording/source";
                    const auto preferred = prefs.value(key, output ? "" : "hollyland").toByteArray();
                    if (preferred != name) return finish(true, {});
                    audioCommand(timer, {output ? "set-default-sink" : "set-default-source",
                                         QString::fromLatin1(name)}, finish);
                });
        });
    });
    timer->start(2000);
}

static void addRecordingInputs(QWidget *page, QFormLayout *form) {
    auto *inputs = new QComboBox(page);
    auto *test = new QPushButton(QStringLiteral("Проверить уровень"), page);
    test->setCheckable(true);
    test->setEnabled(false);
    auto *bar = new QProgressBar(page);
    bar->setValue(0);
    auto *row = new QHBoxLayout;
    row->addWidget(test);
    row->addWidget(bar);
    auto *info = new QLabel(page);
    info->setWordWrap(true);
    form->addRow(QStringLiteral("Вход для записи"), inputs);
    form->addRow(row);
    form->addRow(info);
    auto *meter = new QProcess(page);
    // Keep PCM in a bounded pipe. Sample at 20 Hz instead of driving the
    // event loop on every audio packet.
    auto *reader = new QFile(page);
    auto *writer = new QFile(page);
    auto *sample = new QTimer(page);
    QObject::connect(sample, &QTimer::timeout, page, [=] {
        if (!page->isVisible()) { test->setChecked(false); return; }
        unsigned char data[16384];
        int peak = 0;
        for (int pass = 0; pass < 4; ++pass) {
            ssize_t n = ::read(reader->handle(), data, sizeof(data));
            if (n <= 0) break;
            for (ssize_t i = 1; i < n; i += 2)
                peak = qMax(peak, qAbs(int(qint16(data[i-1] | (data[i] << 8)))));
        }
        bar->setValue((peak * 100 + 16384) / 32768);
    });
    QObject::connect(test, &QPushButton::toggled, page, [=](bool on) {
        test->setText(on ? QStringLiteral("Остановить") : QStringLiteral("Проверить уровень"));
        bar->setValue(0);
        if (!on) {
            sample->stop();
            if (meter->state() != QProcess::NotRunning) {
                test->setEnabled(false);
                meter->kill();
            }
            return;
        }
        int fds[2];
        if (::pipe2(fds, O_CLOEXEC) < 0) {
            test->setChecked(false);
            info->setText(QStringLiteral("Не удалось создать канал записи"));
            return;
        }
        if (::fcntl(fds[0], F_SETFL, O_NONBLOCK) < 0 ||
            !reader->open(fds[0], QIODevice::ReadOnly, QFileDevice::AutoCloseHandle) ||
            !writer->open(fds[1], QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
            if (reader->isOpen()) reader->close(); else ::close(fds[0]);
            ::close(fds[1]);
            test->setChecked(false);
            return;
        }
        meter->setProcessChannelMode(QProcess::ForwardedChannels);
        meter->setChildProcessModifier([fd = fds[1]] {
            if (::dup2(fd, STDOUT_FILENO) < 0) ::_exit(126);
        });
        meter->start("/usr/bin/parec", {"--raw", "--device=" + inputs->currentData().toString(),
                     "--format=s16le", "--channels=2", "--rate=48000", "--latency-msec=50"});
        if (test->isChecked()) sample->start(50);
    });
    auto finished = [=] {
        writer->close();
        reader->close();
        if (test->isChecked()) info->setText(QStringLiteral("Не удалось прочитать вход"));
        test->setChecked(false);
        test->setEnabled(inputs->currentIndex() >= 0);
    };
    QObject::connect(meter, &QProcess::finished, page, finished);
    QObject::connect(meter, &QProcess::errorOccurred, page, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) finished();
    });
    QObject::connect(inputs, &QComboBox::activated, page, [=](int index) {
        test->setChecked(false);
        const auto name = inputs->itemData(index).toString();
        audioCommand(page, {"set-default-source", name}, [=](bool ok, const QByteArray &) {
            if (ok) QSettings("SynapseOS", "Desktop").setValue("recording/source", name);
            info->setText(ok ? QStringLiteral("Выбрано для новых записей") : QStringLiteral("Не удалось выбрать вход"));
        });
    });
    auto *refresh = new QTimer(page);
    QObject::connect(refresh, &QTimer::timeout, page, [=] {
        if (!page->isVisible()) { test->setChecked(false); return; }
        refresh->stop();
        audioCommand(page, {"list", "short", "sources"}, [=](bool ok, const QByteArray &list) {
            QStringList names;
            if (ok) for (const auto &line : list.split('\n')) {
                auto name = line.split('\t').value(1);
                if (!name.isEmpty()) names << QString::fromUtf8(name);
            }
            auto update = [=](bool valid, const QByteArray &selected) {
                refresh->start(1500);
                if (inputs->view()->isVisible()) return;
                if (!valid && inputs->count() && test->isChecked()) return;
                const auto previous = inputs->currentData().toString();
                if (previous != QString::fromUtf8(selected) || !names.contains(previous)) test->setChecked(false);
                bool changed = inputs->count() != names.size();
                for (int i = 0; !changed && i < inputs->count(); ++i)
                    changed = names[i] != inputs->itemData(i).toString();
                if (changed) {
                    inputs->clear();
                    for (const auto &name : names)
                    inputs->addItem(name == "hollyland" ? QStringLiteral("Микрофон Hollyland USB") :
                        name == "vault_mic" ? QStringLiteral("Микрофон гарнитуры Vault") :
                        name == "vault.monitor" ? QStringLiteral("Звук наушников Vault (Monitor)") :
                        name == "oss_output.dsp.monitor" ? QStringLiteral("Системный звук (Monitor)") : name, name);
                }
                inputs->setCurrentIndex(valid ? names.indexOf(QString::fromUtf8(selected)) : -1);
                test->setEnabled(inputs->currentIndex() >= 0);
                if (names.isEmpty()) info->setText(ok ? QStringLiteral("Нет входов") : QStringLiteral("Сервер записи недоступен"));
                else if (previous.isEmpty()) info->setText(QStringLiteral("Monitor записывает воспроизведение PulseAudio."));
            };
            if (names.isEmpty()) return update(false, {});
            audioCommand(page, {"get-default-source"}, update);
        });
    });
    refresh->start(400);
}

class SettingsWindow final : public QMainWindow {
public:
	// Построить графические разделы поверх существующей программы settings
	explicit SettingsWindow(const QString &subsystem = {}) {
		settingsStartupMark("constructor");
		setWindowTitle(QStringLiteral("Настройки SynapseOS"));
		setWindowIcon(QIcon(QStringLiteral("/usr/share/weston/settings-icon.png")));
		settingsStartupMark("window-icon");
		resize(1040, 680);
		setMinimumSize(760, 480);
		if (auto *screen = QGuiApplication::primaryScreen()) {
			auto fit = [this](const QRect &area) {
				if (!isMaximized() && area.isValid())
					resize(size().boundedTo(QSize(area.width(), area.height()-32)));
			};
			connect(screen,&QScreen::availableGeometryChanged,this,fit);
			fit(screen->availableGeometry());
		}

		auto *content = new QWidget(this);
		auto *layout = new QHBoxLayout(content);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(0);
		auto *sidebar = new QWidget(content);
		sidebar->setObjectName(QStringLiteral("settingsSidebar"));
		sidebar->setFixedWidth(QSettings(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"))
		    .value(QStringLiteral("appearance/sidebar-width"), 250).toInt());
		auto *sideLayout = new QVBoxLayout(sidebar);
		sideLayout->setContentsMargins(14, 14, 10, 14);
		sideLayout->setSpacing(10);
		auto *search = new QLineEdit(sidebar);
		search->setPlaceholderText(QStringLiteral("Поиск..."));
		settingsStartupMark("search-created");
		auto *clearSearch = search->addAction(QIcon(QStringLiteral("/usr/share/weston/sign_close.png")),
		    QLineEdit::TrailingPosition);
		clearSearch->setText(QStringLiteral("Очистить поиск"));
		clearSearch->setVisible(false);
		connect(clearSearch, &QAction::triggered, search, &QLineEdit::clear);
		connect(search, &QLineEdit::textChanged, clearSearch,
		    [clearSearch](const QString &text) { clearSearch->setVisible(!text.isEmpty()); });
		settingsStartupMark("search-action");
		sideLayout->addWidget(search);
		sections_ = new QListWidget(sidebar);
		sections_->setObjectName(QStringLiteral("settingsSections"));
		sections_->setAccessibleName(QStringLiteral("Разделы настроек"));
		sections_->setUniformItemSizes(true);
		sideLayout->addWidget(sections_, 1);
		layout->addWidget(sidebar);
		tabs_ = new QTabWidget(content);
		tabs_->setObjectName(QStringLiteral("settingsPages"));
		auto *tabs = tabs_;
		tabs->tabBar()->hide();
		layout->addWidget(tabs, 1);
		setCentralWidget(content);
		settingsStartupMark("layout");
		addOverviewPage(tabs);
		settingsStartupMark("overview");
		addDisplayPage(tabs);
		settingsStartupMark("display");
		addOnDemand(tabs, QStringLiteral("Оформление"), &SettingsWindow::buildAppearancePage);
		addOnDemand(tabs, QStringLiteral("Уведомления"), &SettingsWindow::buildNotificationsPage);
		addOnDemand(tabs, QStringLiteral("Терминал"), &SettingsWindow::buildTerminalPage);
		addOnDemand(tabs, QStringLiteral("Система"), &SettingsWindow::buildSystemPage);
		addOnDemand(tabs, QStringLiteral("Пользователи"), &SettingsWindow::buildUsersPage);
		addOnDemand(tabs, QStringLiteral("Память"), &SettingsWindow::buildMemoryPage);
		addOnDemand(tabs, QStringLiteral("Дата и время"), &SettingsWindow::buildDateTimePage);
		addOnDemand(tabs, QStringLiteral("Обновления"), &SettingsWindow::buildUpdatesPage);
		addOnDemand(tabs, QStringLiteral("Synapse Plus"), &SettingsWindow::buildPlusPage);
		addOnDemand(tabs, QStringLiteral("Службы"), &SettingsWindow::buildServicesPage);
		addOnDemand(tabs, QStringLiteral("Приватность"), &SettingsWindow::buildPrivacyPage);
		addOnDemand(tabs, QStringLiteral("Platform Magic"), &SettingsWindow::buildPlatformMagicPage);
		settingsStartupMark("before-subsystems");
		discoverSubsystems(tabs, subsystem);
		settingsStartupMark("after-subsystems");
		addOnDemand(tabs, QStringLiteral("Сеть"), &SettingsWindow::buildNetworkPage);
		addOnDemand(tabs, QStringLiteral("Локальная сеть"), &SettingsWindow::buildLanPage);
		addWifiPage(tabs);
		addOnDemand(tabs, QStringLiteral("Bluetooth"), &SettingsWindow::buildBluetoothPage);
		addOnDemand(tabs, QStringLiteral("Электропитание"), &SettingsWindow::buildPowerPage);
		addOnDemand(tabs, QStringLiteral("Звук"), &SettingsWindow::buildSoundPage);
		addOnDemand(tabs, QStringLiteral("Отчёт"), &SettingsWindow::buildReportPage);
		addOnDemand(tabs, QStringLiteral("О системе"), &SettingsWindow::buildAboutPage);
		if (!subsystem.isEmpty()) {
			const QString section = subsystem == QStringLiteral("Экран") ?
			    QStringLiteral("Экран и графика") : subsystem;
			for (int index = 0; index < tabs_->count(); ++index) {
				if (tabs_->widget(index)->objectName() == section ||
				    tabs_->tabText(index) == section) {
					tabs_->setCurrentIndex(index);
					break;
				}
			}
		}
		settingsStartupMark("before-sidebar");
		QString currentGroup;
		for (int index = 0; index < tabs->count(); ++index) {
			const QString group = sectionGroup(tabs->tabText(index));
			if (group != currentGroup) {
				currentGroup = group;
				addSectionGroup(group);
			}
			addSectionItem(tabs->tabText(index), index);
		}
		settingsStartupMark("after-sidebar");
		filterSections(QString());
		for (int row = 0; row < sections_->count(); ++row) {
			if (sections_->item(row)->data(Qt::UserRole).toInt() == tabs->currentIndex() &&
			    sections_->item(row)->flags() & Qt::ItemIsEnabled) {
				sections_->setCurrentRow(row);
				break;
			}
		}
		connect(sections_, &QListWidget::currentRowChanged, tabs, [this](int row) {
			auto *item = sections_->item(row);
			if (item && item->flags() & Qt::ItemIsEnabled) {
				tabs_->setCurrentIndex(item->data(Qt::UserRole).toInt());
			}
		});
		connect(tabs, &QTabWidget::currentChanged, this, [this](int index) {
			for (int row = 0; row < sections_->count(); ++row) {
				auto *item = sections_->item(row);
				if ((item->flags() & Qt::ItemIsEnabled) && item->data(Qt::UserRole).toInt() == index) {
					sections_->setCurrentRow(row);
					break;
				}
			}
		});
		connect(search, &QLineEdit::textChanged, this, &SettingsWindow::filterSections);
	}

	// Открыть все вкладки при самопроверке, включая те, что создаются при первом переходе
	bool ready() const {
		auto *tabs = tabs_;
		if (!tabs || !tabs->count()) {
			return false;
		}
		for (int index = 0; index < tabs->count(); ++index) {
			tabs->setCurrentIndex(index);
			if (!tabs->widget(index)->layout() && !tabs->widget(index)->property("settingsBuilt").toBool()) {
				return false;
			}
		}
		return QFileInfo(QStringLiteral("/bin/settings")).isExecutable() &&
		       !readSetting(QStringLiteral("Display.Resolution")).isEmpty();
	}

private:
	QTabWidget *tabs_ = nullptr;
	QListWidget *sections_ = nullptr;

	// Назначить разделу одну из постоянных групп боковой панели
	static QString sectionGroup(const QString &title) {
		if (title == QStringLiteral("Главная")) {
			return QStringLiteral("Начало");
		}
		if (title == QStringLiteral("Сеть") || title == QStringLiteral("Wi-Fi") ||
		    title == QStringLiteral("Локальная сеть") || title == QStringLiteral("Bluetooth")) {
			return QStringLiteral("Сеть и связь");
		}
		if (title == QStringLiteral("Электропитание") || title == QStringLiteral("Звук")) {
			return QStringLiteral("Оборудование");
		}
		if (title == QStringLiteral("Platform Magic") || title == QStringLiteral("POSIX") ||
		    title == QStringLiteral("Android") ||
		    title == QStringLiteral("WinAPI") || title == QStringLiteral("DOS")) {
			return QStringLiteral("Подсистемы");
		}
		if (title == QStringLiteral("О системе") || title == QStringLiteral("Отчёт")) {
			return QStringLiteral("Сведения и диагностика");
		}
		if (title == QStringLiteral("Экран и графика") || title == QStringLiteral("Оформление") ||
		    title == QStringLiteral("Уведомления") || title == QStringLiteral("Терминал")) {
			return QStringLiteral("Рабочий стол");
		}
		return QStringLiteral("Система");
	}

	// Добавить заголовок группы, который нельзя выбрать как страницу
	void addSectionGroup(const QString &title) {
		auto *item = new QListWidgetItem(title, sections_);
		item->setFlags(Qt::NoItemFlags);
		item->setData(Qt::UserRole, -1);
		item->setData(Qt::UserRole + 1, true);
		QFont font = item->font();
		font.setBold(true);
		item->setFont(font);
		item->setSizeHint(QSize(0, 38));
	}

	// Добавить обычную страницу с индексом в общем стеке
	void addSectionItem(const QString &title, int index) {
		auto *item = new QListWidgetItem(QStringLiteral("  ") + title, sections_);
		item->setData(Qt::UserRole, index);
		item->setData(Qt::UserRole + 1, false);
		item->setSizeHint(QSize(0, 38));
	}

	// Оставить только подходящие страницы и заголовки непустых групп
	void filterSections(const QString &needle) {
		const QString query = needle.trimmed();
		for (int row = 0; row < sections_->count(); ++row) {
			auto *item = sections_->item(row);
			if (!item->data(Qt::UserRole + 1).toBool()) {
				item->setHidden(!query.isEmpty() && !item->text().contains(query, Qt::CaseInsensitive));
			}
		}
		for (int row = 0; row < sections_->count(); ++row) {
			auto *group = sections_->item(row);
			if (!group->data(Qt::UserRole + 1).toBool()) {
				continue;
			}
			bool visible = false;
			for (int next = row + 1; next < sections_->count() &&
			     !sections_->item(next)->data(Qt::UserRole + 1).toBool(); ++next) {
				visible |= !sections_->item(next)->isHidden();
			}
			group->setHidden(!visible);
		}
	}

	// Показать основные задачи без технических параметров
	void addOverviewPage(QTabWidget *tabs) {
		auto *page = new QWidget(tabs);
		auto *layout = new QVBoxLayout(page);
		layout->setContentsMargins(24, 20, 24, 24);
		layout->setSpacing(12);
		auto *heading = new QLabel(QStringLiteral("Настройки SynapseOS"), page);
		QFont font = heading->font();
		font.setPointSize(font.pointSize() + 6);
		font.setBold(true);
		heading->setFont(font);
		layout->addWidget(heading);
		auto *hint = new QLabel(QStringLiteral("Выберите, что хотите настроить"), page);
		layout->addWidget(hint);
		auto *grid = new QGridLayout();
		grid->setSpacing(12);
		const struct {
			const char *title;
			const char *description;
			const char *target;
		} shortcuts[] = {
			{"Оформление", "Тема, обои и размер текста", "Оформление"},
			{"Экран и графика", "Разрешение и частота кадров", "Экран и графика"},
			{"Сеть", "Подключение к интернету", "Сеть"},
			{"Звук", "Устройства и громкость", "Звук"},
			{"Пользователи", "Учётные записи и вход", "Пользователи"},
			{"Подсистемы", "Platform Magic, POSIX, Android, WinAPI, DOS", "Platform Magic"},
		};
		for (int index = 0; index < static_cast<int>(std::size(shortcuts)); ++index) {
			const QString title = QString::fromUtf8(shortcuts[index].title);
			const QString target = QString::fromUtf8(shortcuts[index].target);
			auto *button = new QPushButton(title + QLatin1Char('\n') +
			    QString::fromUtf8(shortcuts[index].description), page);
			button->setMinimumHeight(80);
			button->setStyleSheet(QStringLiteral("text-align: left; padding: 14px;"));
			grid->addWidget(button, index / 2, index % 2);
			connect(button, &QPushButton::clicked, tabs, [tabs, target]() {
				for (int tab = 0; tab < tabs->count(); ++tab) {
					if (tabs->tabText(tab) == target) {
						tabs->setCurrentIndex(tab);
						return;
					}
				}
			});
		}
		layout->addLayout(grid);
		layout->addStretch();
		tabs->addTab(page, QStringLiteral("Главная"));
	}

	// Прочитать настройки вкладки один раз при первом переходе на неё
	void addOnDemand(QTabWidget *tabs, const QString &title, void (SettingsWindow::*build)(QWidget *)) {
		auto *page = new QWidget;
		auto *scroll = new QScrollArea(tabs);
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		scroll->setWidget(page);
		const int index = tabs->addTab(scroll, title);
		connect(tabs, &QTabWidget::currentChanged, page, [this, page, scroll, index, title, build](int current) {
			if (current == index && !page->layout()) {
				(this->*build)(page);
				page->layout()->setContentsMargins(24, 20, 24, 24);
				page->layout()->setSpacing(12);
				auto *heading = new QLabel(title, page);
				QFont font = heading->font();
				font.setPointSize(font.pointSize() + 6);
				font.setBold(true);
				heading->setFont(font);
				if (auto *box = qobject_cast<QBoxLayout *>(page->layout())) {
					box->insertWidget(0, heading);
				} else if (auto *form = qobject_cast<QFormLayout *>(page->layout())) {
					form->insertRow(0, heading);
				}
				scroll->setProperty("settingsBuilt", true);
			}
		});
	}

	// Настроить оболочку, шрифт и дополнительные консоли
	void buildTerminalPage(QWidget *page) {
		auto *form = new QFormLayout(page);
		auto *shell = new QComboBox(page);
		shell->addItems({QStringLiteral("/bin/zsh"), QStringLiteral("/bin/bash"), QStringLiteral("/bin/sh")});
		shell->setCurrentText(readSetting(QStringLiteral("Boot.DefaultShell")));
		form->addRow(QStringLiteral("Оболочка по умолчанию"), shell);

		auto *font = new QComboBox(page);
		static const char *fonts[] = {"dejavu-mono", "terminus", "hack", "noto-mono", "liberation-mono", "ubuntu-mono"};
		static const char *names[] = {"DejaVu Sans Mono", "Terminus", "Hack", "Noto Mono", "Liberation Mono", "Ubuntu Mono"};
		const QString current = readSetting(QStringLiteral("Terminal.Font"));
		for (int index = 0; index < 6; ++index) {
			const QString path = QStringLiteral("/assets/fonts/") + fonts[index] + ".psf";
			font->addItem(QString::fromUtf8(names[index]), path);
			if (path == current) {
				font->setCurrentIndex(index);
			}
		}
		form->addRow(QStringLiteral("Шрифт консоли"), font);

		auto *serial = new QComboBox(page);
		serial->addItems({QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2")});
		serial->setCurrentText(readSetting(QStringLiteral("Terminal.SerialConsoles")));
		form->addRow(QStringLiteral("Консоли на COM-портах"), serial);

		auto *apply = new QPushButton(QStringLiteral("Сохранить настройки терминала"), page);
		form->addRow(apply);
		connect(apply, &QPushButton::clicked, page, [=]() {
			if (!writeSetting(page, QStringLiteral("Boot.DefaultShell"), shell->currentText()) ||
			    !writeSetting(page, QStringLiteral("Terminal.Font"), font->currentData().toString()) ||
			    !writeSetting(page, QStringLiteral("Terminal.SerialConsoles"), serial->currentText())) {
				return;
			}
		});
	}

	// Настроить часовой пояс, сетевое и ручное время
	void buildDateTimePage(QWidget *page) {
		auto *form = new QFormLayout(page);
		auto *zone = new QComboBox(page);
		static const char *zones[] = {"UTC", "Europe/Moscow", "Europe/London", "Europe/Berlin",
		                              "Asia/Yekaterinburg", "Asia/Novosibirsk", "Asia/Vladivostok",
		                              "Asia/Tokyo", "America/New_York", "America/Los_Angeles"};
		zone->addItems(QStringList(std::begin(zones), std::end(zones)));
		zone->setCurrentText(readSetting(QStringLiteral("System.Timezone")));
		form->addRow(QStringLiteral("Часовой пояс"), zone);

		auto *manual = new QDateTimeEdit(QDateTime::currentDateTime(), page);
		manual->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
		manual->setCalendarPopup(true);
		form->addRow(QStringLiteral("Дата и время"), manual);
		auto *applyTime = new QPushButton(QStringLiteral("Применить дату, время и пояс"), page);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		form->addRow(applyTime);
		form->addRow(status);

		auto *ntp = new QPushButton(QStringLiteral("Синхронизировать по NTP"), page);
		form->addRow(ntp);
		connect(applyTime, &QPushButton::clicked, page, [=]() {
			if (!writeSetting(page, QStringLiteral("System.Timezone"), zone->currentText())) {
				return;
			}
			const qint64 seconds = manual->dateTime().toSecsSinceEpoch();
			QString output;
			if (!runPrivileged(page, QStringLiteral("/bin/clock-settime"), {QString::number(seconds)}, {}, output)) {
				status->setText(output.isEmpty() ? QStringLiteral("Время не изменено") : output);
				return;
			}
			status->setText(output.isEmpty() ? QStringLiteral("Дата, время и часовой пояс сохранены") : output);
		});
		connect(ntp, &QPushButton::clicked, page, [=]() {
			PrivilegedCommand prepared;
			if (!preparePrivileged(page, QStringLiteral("/bin/ntpdate"), {}, {}, prepared)) {
				status->setText(QStringLiteral("Синхронизация отменена"));
				return;
			}
			auto *job = new QProcess(page);
			job->setProcessChannelMode(QProcess::MergedChannels);
			ntp->setEnabled(false);
			status->setText(QStringLiteral("Синхронизация с pool.ntp.org..."));
			connect(job, &QProcess::finished, page, [=](int code, QProcess::ExitStatus result) {
				ntp->setEnabled(true);
				if (code == 0 && result == QProcess::NormalExit) {
					writeSetting(page, QStringLiteral("System.Timezone"), zone->currentText());
					manual->setDateTime(QDateTime::currentDateTime());
				}
				const QString output = QString::fromUtf8(job->readAllStandardOutput()).trimmed();
				status->setText(code == 0 && result == QProcess::NormalExit ?
				                (output.isEmpty() ? QStringLiteral("Время синхронизировано") : output) : output);
				job->deleteLater();
			});
			connect(job, &QProcess::errorOccurred, page, [=](QProcess::ProcessError error) {
				if (error == QProcess::FailedToStart) {
					ntp->setEnabled(true);
					status->setText(job->errorString());
					job->deleteLater();
				}
			});
			connect(job, &QProcess::started, page, [job, prepared]() mutable {
				job->write(prepared.input);
				job->closeWriteChannel();
				prepared.input.fill(0);
			});
			job->start(prepared.program, prepared.arguments);
		});
	}

	// Управлять проверкой и установкой системных обновлений
	void buildUpdatesPage(QWidget *page) {
		auto *form = new QFormLayout(page);
		auto *check = new QCheckBox(QStringLiteral("Проверять обновления при запуске"), page);
		check->setChecked(readSetting(QStringLiteral("Setup.CheckUpdates")) != QStringLiteral("0"));
		form->addRow(check);
		auto *update = new QPushButton(QStringLiteral("Проверить и установить обновления"), page);
		auto *store = new QPushButton(QStringLiteral("Открыть магазин программ"), page);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		form->addRow(update);
		form->addRow(store);
		form->addRow(status);
		connect(check, &QCheckBox::toggled, page, [=](bool enabled) {
			writeSetting(page, QStringLiteral("Setup.CheckUpdates"), enabled ? QStringLiteral("1") : QStringLiteral("0"));
		});
		connect(store, &QPushButton::clicked, page, [=]() {
			QProcess::startDetached(QStringLiteral("/bin/synapse-store"), {});
		});
		connect(update, &QPushButton::clicked, page, [=]() {
			PrivilegedCommand prepared;
			if (!preparePrivileged(page, QStringLiteral("/bin/setup"), {QStringLiteral("auto")}, {}, prepared)) {
				status->setText(QStringLiteral("Обновление отменено"));
				return;
			}
			auto *job = new QProcess(page);
			job->setProcessChannelMode(QProcess::MergedChannels);
			update->setEnabled(false);
			status->setText(QStringLiteral("Выполняется setup auto..."));
			connect(job, &QProcess::finished, page, [=](int code, QProcess::ExitStatus result) {
				update->setEnabled(true);
				const QString output = QString::fromUtf8(job->readAllStandardOutput()).trimmed();
				status->setText(code == 0 && result == QProcess::NormalExit ?
				                QStringLiteral("Обновление завершено") : output.right(1200));
				job->deleteLater();
			});
			connect(job, &QProcess::errorOccurred, page, [=](QProcess::ProcessError error) {
				if (error == QProcess::FailedToStart) {
					update->setEnabled(true);
					status->setText(job->errorString());
					job->deleteLater();
				}
			});
			connect(job, &QProcess::started, page, [job, prepared]() mutable {
				job->write(prepared.input);
				job->closeWriteChannel();
				prepared.input.fill(0);
			});
			job->start(prepared.program, prepared.arguments);
		});
	}

	// Показать параметры телеметрии и состояние согласия отдельно от служб
	void buildPrivacyPage(QWidget *page) {
		auto *form = new QFormLayout(page);
		auto *enabled = new QCheckBox(QStringLiteral("Отправлять диагностические данные"), page);
		enabled->setChecked(readSetting(QStringLiteral("stats.stats")) == QStringLiteral("1"));
		form->addRow(enabled);
		auto *interval = new QSpinBox(page);
		interval->setRange(60, 86400);
		interval->setSuffix(QStringLiteral(" с"));
		interval->setValue(readSetting(QStringLiteral("stats.statsDelay")).toInt());
		form->addRow(QStringLiteral("Интервал отчётов"), interval);
		auto *apply = new QPushButton(QStringLiteral("Сохранить параметры отправки"), page);
		auto *consent = new QPushButton(QStringLiteral("Показать состояние согласия"), page);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		status->setTextInteractionFlags(Qt::TextSelectableByMouse);
		form->addRow(apply);
		form->addRow(consent);
		form->addRow(status);
		connect(apply, &QPushButton::clicked, page, [=]() {
			if (!writeSetting(page, QStringLiteral("stats.stats"), enabled->isChecked() ? QStringLiteral("1") : QStringLiteral("0")) ||
			    !writeSetting(page, QStringLiteral("stats.statsDelay"), QString::number(interval->value()))) {
				return;
			}
			status->setText(QStringLiteral("Параметры сохранены"));
		});
		connect(consent, &QPushButton::clicked, page, [=]() {
			auto *job = new QProcess(page);
			job->setProcessChannelMode(QProcess::MergedChannels);
			connect(job, &QProcess::finished, page, [=](int, QProcess::ExitStatus) {
				status->setText(QString::fromUtf8(job->readAllStandardOutput()).trimmed());
				job->deleteLater();
			});
			job->start(QStringLiteral("/bin/stats"), {QStringLiteral("--consent-status")});
		});
	}

	// Настроить локальный центр уведомлений рабочего стола
	void buildNotificationsPage(QWidget *page) {
		auto *form = new QFormLayout(page);
		QSettings preferences(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
		auto *enabled = new QCheckBox(QStringLiteral("Показывать уведомления на рабочем столе"), page);
		auto *quiet = new QCheckBox(QStringLiteral("Режим «Не беспокоить»"), page);
		auto *updates = new QCheckBox(QStringLiteral("Сообщать о доступных обновлениях"), page);
		auto *duration = new QSpinBox(page);
		enabled->setChecked(preferences.value(QStringLiteral("notifications/enabled"), true).toBool());
		quiet->setChecked(preferences.value(QStringLiteral("notifications/quiet"), false).toBool());
		updates->setChecked(preferences.value(QStringLiteral("notifications/updates"), true).toBool());
		duration->setRange(3, 30);
		duration->setSuffix(QStringLiteral(" с"));
		duration->setValue(preferences.value(QStringLiteral("notifications/duration"), 7).toInt());
		form->addRow(enabled);
		form->addRow(quiet);
		form->addRow(updates);
		form->addRow(QStringLiteral("Время показа"), duration);
		auto *test = new QPushButton(QStringLiteral("Показать пробное уведомление"), page);
		form->addRow(test);
		auto *clear = new QPushButton(QStringLiteral("Очистить историю"), page);
		form->addRow(clear);
		auto *history = new QListWidget(page);
		history->setMaximumHeight(170);
		history->setAlternatingRowColors(true);
		auto refreshHistory = [=]() {
			history->clear();
			const QStringList entries = QSettings(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"))
			    .value(QStringLiteral("notifications/history")).toStringList();
			history->addItems(entries.first(qMin(10, entries.size())));
		};
		refreshHistory();
		form->addRow(QStringLiteral("Последние события"), history);
		auto *note = new QLabel(QStringLiteral(
		    "Системный монитор и проверка обновлений используют эти параметры. Режим «Не беспокоить» сохраняет события в журнале настроек"), page);
		note->setWordWrap(true);
		form->addRow(note);
		auto save = [=]() {
			QSettings values(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
			values.setValue(QStringLiteral("notifications/enabled"), enabled->isChecked());
			values.setValue(QStringLiteral("notifications/quiet"), quiet->isChecked());
			values.setValue(QStringLiteral("notifications/updates"), updates->isChecked());
			values.setValue(QStringLiteral("notifications/duration"), duration->value());
		};
		connect(enabled, &QCheckBox::toggled, page, save);
		connect(quiet, &QCheckBox::toggled, page, save);
		connect(updates, &QCheckBox::toggled, page, save);
		connect(duration, &QSpinBox::valueChanged, page, save);
		connect(test, &QPushButton::clicked, page, [=]() {
			save();
			auto request = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
			    QStringLiteral("/org/freedesktop/Notifications"), QStringLiteral("org.freedesktop.Notifications"),
			    QStringLiteral("Notify"));
			request.setArguments({QStringLiteral("synapse-settings"), 0U, QString(),
			    QStringLiteral("Настройки SynapseOS"), QStringLiteral("Системные уведомления работают"),
			    QStringList(), QVariantMap(), -1});
			const QDBusMessage reply = QDBusConnection::sessionBus().call(request, QDBus::Block, 3000);
			if (reply.type() != QDBusMessage::ReplyMessage) {
				note->setText(reply.errorMessage());
			}
			refreshHistory();
		});
		connect(clear, &QPushButton::clicked, page, [=]() {
			QSettings(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"))
			    .setValue(QStringLiteral("notifications/history"), QStringList());
			refreshHistory();
		});
	}

	// Управлять аккаунтом и приватным каталогом Synapse Plus
	void buildPlusPage(QWidget *page) {
		auto *layout = new QVBoxLayout(page);
		auto *title = new QLabel(QStringLiteral("Подписка и пакеты Synapse Plus"), page);
		QFont font = title->font();
		font.setPointSize(font.pointSize() + 3);
		font.setBold(true);
		title->setFont(font);
		layout->addWidget(title);
		auto *description = new QLabel(QStringLiteral(
		    "Plus открывает приватный каталог пакетов и ранний доступ. Установленные программы сохраняются после отключения или окончания подписки"), page);
		description->setWordWrap(true);
		layout->addWidget(description);
		auto *status = new QPlainTextEdit(page);
		status->setReadOnly(true);
		status->setMaximumHeight(150);
		layout->addWidget(status);
		auto *login = new QPushButton(QStringLiteral("Войти по одноразовому коду"), page);
		auto *check = new QPushButton(QStringLiteral("Проверить состояние"), page);
		auto *enable = new QPushButton(QStringLiteral("Включить каталог Plus"), page);
		auto *disable = new QPushButton(QStringLiteral("Отключить каталог Plus"), page);
		auto *logout = new QPushButton(QStringLiteral("Выйти из аккаунта"), page);
		auto *store = new QPushButton(QStringLiteral("Открыть каталог в магазине"), page);
		for (auto *button : {login, check, enable, disable, logout, store}) {
			layout->addWidget(button);
		}
		layout->addStretch();
		const bool administrator = geteuid() == 0;
		const bool available = QFileInfo(QStringLiteral("/bin/setup")).isExecutable();
		for (auto *button : {login, check, enable, disable, logout}) {
			button->setEnabled(available);
		}
		if (!administrator) {
			status->setPlainText(QStringLiteral("Для управления Plus нужны права администратора"));
		}
		auto run = [=](const QStringList &arguments, const QByteArray &secret = QByteArray()) {
			PrivilegedCommand prepared;
			if (!preparePrivileged(page, QStringLiteral("/bin/setup"), arguments, secret, prepared)) {
				status->setPlainText(QStringLiteral("Операция отменена"));
				return;
			}
			auto *job = new QProcess(page);
			job->setProcessChannelMode(QProcess::MergedChannels);
			for (auto *button : {login, check, enable, disable, logout}) {
				button->setEnabled(false);
			}
			status->setPlainText(QStringLiteral("Выполняется setup %1…").arg(arguments.join(QLatin1Char(' '))));
			connect(job, &QProcess::started, page, [job, prepared]() mutable {
				if (!prepared.input.isEmpty()) {
					job->write(prepared.input);
					prepared.input.fill(0);
				}
				job->closeWriteChannel();
			});
			connect(job, &QProcess::finished, page, [=](int code, QProcess::ExitStatus result) {
				const QString output = QString::fromUtf8(job->readAllStandardOutput()).trimmed();
				status->setPlainText(output + (code == 0 && result == QProcess::NormalExit ?
				    QString() : QStringLiteral("\nКод ошибки: %1").arg(code)));
				for (auto *button : {login, check, enable, disable, logout}) {
					button->setEnabled(true);
				}
				job->deleteLater();
			});
			connect(job, &QProcess::errorOccurred, page, [=](QProcess::ProcessError error) {
				if (error == QProcess::FailedToStart) {
					status->setPlainText(job->errorString());
					for (auto *button : {login, check, enable, disable, logout}) {
						button->setEnabled(true);
					}
					job->deleteLater();
				}
			});
			job->start(prepared.program, prepared.arguments);
		};
		connect(check, &QPushButton::clicked, page, [=]() { run({QStringLiteral("auth"), QStringLiteral("status")}); });
		connect(enable, &QPushButton::clicked, page, [=]() {
			bool accepted = false;
			QString key = QInputDialog::getText(page, QStringLiteral("Ключ Synapse Plus"),
			    QStringLiteral("43-значный ключ доступа из кабинета"), QLineEdit::Password, QString(), &accepted);
			key = key.trimmed();
			if (!accepted) {
				return;
			}
			if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_-]{43}$")).match(key).hasMatch()) {
				QMessageBox::warning(page, QStringLiteral("Synapse Plus"), QStringLiteral("Неверный формат ключа"));
				key.fill(QChar(0));
				return;
			}
			const QByteArray secret = key.toUtf8();
			key.fill(QChar(0));
			run({QStringLiteral("plus"), QStringLiteral("enable")}, secret);
		});
		connect(disable, &QPushButton::clicked, page, [=]() { run({QStringLiteral("plus"), QStringLiteral("disable")}); });
		connect(logout, &QPushButton::clicked, page, [=]() {
			if (QMessageBox::question(page, QStringLiteral("Synapse Plus"),
			    QStringLiteral("Отозвать сессию setup на этом компьютере?")) == QMessageBox::Yes) {
				run({QStringLiteral("auth"), QStringLiteral("logout")});
			}
		});
		connect(login, &QPushButton::clicked, page, [=]() {
			bool accepted = false;
			QString code = QInputDialog::getText(page, QStringLiteral("Вход в Synapse Plus"),
			    QStringLiteral("12-значный код из https://synapseos.ru/lk/devices"), QLineEdit::Password,
			    QString(), &accepted);
			code = code.trimmed();
			if (!accepted) {
				return;
			}
			if (!QRegularExpression(QStringLiteral("^[0-9]{12}$")).match(code).hasMatch()) {
				QMessageBox::warning(page, QStringLiteral("Synapse Plus"), QStringLiteral("Код должен содержать 12 цифр"));
				code.fill(QChar(0));
				return;
			}
			const QByteArray secret = code.toUtf8();
			code.fill(QChar(0));
			run({QStringLiteral("auth")}, secret);
		});
		connect(store, &QPushButton::clicked, page, []() {
			QProcess::startDetached(QStringLiteral("/bin/synapse-store"), {});
		});
		if (administrator) {
			run({QStringLiteral("auth"), QStringLiteral("status")});
		}
	}

	// Показать локальные учётные записи и вызвать безопасные системные утилиты
	void buildUsersPage(QWidget *page) {
		auto *layout = new QVBoxLayout(page);
		auto *table = new QTableWidget(page);
		table->setColumnCount(5);
		table->setHorizontalHeaderLabels({QStringLiteral("Пользователь"), QStringLiteral("UID"),
		    QStringLiteral("GID"), QStringLiteral("Домашний каталог"), QStringLiteral("Оболочка")});
		table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
		table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
		table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
		table->verticalHeader()->hide();
		table->setSelectionBehavior(QAbstractItemView::SelectRows);
		table->setSelectionMode(QAbstractItemView::SingleSelection);
		table->setEditTriggers(QAbstractItemView::NoEditTriggers);
		layout->addWidget(table, 1);
		auto *create = new QPushButton(QStringLiteral("Создать пользователя"), page);
		auto *password = new QPushButton(QStringLiteral("Изменить пароль"), page);
		auto *shell = new QPushButton(QStringLiteral("Изменить оболочку"), page);
		auto *buttons = new QHBoxLayout();
		buttons->addWidget(create);
		buttons->addWidget(password);
		buttons->addWidget(shell);
		buttons->addStretch();
		layout->addLayout(buttons);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		layout->addWidget(status);
		auto refresh = [=]() {
			table->setRowCount(0);
			setpwent();
			while (passwd *entry = getpwent()) {
				const int row = table->rowCount();
				table->insertRow(row);
				auto *name = new QTableWidgetItem(QString::fromUtf8(entry->pw_name));
				name->setData(Qt::UserRole, name->text());
				table->setItem(row, 0, name);
				table->setItem(row, 1, new QTableWidgetItem(QString::number(entry->pw_uid)));
				table->setItem(row, 2, new QTableWidgetItem(QString::number(entry->pw_gid)));
				table->setItem(row, 3, new QTableWidgetItem(QString::fromUtf8(entry->pw_dir)));
				table->setItem(row, 4, new QTableWidgetItem(QString::fromUtf8(entry->pw_shell)));
			}
			endpwent();
			status->setText(QStringLiteral("Для изменения учётных записей нужны права администратора"));
		};
		auto selected = [=]() -> QString {
			auto *item = table->currentItem();
			return item ? table->item(table->currentRow(), 0)->data(Qt::UserRole).toString() : QString();
		};
		auto setPassword = [=](const QString &name, const QString &value) {
			QByteArray secret = value.toUtf8() + "\n";
			QString output;
			const bool okay = runPrivileged(page, QStringLiteral("/bin/passwd"),
			    {QStringLiteral("--stdin"), name}, secret, output);
			secret.fill(0);
			if (!okay) {
				QMessageBox::warning(page, QStringLiteral("Учётные записи"), output);
			}
			return okay;
		};
		connect(create, &QPushButton::clicked, page, [=]() {
			QDialog dialog(page);
			dialog.setWindowTitle(QStringLiteral("Новый пользователь"));
			auto *form = new QFormLayout(&dialog);
			auto *name = new QLineEdit(&dialog);
			auto *secret = new QLineEdit(&dialog);
			auto *confirmation = new QLineEdit(&dialog);
			auto *loginShell = new QComboBox(&dialog);
			secret->setEchoMode(QLineEdit::Password);
			confirmation->setEchoMode(QLineEdit::Password);
			loginShell->addItems({QStringLiteral("/bin/zsh"), QStringLiteral("/bin/bash"), QStringLiteral("/bin/sh")});
			form->addRow(QStringLiteral("Имя"), name);
			form->addRow(QStringLiteral("Пароль"), secret);
			form->addRow(QStringLiteral("Повтор пароля"), confirmation);
			form->addRow(QStringLiteral("Оболочка"), loginShell);
			auto *accept = new QPushButton(QStringLiteral("Создать"), &dialog);
			form->addRow(accept);
			connect(accept, &QPushButton::clicked, &dialog, [&]() {
				const QString user = name->text().trimmed();
				if (!QRegularExpression(QStringLiteral("^[a-zA-Z][a-zA-Z0-9_-]{0,31}$")).match(user).hasMatch()) {
					QMessageBox::warning(&dialog, QStringLiteral("Пользователь"), QStringLiteral("Недопустимое имя пользователя"));
					return;
				}
				if (secret->text().size() < 8 || secret->text() != confirmation->text()) {
					QMessageBox::warning(&dialog, QStringLiteral("Пользователь"),
					    QStringLiteral("Пароли должны совпадать и содержать не менее 8 символов"));
					return;
				}
				QString output;
				if (!runPrivileged(&dialog, QStringLiteral("/bin/useradd"),
				    {QStringLiteral("-m"), QStringLiteral("-s"), loginShell->currentText(), user}, {}, output)) {
					QMessageBox::warning(&dialog, QStringLiteral("Пользователь"), output);
					return;
				}
				if (!setPassword(user, secret->text())) {
					return;
				}
				dialog.accept();
				refresh();
			});
			dialog.exec();
		});
		connect(password, &QPushButton::clicked, page, [=]() {
			const QString user = selected();
			if (user.isEmpty()) {
				return;
			}
			bool accepted = false;
			QString value = QInputDialog::getText(page, QStringLiteral("Новый пароль"),
			    QStringLiteral("Пароль для %1, минимум 8 символов").arg(user), QLineEdit::Password,
			    QString(), &accepted);
			if (accepted && value.size() >= 8 && setPassword(user, value)) {
				status->setText(QStringLiteral("Пароль пользователя %1 изменён").arg(user));
			} else if (accepted && value.size() < 8) {
				QMessageBox::warning(page, QStringLiteral("Пароль"), QStringLiteral("Пароль слишком короткий"));
			}
			value.fill(QChar(0));
		});
		connect(shell, &QPushButton::clicked, page, [=]() {
			const QString user = selected();
			if (user.isEmpty()) {
				return;
			}
			bool accepted = false;
			const QString value = QInputDialog::getItem(page, QStringLiteral("Оболочка"),
			    QStringLiteral("Оболочка для %1").arg(user),
			    {QStringLiteral("/bin/zsh"), QStringLiteral("/bin/bash"), QStringLiteral("/bin/sh")}, 0,
			    false, &accepted);
			if (!accepted) {
				return;
			}
			QString output;
			if (!runPrivileged(page, QStringLiteral("/bin/usermod"), {QStringLiteral("-s"), value, user}, {}, output)) {
				QMessageBox::warning(page, QStringLiteral("Оболочка"), output);
			}
			refresh();
		});
		create->setEnabled(QFileInfo(QStringLiteral("/bin/useradd")).isExecutable());
		password->setEnabled(QFileInfo(QStringLiteral("/bin/passwd")).isExecutable());
		shell->setEnabled(QFileInfo(QStringLiteral("/bin/usermod")).isExecutable());
		refresh();
	}

	// Управлять выделением памяти для всех программ нового сеанса
	void buildMemoryPage(QWidget *page) {
		auto *layout = new QVBoxLayout(page);
		auto *details = new QTableWidget(page);
		details->setColumnCount(2);
		details->setHorizontalHeaderLabels({QStringLiteral("Состав памяти"), QStringLiteral("Размер")});
		details->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
		details->verticalHeader()->hide();
		details->setEditTriggers(QAbstractItemView::NoEditTriggers);
		details->setMaximumHeight(285);
		layout->addWidget(details);
		auto *bar = new QProgressBar(page);
		bar->setRange(0, 100);
		layout->addWidget(bar);
		auto refresh = [=]() {
			const QList<QPair<QByteArray, QString>> names = {
			    {"MemTotal:", QStringLiteral("Всего ОЗУ")}, {"MemAvailable:", QStringLiteral("Доступно программам")},
			    {"MemFree:", QStringLiteral("Свободно без учёта кэша")}, {"UserAnon:", QStringLiteral("Анонимная память процессов")},
			    {"Cached:", QStringLiteral("Файловый кэш")}, {"Shmem:", QStringLiteral("Разделяемая память")},
			    {"KernelHeap:", QStringLiteral("Куча ядра")}, {"PageTables:", QStringLiteral("Таблицы страниц")},
			    {"Drivers:", QStringLiteral("Драйверы")}, {"OtherUsed:", QStringLiteral("Прочее использование")},
			    {"SwapTotal:", QStringLiteral("Swap всего")}, {"SwapFree:", QStringLiteral("Swap свободно")}
			};
			QHash<QByteArray, qulonglong> values;
			for (const QByteArray &line : readReport(QStringLiteral("/proc/meminfo")).split('\n')) {
				const QList<QByteArray> fields = line.simplified().split(' ');
				if (fields.size() >= 2) {
					values.insert(fields[0], fields[1].toULongLong());
				}
			}
			details->setRowCount(names.size());
			for (int row = 0; row < names.size(); ++row) {
				details->setItem(row, 0, new QTableWidgetItem(names[row].second));
				details->setItem(row, 1, new QTableWidgetItem(QStringLiteral("%1 МиБ").arg(values[names[row].first] / 1024)));
			}
			const qulonglong total = values["MemTotal:"];
			const qulonglong available = values["MemAvailable:"];
			bar->setValue(total ? static_cast<int>((total - available) * 100 / total) : 0);
			bar->setFormat(QStringLiteral("Занято %1 МиБ из %2 МиБ").arg((total - available) / 1024).arg(total / 1024));
		};

		const posix_profile profile = read_posix_profile(QFile::encodeName(QDir::homePath()).constData());
		auto *form = new QFormLayout();
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		auto *mode = new QComboBox(page);
		mode->addItem(QStringLiteral("Ленивое выделение при первом обращении к странице"), 0);
		mode->addItem(QStringLiteral("Предварительное выделение всего отображения"), 1);
		mode->setCurrentIndex(profile.populate ? 1 : 0);
		form->addRow(QStringLiteral("Выделение памяти в системе"), mode);
		auto *limit = new QSpinBox(page);
		limit->setRange(0, 1048576);
		limit->setSpecialValueText(QStringLiteral("Без отдельного ограничения"));
		limit->setSuffix(QStringLiteral(" МиБ"));
		limit->setValue(static_cast<int>(profile.memory_mib));
		form->addRow(QStringLiteral("Адресное пространство на процесс"), limit);
		auto *stack = new QSpinBox(page);
		stack->setRange(0, 4096);
		stack->setSpecialValueText(QStringLiteral("Наследовать системный предел"));
		stack->setSuffix(QStringLiteral(" МиБ"));
		stack->setValue(static_cast<int>(profile.stack_mib));
		form->addRow(QStringLiteral("Стек на процесс"), stack);
		layout->addLayout(form);
		auto *note = new QLabel(QStringLiteral(
		    "Эти параметры наследуют все программы нового графического сеанса. RSS процессов не складывается с общей ОЗУ напрямую, поскольку включает общие библиотеки и файловые страницы"), page);
		note->setWordWrap(true);
		layout->addWidget(note);

		auto *swap = new QGroupBox(QStringLiteral("Подкачка"), page);
		auto *swapForm = new QFormLayout(swap);
		auto *swapType = new QComboBox(swap);
		swapType->addItems({QStringLiteral("Отключена"), QStringLiteral("Файл"), QStringLiteral("Раздел")});
		swapType->setEnabled(false);
		swapForm->addRow(QStringLiteral("Тип"), swapType);
		auto *swapSize = new QSpinBox(swap);
		swapSize->setRange(128, 1048576);
		swapSize->setSuffix(QStringLiteral(" МиБ"));
		swapSize->setEnabled(false);
		swapForm->addRow(QStringLiteral("Размер"), swapSize);
		auto *swapReason = new QLabel(QStringLiteral("Ядро пока не предоставляет backend swap, поэтому параметры доступны только для просмотра"), swap);
		swapReason->setWordWrap(true);
		swapForm->addRow(swapReason);
		layout->addWidget(swap);

		auto *apply = new QPushButton(QStringLiteral("Сохранить для всех программ следующего сеанса"), page);
		auto *refreshButton = new QPushButton(QStringLiteral("Обновить показания"), page);
		layout->addWidget(apply);
		layout->addWidget(refreshButton);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		layout->addWidget(status);
		layout->addStretch();
		connect(refreshButton, &QPushButton::clicked, page, refresh);
		connect(apply, &QPushButton::clicked, page, [=]() {
			char path[128];
			posix_profile_path(path);
			QSaveFile file(QString::fromLatin1(path));
			const QByteArray data = "mask=" + QByteArray::number(profile.mask) + "\nfiles=" +
			    QByteArray::number(profile.files) + "\nmemory=" + QByteArray::number(limit->value()) +
			    "\npopulate=" + QByteArray::number(mode->currentData().toInt()) + "\nnice=" +
			    QByteArray::number(profile.nice) + "\nstack=" + QByteArray::number(stack->value()) + "\n";
			if (!file.open(QIODevice::WriteOnly) ||
			    !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
			    file.write(data) != data.size() || !file.commit()) {
				status->setText(QStringLiteral("Не удалось сохранить параметры памяти"));
				return;
			}
			status->setText(QStringLiteral("Настройки памяти сохранены для всего следующего графического сеанса"));
		});
		refresh();
	}

	// Собрать подробный локальный отчёт без паролей и ключей доступа
	void buildReportPage(QWidget *page) {
		auto *layout = new QVBoxLayout(page);
		auto *description = new QLabel(QStringLiteral(
		    "Отчёт содержит оборудование, состояние памяти и подсистем, файловые системы и установленные пакеты. Пароли, ключи Plus и токены не включаются"), page);
		description->setWordWrap(true);
		layout->addWidget(description);
		auto *logs = new QCheckBox(QStringLiteral("Добавить последние строки системных журналов"), page);
		layout->addWidget(logs);
		auto *preview = new QPlainTextEdit(page);
		preview->setReadOnly(true);
		layout->addWidget(preview, 1);
		auto *generate = new QPushButton(QStringLiteral("Сформировать отчёт"), page);
		auto *save = new QPushButton(QStringLiteral("Сохранить в домашний каталог"), page);
		auto *open = new QPushButton(QStringLiteral("Открыть каталог отчётов"), page);
		auto *row = new QHBoxLayout();
		row->addWidget(generate);
		row->addWidget(save);
		row->addWidget(open);
		layout->addLayout(row);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		layout->addWidget(status);
		auto redacted = [](const QByteArray &input) {
			QStringList output;
			for (const QByteArray &line : input.split('\n')) {
				const QString text = QString::fromUtf8(line);
				if (text.contains(QStringLiteral("password"), Qt::CaseInsensitive) ||
				    text.contains(QStringLiteral("token"), Qt::CaseInsensitive) ||
				    text.contains(QStringLiteral("secret"), Qt::CaseInsensitive)) {
					continue;
				}
				output.append(text);
			}
			return output.join(QLatin1Char('\n'));
		};
		auto collect = [=]() {
			QStringList report;
			report << QStringLiteral("Диагностический отчёт SynapseOS")
			       << QDateTime::currentDateTime().toString(Qt::ISODate)
			       << QSysInfo::prettyProductName() << QSysInfo::currentCpuArchitecture();
			for (const QString &path : {QStringLiteral("/proc/version"), QStringLiteral("/proc/cpuinfo"),
			     QStringLiteral("/proc/meminfo"), QStringLiteral("/proc/power-profile"),
			     QStringLiteral("/proc/power"), QStringLiteral("/proc/media"),
			     QStringLiteral("/proc/storage"), QStringLiteral("/proc/thermal"),
			     QStringLiteral("/synapse/subsys/android/enabled"),
			     QStringLiteral("/synapse/subsys/android/api-profile")}) {
				const QByteArray data = readReport(path);
				if (!data.isEmpty()) {
					report << QString() << QStringLiteral("=== %1 ===").arg(path) << QString::fromUtf8(data).trimmed();
				}
			}
			report << QString() << QStringLiteral("=== Файловые системы ===");
			for (const QStorageInfo &volume : QStorageInfo::mountedVolumes()) {
				if (!volume.isReady() || (volume.isReadOnly() && !volume.isRoot())) {
					continue;
				}
				report << QStringLiteral("%1: %2, %3, свободно %4 МиБ из %5 МиБ")
				    .arg(volume.rootPath(), QString::fromUtf8(volume.fileSystemType()),
				         QString::fromUtf8(volume.device()))
				    .arg(volume.bytesAvailable() / 1048576).arg(volume.bytesTotal() / 1048576);
			}
			QProcess packages;
			packages.start(QStringLiteral("/bin/setup"), {QStringLiteral("ls"), QStringLiteral("-i")});
			if (packages.waitForFinished(8000)) {
				report << QString() << QStringLiteral("=== Установленные пакеты ===")
				       << redacted(packages.readAllStandardOutput());
			}
			const QByteArray settings = readReport(QStringLiteral("/etc/settings.ini"));
			if (!settings.isEmpty()) {
				report << QString() << QStringLiteral("=== Настройки без секретов ===") << redacted(settings);
			}
			if (logs->isChecked()) {
				const QDir directory(QStringLiteral("/var/log"));
				const auto entries = directory.entryInfoList({QStringLiteral("*.log")}, QDir::Files, QDir::Name);
				for (const QFileInfo &entry : entries.first(qMin(12, entries.size()))) {
					QFile file(entry.absoluteFilePath());
					if (file.open(QIODevice::ReadOnly)) {
						report << QString() << QStringLiteral("=== %1 ===").arg(entry.fileName())
						       << redacted(file.read(65536));
					}
				}
			}
			return report.join(QLatin1Char('\n'));
		};
		connect(generate, &QPushButton::clicked, page, [=]() {
			preview->setPlainText(collect());
			save->setEnabled(true);
			status->setText(QStringLiteral("Отчёт сформирован локально и никуда не отправлен"));
		});
		connect(save, &QPushButton::clicked, page, [=]() {
			if (preview->toPlainText().isEmpty()) {
				preview->setPlainText(collect());
			}
			const QString directory = QDir::homePath() + QStringLiteral("/Documents/SynapseOS Reports");
			if (!QDir().mkpath(directory)) {
				status->setText(QStringLiteral("Не удалось создать каталог отчётов"));
				return;
			}
			const QString path = directory + QStringLiteral("/report-%1.txt")
			    .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
			QSaveFile file(path);
			const QByteArray data = preview->toPlainText().toUtf8();
			if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
				status->setText(file.errorString());
				return;
			}
			status->setText(QStringLiteral("Сохранено: %1").arg(path));
		});
		connect(open, &QPushButton::clicked, page, []() {
			QProcess::startDetached(QStringLiteral("/bin/synapse-files"),
			    {QDir::homePath() + QStringLiteral("/Documents/SynapseOS Reports")});
		});
		save->setEnabled(false);
	}

	// Прочитать выбранную тему из пользовательского или системного файла Labwc
	QString currentTheme() const {
		return desktopTheme();
	}

	// Найти композитор по его исполняемому файлу при запуске настроек вне сеанса
	static QString runningLabwcPid() {
		const QDir proc(QStringLiteral("/proc"));
		for (const QString &entry : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			bool number = false;
			entry.toInt(&number);
			if (number && QFileInfo(QStringLiteral("/proc/%1/exe").arg(entry)).symLinkTarget() ==
			    QStringLiteral("/usr/libexec/labwc/labwc")) {
				return entry;
			}
		}
		return QString();
	}

	// Записать личную тему и попросить Labwc перечитать настройки
	bool applyTheme(const QString &name) {
		bool known = false;
		for (const auto &theme : desktopThemes) {
			known |= name == QLatin1String(theme.name);
		}
		if (!known) {
			return false;
		}

		if (name.startsWith(QStringLiteral("Synapse-")) || name == QStringLiteral("synapse-classic")) {
			const auto &spec = desktopThemeSpec(name);
			const QString directory = QDir::homePath() + QStringLiteral("/.config/labwc/themes/") +
			    name + QStringLiteral("/openbox-3");
			if (!QDir().mkpath(directory)) {
				return false;
			}
			QSettings preferences(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
			auto configured = [&preferences](const QString &key, const char *fallback) {
				const QString value = preferences.value(QStringLiteral("appearance/") + key,
				    QString::fromLatin1(fallback)).toString();
				return QColor(value).isValid() ? QColor(value).name() : QString::fromLatin1(fallback);
			};
			const QString background = configured(QStringLiteral("background"), spec.background);
			const QString base = configured(QStringLiteral("base"), spec.base);
			const QString surface = configured(QStringLiteral("surface"), spec.surface);
			const QString foreground = configured(QStringLiteral("foreground"), spec.foreground);
			const QString accent = configured(QStringLiteral("accent"), spec.accent);
			const QByteArray themeData = QStringLiteral(
			    "border.width: 1\nwindow.active.border.color: %5\nwindow.inactive.border.color: %3\n"
			    "window.active.title.bg.color: %1\nwindow.inactive.title.bg.color: %2\n"
			    "window.*.title.bg: Solid\nwindow.active.label.text.color: %4\n"
			    "window.inactive.label.text.color: #63717d\nwindow.label.text.justify: left\n"
			    "window.button.width: 30\nwindow.button.height: 30\nwindow.button.spacing: 3\n"
			    "window.button.hover.bg.color: %5\nwindow.button.hover.bg.corner-radius: 0\n"
			    "window.active.button.unpressed.image.color: %4\nwindow.inactive.button.unpressed.image.color: #63717d\n"
			    "menu.border.width: 1\nmenu.border.color: %5\nmenu.items.bg.color: %2\n"
			    "menu.items.text.color: %4\nmenu.items.active.bg.color: %5\nmenu.items.active.text.color: #ffffff\n"
			    "menu.title.bg.color: %1\nmenu.title.text.color: %4\nosd.bg.color: %2\n"
			    "osd.border.color: %5\nosd.label.text.color: %4\n")
			    .arg(background, base, surface, foreground, accent).toUtf8();
			QSaveFile themeFile(directory + QStringLiteral("/themerc"));
			if (!themeFile.open(QIODevice::WriteOnly) || themeFile.write(themeData) != themeData.size() ||
			    !themeFile.commit()) {
				return false;
			}
		}

		const QString userPath = QDir::homePath() + QStringLiteral("/.config/labwc/rc.xml");
		const QString sourcePath = QFileInfo::exists(userPath) ? userPath :
		                           QStringLiteral("/etc/xdg/labwc/rc.xml");
		QFile source(sourcePath);
		if (!source.open(QIODevice::ReadOnly | QIODevice::Text)) {
			return false;
		}

		QString config = QString::fromUtf8(source.readAll());
		const qsizetype theme = config.indexOf(QStringLiteral("<theme>"));
		const qsizetype start = config.indexOf(QStringLiteral("<name>"), theme);
		const qsizetype end = config.indexOf(QStringLiteral("</name>"), start);
		if (theme < 0 || start < 0 || end < 0) {
			return false;
		}

		config.replace(start + 6, end - start - 6, name);
		if (!QDir().mkpath(QFileInfo(userPath).absolutePath())) {
			return false;
		}

		QSaveFile target(userPath);
		if (!target.open(QIODevice::WriteOnly | QIODevice::Text)) {
			return false;
		}

		const QByteArray data = config.toUtf8();
		if (target.write(data) != data.size() || !target.commit()) {
			return false;
		}

		QProcess refresh;
		auto environment = QProcessEnvironment::systemEnvironment();
		if (!environment.contains(QStringLiteral("LABWC_PID")) && !runningLabwcPid().isEmpty()) {
			environment.insert(QStringLiteral("LABWC_PID"), runningLabwcPid());
		}
		if (!environment.contains(QStringLiteral("WAYLAND_DISPLAY"))) {
			environment.insert(QStringLiteral("WAYLAND_DISPLAY"), QStringLiteral("wayland-0"));
		}
		refresh.setProcessEnvironment(environment);
		refresh.start(QStringLiteral("/bin/labwc"), {QStringLiteral("--reconfigure")});
		if (!refresh.waitForFinished(5000) || refresh.exitCode() != 0) {
			return false;
		}

		applyDesktopPalette(name);
		return true;
	}

	// Показать текущий профиль ядра и сохранить выбор для следующих загрузок
	void buildPowerPage(QWidget *page) {
		auto *form = new QFormLayout(page);
		auto *choice = new QComboBox(page);
		choice->addItem(QStringLiteral("Сбалансированный"), QStringLiteral("balanced"));
		choice->addItem(QStringLiteral("Экономия энергии"), QStringLiteral("powersave"));
		choice->addItem(QStringLiteral("Производительность"), QStringLiteral("performance"));
		choice->addItem(QStringLiteral("Управление прошивкой"), QStringLiteral("firmware"));
		form->addRow(QStringLiteral("Профиль процессора"), choice);
		auto *apply = new QPushButton(QStringLiteral("Применить и сохранить"), page);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		form->addRow(apply);
		form->addRow(status);
		auto refresh = [=]() {
			QFile report(QStringLiteral("/proc/power-profile"));
			QByteArray current, backend;
			if (report.open(QIODevice::ReadOnly)) {
				for (const auto &field : report.read(512).simplified().split(' ')) {
					if (field.startsWith("profile=")) current = field.mid(8);
					if (field.startsWith("backend=")) backend = field.mid(8);
				}
			}
			if (current.isEmpty()) {
				current = readSetting(QStringLiteral("Power.Profile")).toLatin1();
			}
			const bool supported = !backend.isEmpty() && backend != "unavailable";
			choice->setProperty("powerSupported", supported);
			choice->setCurrentIndex(qMax(0, choice->findData(QString::fromLatin1(current))));
			status->setText(supported ? QStringLiteral("Текущий драйвер: %1").arg(QString::fromLatin1(backend)) :
			    QStringLiteral("Аппаратный драйвер недоступен. Выбор сохраняется и будет применён при появлении поддержки"));
			return current;
		};
		refresh();
		connect(apply, &QPushButton::clicked, this, [=, this]() {
			const QByteArray value = choice->currentData().toByteArray();
			const QByteArray before = refresh();
			QString output;
			if (choice->property("powerSupported").toBool() &&
			    !runPrivileged(page, QStringLiteral("/bin/tee"), {QStringLiteral("/proc/power-profile")}, value, output)) {
				status->setText(QStringLiteral("Не удалось применить профиль: %1").arg(output));
				return;
			}
			if (!writeSetting(page, QStringLiteral("Power.Profile"), QString::fromLatin1(value)) &&
			    !before.isEmpty() && choice->property("powerSupported").toBool()) {
				runPrivileged(page, QStringLiteral("/bin/tee"), {QStringLiteral("/proc/power-profile")}, before, output);
				return;
			}
			refresh();
			status->setText(status->text() + QStringLiteral("\nПрофиль %1 сохранён").arg(choice->currentText()));
		});
	}

	// Настроить и переносить оформление всех штатных программ
	void buildAppearancePage(QWidget *page) {
		auto *layout = new QVBoxLayout(page);
		auto *intro = new QLabel(QStringLiteral("Выберите тему, размер текста и обои для рабочего стола"), page);
		intro->setWordWrap(true);
		layout->addWidget(intro);
		auto *basic = new QFormLayout();
		basic->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		layout->addLayout(basic);
		auto *advanced = new QWidget(page);
		auto *form = new QFormLayout(advanced);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		auto *theme = new QComboBox(page);
		for (const auto &item : desktopThemes) {
			theme->addItem(QString::fromUtf8(item.label), QLatin1String(item.name));
		}
		const int selectedTheme = theme->findData(currentTheme());
		theme->setCurrentIndex(selectedTheme < 0 ? 0 : selectedTheme);
		theme->setMaximumWidth(420);
		basic->addRow(QStringLiteral("Тема"), theme);
		QSettings preferences(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
		const auto spec = desktopThemeSpec(theme->currentData().toString());

		auto *fontFamily = new QFontComboBox(page);
		fontFamily->setCurrentFont(QFont(preferences.value(QStringLiteral("appearance/font-family"),
		    QStringLiteral("DejaVu Sans Mono")).toString()));
		form->addRow(QStringLiteral("Шрифт интерфейса"), fontFamily);
		auto *fontSize = new QSpinBox(page);
		fontSize->setRange(8, 24);
		fontSize->setSuffix(QStringLiteral(" пт"));
		fontSize->setValue(preferences.value(QStringLiteral("appearance/font-size"), 10).toInt());
		fontSize->setMaximumWidth(160);
		basic->addRow(QStringLiteral("Размер текста"), fontSize);
		auto *padding = new QSpinBox(page);
		padding->setRange(2, 16);
		padding->setSuffix(QStringLiteral(" пикс."));
		padding->setValue(preferences.value(QStringLiteral("appearance/padding"), 6).toInt());
		form->addRow(QStringLiteral("Внутренние отступы"), padding);
		auto *sidebar = new QSpinBox(page);
		sidebar->setRange(180, 380);
		sidebar->setSuffix(QStringLiteral(" пикс."));
		sidebar->setValue(preferences.value(QStringLiteral("appearance/sidebar-width"), 250).toInt());
		form->addRow(QStringLiteral("Ширина списка разделов"), sidebar);
		auto *panelHeight = new QSpinBox(page);
		panelHeight->setRange(32, 96);
		panelHeight->setSuffix(QStringLiteral(" пикс."));
		panelHeight->setValue(preferences.value(QStringLiteral("appearance/panel-height"), 44).toInt());
		panelHeight->setToolTip(QStringLiteral("Новая высота применяется после перезапуска нижней панели"));
		form->addRow(QStringLiteral("Высота нижней панели"), panelHeight);

		const QStringList colorKeys = {QStringLiteral("background"), QStringLiteral("base"),
		    QStringLiteral("surface"), QStringLiteral("foreground"), QStringLiteral("accent")};
		const QStringList colorNames = {QStringLiteral("Фон окна"), QStringLiteral("Фон полей"),
		    QStringLiteral("Фон кнопок"), QStringLiteral("Основной текст"), QStringLiteral("Акцентный цвет")};
		const QStringList defaults = {QString::fromLatin1(spec.background), QString::fromLatin1(spec.base),
		    QString::fromLatin1(spec.surface), QString::fromLatin1(spec.foreground), QString::fromLatin1(spec.accent)};
		QList<QPushButton *> colors;
		for (int index = 0; index < colorKeys.size(); ++index) {
			auto *button = new QPushButton(page);
			button->setProperty("color", preferences.value(QStringLiteral("appearance/") + colorKeys[index],
			    defaults[index]).toString());
			button->setText(button->property("color").toString());
			form->addRow(colorNames[index], button);
			colors.append(button);
			connect(button, &QPushButton::clicked, page, [page, button]() {
				const QColor selected = QColorDialog::getColor(QColor(button->property("color").toString()), page);
				if (selected.isValid()) {
					button->setProperty("color", selected.name());
					button->setText(selected.name());
				}
			});
		}
		connect(theme, &QComboBox::currentIndexChanged, page, [=](int) {
			const QString name = theme->currentData().toString();
			const auto selected = desktopThemeSpec(name);
			const QStringList values = {QString::fromLatin1(selected.background), QString::fromLatin1(selected.base),
			    QString::fromLatin1(selected.surface), QString::fromLatin1(selected.foreground),
			    QString::fromLatin1(selected.accent)};
			for (int index = 0; index < colors.size(); ++index) {
				colors[index]->setProperty("color", values[index]);
				colors[index]->setText(values[index]);
			}
		});

		auto *wallpaper = new QComboBox(page);
		wallpaper->addItem(QStringLiteral("Тёмный фон SynapseOS"),
		    QStringLiteral("/usr/share/backgrounds/synapse/Desktop-dark.png"));
		wallpaper->addItem(QStringLiteral("Светлый фон SynapseOS"),
		    QStringLiteral("/usr/share/backgrounds/synapse/Desktop-light.png"));
		QString selectedWallpaper = theme->currentData().toString() == QStringLiteral("synapse-classic") ?
		    QStringLiteral("/usr/share/backgrounds/synapse/Desktop-light.png") :
		    QStringLiteral("/usr/share/backgrounds/synapse/Desktop-dark.png");
		QFile wallpaperConfig(QDir::homePath() + QStringLiteral("/.config/synapse/wallpaper"));
		if (wallpaperConfig.open(QIODevice::ReadOnly | QIODevice::Text)) {
			const QString configured = QString::fromUtf8(wallpaperConfig.readLine()).trimmed();
			if (wallpaper->findData(configured) >= 0) {
				selectedWallpaper = configured;
			}
		}
		wallpaper->setCurrentIndex(wallpaper->findData(selectedWallpaper));
		connect(theme, &QComboBox::currentIndexChanged, wallpaper, [theme, wallpaper](int) {
			wallpaper->setCurrentIndex(desktopThemeSpec(theme->currentData().toString()).light ? 1 : 0);
		});
		wallpaper->setMaximumWidth(420);
		basic->addRow(QStringLiteral("Обои"), wallpaper);
		auto *preview = new QLabel(page);
		preview->setFixedSize(362, 204);
		preview->setFrameShape(QFrame::Box);
		preview->setLineWidth(1);
		preview->setAlignment(Qt::AlignCenter);
		layout->addWidget(preview, 0, Qt::AlignLeft);
		auto updatePreview = [=]() {
			preview->setPixmap(QPixmap(wallpaper->currentData().toString()).scaled(360, 202,
			    Qt::KeepAspectRatio, Qt::SmoothTransformation));
		};
		connect(wallpaper, &QComboBox::currentIndexChanged, page, updatePreview);
		updatePreview();
		auto *advancedToggle = new QToolButton(page);
		advancedToggle->setText(QStringLiteral("Дополнительные параметры"));
		advancedToggle->setCheckable(true);
		advancedToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		advancedToggle->setArrowType(Qt::RightArrow);
		layout->addWidget(advancedToggle, 0, Qt::AlignLeft);
		layout->addWidget(advanced);
		advanced->hide();
		connect(advancedToggle, &QToolButton::toggled, advanced, [advanced, advancedToggle](bool open) {
			advanced->setVisible(open);
			advancedToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
		});

		auto *apply = new QPushButton(QStringLiteral("Применить оформление"), page);
		apply->setMaximumWidth(240);
		auto *save = new QPushButton(QStringLiteral("Экспортировать тему в файл…"), page);
		auto *load = new QPushButton(QStringLiteral("Импортировать тему из файла…"), page);
		form->addRow(save);
		form->addRow(load);
		layout->addWidget(apply, 0, Qt::AlignLeft);
		auto *status = new QLabel(page);
		status->setWordWrap(true);
		layout->addWidget(status);
		layout->addStretch();

		auto saveValues = [=](QSettings &target) {
			target.setValue(QStringLiteral("theme"), theme->currentData().toString());
			target.setValue(QStringLiteral("font-family"), fontFamily->currentFont().family());
			target.setValue(QStringLiteral("font-size"), fontSize->value());
			target.setValue(QStringLiteral("padding"), padding->value());
			target.setValue(QStringLiteral("sidebar-width"), sidebar->value());
			target.setValue(QStringLiteral("panel-height"), panelHeight->value());
			target.setValue(QStringLiteral("wallpaper"), wallpaper->currentData().toString());
			for (int index = 0; index < colors.size(); ++index) {
				target.setValue(colorKeys[index], colors[index]->property("color").toString());
			}
		};
		connect(apply, &QPushButton::clicked, this, [=, this]() {
			QSettings values(QStringLiteral("SynapseOS"), QStringLiteral("Desktop"));
			values.beginGroup(QStringLiteral("appearance"));
			saveValues(values);
			values.endGroup();
			values.sync();
			const QString configDirectory = QDir::homePath() + QStringLiteral("/.config/synapse");
			QSaveFile background(configDirectory + QStringLiteral("/wallpaper"));
			const QByteArray selected = wallpaper->currentData().toString().toUtf8() + "\n";
			if (!QDir().mkpath(configDirectory) || !background.open(QIODevice::WriteOnly) ||
			    background.write(selected) != selected.size() || !background.commit() ||
			    !applyTheme(theme->currentData().toString())) {
				QMessageBox::warning(this, QStringLiteral("Настройки SynapseOS"),
				    QStringLiteral("Не удалось полностью применить оформление"));
				return;
			}
			status->setText(QStringLiteral("Оформление сохранено. Новые окна откроются с выбранной темой"));
		});
		connect(save, &QPushButton::clicked, page, [=]() {
			QString path = QFileDialog::getSaveFileName(page, QStringLiteral("Экспорт темы"),
			    QDir::homePath() + QStringLiteral("/Documents/synapse-theme.ini"),
			    QStringLiteral("Тема SynapseOS (*.ini)"));
			if (path.isEmpty()) {
				return;
			}
			if (!path.endsWith(QStringLiteral(".ini"), Qt::CaseInsensitive)) {
				path += QStringLiteral(".ini");
			}
			QSettings file(path, QSettings::IniFormat);
			saveValues(file);
			file.sync();
			status->setText(file.status() == QSettings::NoError ? QStringLiteral("Тема сохранена: %1").arg(path) :
			    QStringLiteral("Не удалось сохранить тему"));
		});
		connect(load, &QPushButton::clicked, page, [=]() {
			const QString path = QFileDialog::getOpenFileName(page, QStringLiteral("Импорт темы"),
			    QDir::homePath(), QStringLiteral("Тема SynapseOS (*.ini)"));
			if (path.isEmpty()) {
				return;
			}
			QSettings file(path, QSettings::IniFormat);
			const int importedTheme = theme->findData(file.value(QStringLiteral("theme")).toString());
			if (importedTheme < 0) {
				status->setText(QStringLiteral("В файле нет известной базовой темы"));
				return;
			}
			theme->setCurrentIndex(importedTheme);
			fontFamily->setCurrentFont(QFont(file.value(QStringLiteral("font-family"),
			    fontFamily->currentFont().family()).toString()));
			fontSize->setValue(file.value(QStringLiteral("font-size"), fontSize->value()).toInt());
			padding->setValue(file.value(QStringLiteral("padding"), padding->value()).toInt());
			sidebar->setValue(file.value(QStringLiteral("sidebar-width"), sidebar->value()).toInt());
			panelHeight->setValue(file.value(QStringLiteral("panel-height"), panelHeight->value()).toInt());
			const QString importedWallpaper = file.value(QStringLiteral("wallpaper")).toString();
			if (wallpaper->findData(importedWallpaper) >= 0) {
				wallpaper->setCurrentIndex(wallpaper->findData(importedWallpaper));
			}
			for (int index = 0; index < colors.size(); ++index) {
				const QString value = file.value(colorKeys[index], colors[index]->property("color")).toString();
				if (!QColor(value).isValid()) {
					status->setText(QStringLiteral("Некорректный цвет в файле темы"));
					return;
				}
				colors[index]->setProperty("color", value);
				colors[index]->setText(value);
			}
			status->setText(QStringLiteral("Тема загружена. Нажмите «Применить оформление»"));
		});
	}

	// Настроить размер экрана и общий предел кадров
	void addDisplayPage(QTabWidget *tabs) {
		auto *page = new QWidget(tabs);
		auto *layout = new QVBoxLayout(page);
		auto *form = new QFormLayout();
		auto *desktopRender = new QLabel(page);
		auto *appRender = new QLabel(page);
		for (auto *label : {desktopRender, appRender}) {
			label->setTextFormat(Qt::PlainText);
			label->setWordWrap(true);
			form->addRow(label);
		}
		auto refreshRender = [desktopRender, appRender]() {
			const auto desktop = render_read("desktop");
			const auto apps = render_read("apps");
			char line[420];
			render_description(line, sizeof(line), "Рабочий стол Labwc", &desktop);
			desktopRender->setText(QString::fromUtf8(line));
			render_description(line, sizeof(line), "OpenGL приложений (GLX)", &apps);
			appRender->setText(QString::fromUtf8(line));
		};
		auto *renderTimer = new QTimer(page);
		connect(renderTimer, &QTimer::timeout, page, [page, refreshRender]() {
			if (page->isVisible()) {
				refreshRender();
			}
		});
		renderTimer->start(1000);
		refreshRender();
		auto *desktopMode = new QComboBox(page);
		desktopMode->addItem(QStringLiteral("GPU (с резервным Pixman)"));
		desktopMode->addItem(QStringLiteral("Pixman (процессор)"));
		char modePath[512];
		const bool hasModePath = render_pixman_path(modePath, sizeof(modePath));
		const QString preference = hasModePath ? QFile::decodeName(modePath) : QString();
		desktopMode->setEnabled(hasModePath);
		desktopMode->setCurrentIndex(hasModePath && QFileInfo::exists(preference) ? 1 : 0);
		form->addRow(QStringLiteral("Рендер рабочего стола"), desktopMode);
		auto *hint = new QLabel(QStringLiteral("Применится при следующем входе. "
		    "Приложения могут использовать GPU в обоих режимах."), page);
		hint->setWordWrap(true);
		form->addRow(hint);
		connect(desktopMode, &QComboBox::activated, page, [page, desktopMode, preference](int index) {
			bool saved;
			if (index == 1) {
				QSaveFile marker(preference);
				saved = QDir().mkpath(QFileInfo(preference).absolutePath()) &&
				    marker.open(QIODevice::WriteOnly) && marker.commit();
			} else {
				saved = !QFileInfo::exists(preference) || QFile::remove(preference);
			}

			if (!saved) {
				desktopMode->setCurrentIndex(QFileInfo::exists(preference) ? 1 : 0);
				QMessageBox::warning(page, QStringLiteral("Экран"),
				    QStringLiteral("Не удалось сохранить выбор рендера рабочего стола."));
			}
		});

		auto *showRenderIcon = new QCheckBox(QStringLiteral("Показывать значок графики на панели"), page);
		char iconPath[512];
		const bool hasIconPath = render_icon_path(iconPath, sizeof(iconPath));
		const QString iconPreference = hasIconPath ? QFile::decodeName(iconPath) : QString();
		showRenderIcon->setEnabled(hasIconPath);
		showRenderIcon->setChecked(!QFileInfo::exists(iconPreference));
		connect(showRenderIcon, &QCheckBox::toggled, page, [page, showRenderIcon, iconPreference](bool show) {
			bool saved;
			if (show) {
				saved = !QFileInfo::exists(iconPreference) || QFile::remove(iconPreference);
			} else {
				QSaveFile marker(iconPreference);
				saved = QDir().mkpath(QFileInfo(iconPreference).absolutePath()) &&
				    marker.open(QIODevice::WriteOnly) && marker.commit();
			}
			if (!saved) {
				QSignalBlocker block(showRenderIcon);
				showRenderIcon->setChecked(!QFileInfo::exists(iconPreference));
				QMessageBox::warning(page, QStringLiteral("Экран и графика"),
				    QStringLiteral("Не удалось сохранить настройку панели."));
			}
		});
		form->addRow(showRenderIcon);
		auto *resolution = new QComboBox(page);
		resolution->addItem(QStringLiteral("Автоматически"), QStringLiteral("auto"));
		resolution->addItems({QStringLiteral("800x600"), QStringLiteral("1024x768"),
		    QStringLiteral("1280x720"), QStringLiteral("1280x800"), QStringLiteral("1600x900"),
		    QStringLiteral("1920x1080")});
		struct syn_gpu_info gpu = {};
		int fd = ::open("/dev/fb0", O_RDONLY | O_CLOEXEC);
		struct syn_fb_display_v1 display = {};
		display.version = 1;
		const bool canModeset = fd >= 0 && ioctl(fd, SYN_FB_DISPLAY_QUERY_V1, &display) == 0 &&
		    (display.capabilities & SYN_FB_MODESET) != 0;
		const bool pi3 = fd >= 0 && ioctl(fd, SYN_FB_GPU_INFO, &gpu) == 0 &&
		    !strcmp(gpu.name, "BCM2837 VideoCore IV");
		if (fd >= 0) {
			::close(fd);
		}
		if (!pi3) {
			resolution->addItems({QStringLiteral("2560x1440"), QStringLiteral("3840x2160")});
		}
		const int selectedResolution = resolution->findText(readSetting(QStringLiteral("Display.Resolution")));
		resolution->setCurrentIndex(selectedResolution < 0 ? 0 : selectedResolution);
		resolution->setEnabled(canModeset);
		if (!canModeset) {
			resolution->setToolTip(QStringLiteral("Активный видеодрайвер не поддерживает смену режима"));
		}
		auto *adapters = new QLabel(page);
		adapters->setTextFormat(Qt::PlainText);
		adapters->setWordWrap(true);
		QStringList inventory;
		for (const QByteArray &line : readReport("/proc/pci").split('\n')) {
			const auto fields = line.simplified().split(' ');
			if (fields.size()!=6 || fields[2]!="03") continue;
			QString model = QStringLiteral("PCI");
#if __has_include(<synapse/display-inventory.h>)
			const auto ids = fields[1].split(':');
			if (ids.size()==2) model = QString::fromUtf8(syn_display_pci_label(ids[0].toUInt(nullptr,16),ids[1].toUInt(nullptr,16)));
#endif
			inventory.append(QStringLiteral("%1 [%2]  %3").arg(model, QString::fromLatin1(fields[1]), QString::fromLatin1(fields[0])));
		}
		adapters->setText(inventory.isEmpty() ? QStringLiteral("Нет данных PCI") : inventory.join(QLatin1Char('\n')));
		form->insertRow(0,QStringLiteral("Видеоадаптеры"),adapters);
		auto *renderer = new QComboBox(page);
		renderer->addItem(QStringLiteral("Системный режим (откат)"), QStringLiteral("system"));
		const QString savedRenderer = renderSettings().value(QStringLiteral("vulkan")).toString();
		if (intelVulkanAvailable()) {
			renderer->addItem(QStringLiteral("Intel Vulkan"), QStringLiteral("intel"));
			if (savedRenderer == QStringLiteral("intel")) renderer->setCurrentIndex(1);
		} else if (savedRenderer == QStringLiteral("intel")) {
			renderer->addItem(QStringLiteral("Intel Vulkan недоступен"), QStringLiteral("intel"));
			// Показать сохранённое значение без автоматической смены режима
			static_cast<QStandardItemModel *>(renderer->model())->item(1)->setEnabled(false);
			renderer->setCurrentIndex(1);
		}
		form->addRow(QStringLiteral("Vulkan для новых запусков из меню"), renderer);
		connect(renderer, &QComboBox::currentIndexChanged, page, [renderer]() {
			renderSettings().setValue(QStringLiteral("vulkan"), renderer->currentData());
		});


		auto *fps = new QComboBox(page);
		for (int value : {24, 30, 50, 60, 75, 90, 120, 144, 165, 240}) {
			fps->addItem(QStringLiteral("%1 FPS").arg(value), value);
		}
		const long currentFps = syscall(SYS_SYN_GA_VGPU_GET_MAX_FPS);
		const int configuredFps = readSetting(QStringLiteral("Display.FPS")).toInt();
		const int selectedFps = fps->findData(currentFps > 0 ? static_cast<int>(currentFps) : configuredFps);
		fps->setCurrentIndex(selectedFps < 0 ? fps->findData(30) : selectedFps);
		fps->setToolTip(QStringLiteral("Ограничение отрисовки виртуального видеоадаптера, применяется сразу"));
		auto *properties = new QLabel(page);
		properties->setTextFormat(Qt::PlainText);
		properties->setWordWrap(true);
		auto *modes = new QFormLayout();
		for (auto *rows : {modes,form}) {
			rows->setRowWrapPolicy(QFormLayout::WrapLongRows);
			rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		}
		layout->addWidget(properties);
		layout->addLayout(modes);
		auto *rate = new QComboBox(page);
		auto *preview = new QPushButton(QStringLiteral("Применить режим"), page);
		auto *feedback = new QLabel(page);
		feedback->setWordWrap(true);
		DisplaySession initial;
		const bool managed = initial.read();
		modes->addRow(QStringLiteral("Разрешение рабочего стола"), resolution);
		if (managed) {
			resolution->clear();
			resolution->setEnabled(true);
			resolution->setToolTip(QStringLiteral("Меньшие размеры масштабируются с сохранением пропорций."));
			const QSize native(initial.width, initial.height);
			for (QSize size : {native, QSize(1920,1080), QSize(1600,900), QSize(1366,768),
			                   QSize(1280,800), QSize(1280,720), QSize(1024,768), QSize(960,540),
			                   QSize(800,600), QSize(initial.logicalW, initial.logicalH)}) {
				if (size.width()>native.width() || size.height()>native.height() || resolution->findData(size)>=0) continue;
				resolution->addItem(QStringLiteral("%1 × %2").arg(size.width()).arg(size.height()) +
				    (size==native ? QStringLiteral(" (родное)") : QString()),size);
			}
			modes->addRow(QStringLiteral("Частота монитора"), rate);
			fps->insertItem(0,QStringLiteral("Без ограничения"),1000);
			fps->insertItem(0,QStringLiteral("Авто (по частоте экрана)"),0);
			fps->setToolTip(QStringLiteral("Темп отрисовки Labwc. Если частота неизвестна, Авто использует 60 FPS."));
			feedback->setText(QStringLiteral("При уменьшении разрешения сохраняются пропорции изображения."));
			layout->addWidget(preview);
			layout->addWidget(feedback);
			connect(preview,&QPushButton::clicked,page,[=]() {
				previewDisplay(page,preview,feedback,resolution->currentData().toSize(),
				    rate->currentData().toUInt(),fps->currentData().toUInt());
			});
		}
		modes->addRow(QStringLiteral("Лимит FPS рабочего стола"),fps);
		auto refreshInfo = [=]() {
			DisplaySession s;
			bool live = managed && s.read();
			struct syn_panel_v1 panel = {};
			panel.version = 1;
			struct syn_gpu_info info = {};
			int fb = ::open("/dev/fb0", O_RDONLY | O_CLOEXEC);
			if (fb >= 0) {
				ioctl(fb, SYN_PANEL_V1, &panel);
				ioctl(fb, SYN_FB_GPU_INFO, &info);
				::close(fb);
			}
			QString monitor = monitorName(panel.edid);
			if (monitor.isEmpty()) monitor = QStringLiteral("модель недоступна");
			QString driver = panel.current_hz ? QStringLiteral("i915 (eDP)") :
			    info.name[0] ? QString::fromUtf8(info.name,strnlen(info.name,sizeof(info.name))) : QStringLiteral("synapse-vgpu");
			QString details = QStringLiteral("Монитор — %1\nДрайвер вывода — %2").arg(monitor,driver);
			if (info.width && info.height && info.pitch) details += QStringLiteral("\nВидеобуфер — %1 × %2, шаг строки %3 Б").arg(info.width).arg(info.height).arg(info.pitch);
			if (live) {
				details += QStringLiteral("\nРабочий стол — %1 × %2    Панель — %3 × %4").arg(s.logicalW).arg(s.logicalH).arg(s.width).arg(s.height);
				if (s.actual) details += QStringLiteral("  %1 Гц").arg(s.actual);
				if (rate->count()==0 || rate->property("maxHz").toUInt()!=s.maximum) {
					rate->setProperty("maxHz",s.maximum);
					rate->clear();
					if (s.maximum>60) {
						rate->addItem(QStringLiteral("Авто (максимум %1 Гц)").arg(s.maximum),0);
						for (int hz : {60,int(s.maximum)}) rate->addItem(QStringLiteral("%1 Гц").arg(hz),hz);
					} else rate->addItem(s.actual ? QStringLiteral("%1 Гц (фиксировано)").arg(s.actual) : QStringLiteral("Недоступна"),0);
					rate->setEnabled(s.maximum>60);
					rate->setCurrentIndex(qMax(0,rate->findData(int(s.hz))));
				}
				if (!s.phase && (preview->property("token").isNull() || preview->property("token").toUInt()!=s.id)) {
					preview->setProperty("token",s.id);
					resolution->setCurrentIndex(resolution->findData(QSize(s.logicalW,s.logicalH)));
					fps->setCurrentIndex(fps->findData(int(s.fps)));
					rate->setCurrentIndex(qMax(0,rate->findData(int(s.hz))));
				}
			}
			properties->setText(details);
		};
		refreshInfo();
		connect(renderTimer,&QTimer::timeout,page,[=]() { if (page->isVisible()) refreshInfo(); });


		// Заглушка до поддержки второго выхода в ядре и видеодрайверах
		auto *mirror = new QCheckBox(QStringLiteral("Дублировать изображение на второй монитор"), page);
		mirror->setEnabled(false);
		mirror->setToolTip(QStringLiteral("Вывод на второй монитор пока не поддерживается"));
		form->addRow(QStringLiteral("Второй монитор"), mirror);

		auto *desktopEnabled = new QCheckBox(QStringLiteral("Запускать графическую сессию при входе"), page);
		desktopEnabled->setChecked(readSetting(QStringLiteral("Desktop.Enabled")) == QStringLiteral("1"));
		form->addRow(QStringLiteral("Рабочий стол"), desktopEnabled);
		auto *login = new QCheckBox(QStringLiteral("Запрашивать пароль при запуске Desktop"), page);
		login->setToolTip(QStringLiteral("Менеджер входа запускает сеанс выбранного пользователя"));
		login->setChecked(readSetting(QStringLiteral("Desktop.LoginManager")) != QStringLiteral("0"));
		login->setEnabled(desktopEnabled->isChecked());
		connect(desktopEnabled, &QCheckBox::toggled, login, &QWidget::setEnabled);
		form->addRow(QStringLiteral("Вход"), login);

		layout->addLayout(form);
		auto *apply = new QPushButton(managed ? QStringLiteral("Сохранить параметры входа") : QStringLiteral("Применить"), page);
		layout->addWidget(apply);
		auto *status = new QLabel(managed ? QString() : canModeset ? QStringLiteral("FPS ограничивает отрисовку рабочего стола") :
		    QStringLiteral("Активный видеодрайвер использует фиксированный режим. FPS ограничивает отрисовку рабочего стола"), page);
		status->setWordWrap(true);
		layout->addWidget(status);
		layout->addStretch();
		connect(apply, &QPushButton::clicked, this, [=, this]() {
			if (!managed && syscall(SYS_SYN_GA_VGPU_SET_MAX_FPS, fps->currentData().toInt()) < 0) {
				status->setText(QStringLiteral("Ядро не поддерживает изменение FPS: %1").arg(QString::fromLocal8Bit(strerror(errno))));
				return;
			}
			if ((!managed && !writeSetting(this, QStringLiteral("Display.FPS"), fps->currentData().toString())) ||
			    (!managed && canModeset && !writeSetting(this, QStringLiteral("Display.Resolution"), resolution->currentIndex() == 0 ?
			        QStringLiteral("auto") : resolution->currentText())) ||
			    !writeSetting(this, QStringLiteral("Desktop.Enabled"), desktopEnabled->isChecked() ? QStringLiteral("1") : QStringLiteral("0")) ||
			    !writeSetting(this, QStringLiteral("Desktop.LoginManager"), login->isChecked() ? QStringLiteral("1") : QStringLiteral("0"))) {
				return;
			}
			status->setText(managed ? QStringLiteral("Параметры входа сохранены.") : QStringLiteral("Параметры экрана сохранены, установлено %1 FPS").arg(fps->currentData().toInt()));
		});
		auto *scroll = new QScrollArea(tabs);
		scroll->setWidgetResizable(true);
		scroll->setWidget(page);
		tabs->addTab(scroll, QStringLiteral("Экран и графика"));
	}

	// Добавить имя компьютера и язык системы
	void buildSystemPage(QWidget *page) {
		QVBoxLayout *layout = new QVBoxLayout(page);
		QFormLayout *form = new QFormLayout();

		QLineEdit *hostname = new QLineEdit(readSetting(QStringLiteral("System.Hostname")), page);
		hostname->setMinimumWidth(240);
		form->addRow(QStringLiteral("Имя компьютера"), hostname);

		QComboBox *language = new QComboBox(page);
		language->addItem(QStringLiteral("Русский"), QStringLiteral("ru"));
		language->addItem(QStringLiteral("Английский"), QStringLiteral("en"));
		int selectedLanguage = language->findData(readSetting(QStringLiteral("System.Language")));
		language->setCurrentIndex(selectedLanguage < 0 ? 0 : selectedLanguage);
		form->addRow(QStringLiteral("Язык"), language);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		layout->addLayout(form);

		QPushButton *apply = new QPushButton(QStringLiteral("Сохранить настройки системы"), page);
		layout->addWidget(apply);
		layout->addWidget(new QLabel(QStringLiteral("Язык применяется в новых сеансах, имя компьютера после перезагрузки."), page));
		layout->addStretch();
		connect(apply, &QPushButton::clicked, this, [this, hostname, language]() {
			if (!hostname->text().trimmed().isEmpty() &&
			    !writeSetting(this, QStringLiteral("System.Hostname"), hostname->text().trimmed())) {
				return;
			}
			writeSetting(this, QStringLiteral("System.Language"), language->currentData().toString());
		});
	}

	// Управление системными службами (SSH, FTP, GuestAgent, телеметрия)
	void buildServicesPage(QWidget *page) {
		QVBoxLayout *layout = new QVBoxLayout(page);
		QFormLayout *form = new QFormLayout();

		QCheckBox *sshOn = new QCheckBox(QStringLiteral("Включить сервер SSH"), page);
		sshOn->setChecked(readSetting(QStringLiteral("SSH.Enabled")) == QStringLiteral("1"));
		QLineEdit *sshPort = new QLineEdit(readSetting(QStringLiteral("SSH.Port")), page);
		form->addRow(QStringLiteral("SSH"), sshOn);
		form->addRow(QStringLiteral("Порт SSH"), sshPort);

		QCheckBox *ftpOn = new QCheckBox(QStringLiteral("Включить сервер FTP"), page);
		ftpOn->setChecked(readSetting(QStringLiteral("FTP.Enabled")) == QStringLiteral("1"));
		QLineEdit *ftpPort = new QLineEdit(readSetting(QStringLiteral("FTP.Port")), page);
		form->addRow(QStringLiteral("FTP"), ftpOn);
		form->addRow(QStringLiteral("Порт FTP"), ftpPort);

		QCheckBox *gaOn = new QCheckBox(QStringLiteral("Включить QEMU Guest Agent"), page);
		gaOn->setChecked(readSetting(QStringLiteral("GuestAgent.Enabled")) == QStringLiteral("1"));
		form->addRow(QStringLiteral("Гостевой агент"), gaOn);

		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		layout->addLayout(form);

		QPushButton *apply = new QPushButton(QStringLiteral("Сохранить службы"), page);
		layout->addWidget(apply);
		layout->addWidget(new QLabel(QStringLiteral("Параметры служб применяются после перезагрузки."), page));
		layout->addStretch();

		connect(apply, &QPushButton::clicked, this, [this, sshOn, sshPort, ftpOn, ftpPort, gaOn]() {
			if (!writeSetting(this, QStringLiteral("SSH.Enabled"), sshOn->isChecked() ? QStringLiteral("1") : QStringLiteral("0")) ||
			    !writeSetting(this, QStringLiteral("SSH.Port"), sshPort->text().trimmed()) ||
			    !writeSetting(this, QStringLiteral("FTP.Enabled"), ftpOn->isChecked() ? QStringLiteral("1") : QStringLiteral("0")) ||
			    !writeSetting(this, QStringLiteral("FTP.Port"), ftpPort->text().trimmed()) ||
			    !writeSetting(this, QStringLiteral("GuestAgent.Enabled"), gaOn->isChecked() ? QStringLiteral("1") : QStringLiteral("0"))) {
				return;
			}
		});
	}

	// Показать состояние ограниченной трансляции и путь кэша
	void buildPlatformMagicPage(QWidget *page) {
		QVBoxLayout *layout = new QVBoxLayout(page);
		auto *enabled = new QCheckBox(QStringLiteral("Включить экспериментальную трансляцию"), page);
		enabled->setChecked(readSetting(QStringLiteral("PlatformMagic.Enabled")) == QStringLiteral("1"));
		layout->addWidget(enabled);
		auto *scope = new QLabel(QStringLiteral(
		    "Пока переводится только минимальный статический ELF64, который задаёт код завершения "
		    "и вызывает exit или exit_group. Обычные программы musl и glibc ещё не запускаются."), page);
		scope->setWordWrap(true);
		layout->addWidget(scope);
		layout->addWidget(new QLabel(QStringLiteral(
		    "Кэш: /synapse/subsys/platform-magic/cache"), page));
		auto *cacheLimit = new QSpinBox(page);
		cacheLimit->setRange(1, 1024);
		cacheLimit->setSuffix(QStringLiteral(" МиБ"));
		int configuredLimit = readSetting(QStringLiteral("PlatformMagic.CacheMiB")).toInt();
		cacheLimit->setValue(configuredLimit > 0 ? configuredLimit : 64);
		auto *form = new QFormLayout();
		form->addRow(QStringLiteral("Лимит кэша"), cacheLimit);
		layout->addLayout(form);
		auto *save = new QPushButton(QStringLiteral("Сохранить"), page);
		layout->addWidget(save);
		layout->addStretch();
		connect(save, &QPushButton::clicked, this, [this, enabled, cacheLimit]() {
			if (!writeSetting(this, QStringLiteral("PlatformMagic.CacheMiB"),
			                  QString::number(cacheLimit->value()))) {
				return;
			}
			writeSetting(this, QStringLiteral("PlatformMagic.Enabled"),
			             enabled->isChecked() ? QStringLiteral("1") : QStringLiteral("0"));
		});
	}

	// Добавить основные параметры сети без изменения текущего подключения
	void buildNetworkPage(QWidget *page) {
		QVBoxLayout *layout = new QVBoxLayout(page);
		QFormLayout *form = new QFormLayout();
		QComboBox *mode = new QComboBox(page);
		mode->addItem(QStringLiteral("DHCP"), QStringLiteral("DHCP"));
		mode->addItem(QStringLiteral("Статический"), QStringLiteral("Static"));
		int selectedMode = mode->findData(readSetting(QStringLiteral("Network.Mode")));
		mode->setCurrentIndex(selectedMode < 0 ? 0 : selectedMode);
		form->addRow(QStringLiteral("Режим"), mode);

		QLineEdit *address = new QLineEdit(readSetting(QStringLiteral("Network.IP")), page);
		QLineEdit *subnet = new QLineEdit(readSetting(QStringLiteral("Network.Subnet")), page);
		QLineEdit *gateway = new QLineEdit(readSetting(QStringLiteral("Network.Gateway")), page);
		QLineEdit *dns = new QLineEdit(readSetting(QStringLiteral("DNS.1")), page);
		QLineEdit *dnsSecond = new QLineEdit(readSetting(QStringLiteral("DNS.2")), page);
		for (QLineEdit *field : {address, subnet, gateway, dns, dnsSecond}) {
			field->setMinimumWidth(260);
		}
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		dns->setToolTip(dns->text());
		dnsSecond->setToolTip(dnsSecond->text());
		form->addRow(QStringLiteral("Адрес IPv4"), address);
		form->addRow(QStringLiteral("Подсеть"), subnet);
		form->addRow(QStringLiteral("Шлюз"), gateway);
		form->addRow(QStringLiteral("Основной сервер DNS"), dns);
		form->addRow(QStringLiteral("Дополнительный сервер DNS"), dnsSecond);
		layout->addLayout(form);

		QPushButton *apply = new QPushButton(QStringLiteral("Сохранить настройки сети"), page);
		layout->addWidget(apply);
		layout->addWidget(new QLabel(QStringLiteral("Настройки сети применяются после перезагрузки."), page));

		QCheckBox *dnsCheck = new QCheckBox(
		    QStringLiteral("Периодически проверять DNS-серверы и записывать результаты"), page);
		dnsCheck->setChecked(readSetting(QStringLiteral("Network.DnsCheck")) == QStringLiteral("1"));
		dnsCheck->setToolTip(QStringLiteral(
		    "Раз в минуту опрашивает серверы из /etc/resolv.conf и пишет результат "
		    "в /synapse/s/resolv_bench.txt"));
		layout->addWidget(dnsCheck);
		connect(dnsCheck, &QCheckBox::toggled, this, [this, dnsCheck](bool checked) {
			writeSetting(this, QStringLiteral("Network.DnsCheck"), checked ? QStringLiteral("1") : QStringLiteral("0"));
		});
		layout->addStretch();
		connect(apply, &QPushButton::clicked, this, [this, mode, address, subnet, gateway, dns, dnsSecond]() {
			if (!writeSetting(this, QStringLiteral("Network.Mode"), mode->currentData().toString())) {
				return;
			}

			if (mode->currentData().toString() == QStringLiteral("Static")) {
				if (!writeSetting(this, QStringLiteral("Network.IP"), address->text()) ||
				    !writeSetting(this, QStringLiteral("Network.Subnet"), subnet->text()) ||
				    !writeSetting(this, QStringLiteral("Network.Gateway"), gateway->text())) {
					return;
				}
			}

			if (!writeSetting(this, QStringLiteral("DNS.1"), dns->text())) {
				return;
			}
			writeSetting(this, QStringLiteral("DNS.2"), dnsSecond->text());
		});
	}

	// Управление обнаружением устройств и обменом в локальной сети
	void buildLanPage(QWidget *page) {
		QVBoxLayout *layout = new QVBoxLayout(page);
		QCheckBox *enabled = new QCheckBox(QStringLiteral("Обнаружение и обмен с устройствами SynapseOS"), page);
		enabled->setChecked(readSetting(QStringLiteral("LanDiscovery.Enabled")) == QStringLiteral("1"));
		layout->addWidget(enabled);

		QHBoxLayout *buttons = new QHBoxLayout();
		QPushButton *scan = new QPushButton(QStringLiteral("Найти устройства"), page);
		QPushButton *message = new QPushButton(QStringLiteral("Сообщение..."), page);
		QPushButton *sendFile = new QPushButton(QStringLiteral("Отправить файл..."), page);
		QPushButton *inbox = new QPushButton(QStringLiteral("Входящие"), page);
		buttons->addWidget(scan);
		buttons->addWidget(message);
		buttons->addWidget(sendFile);
		buttons->addWidget(inbox);
		layout->addLayout(buttons);

		QListWidget *devices = new QListWidget(page);
		devices->setMinimumHeight(160);
		layout->addWidget(devices);

		QLabel *note = new QLabel(QStringLiteral(
		    "Устройство видно соседям, когда настройка включена на обоих. "
		    "Принятые файлы и сообщения лежат в /var/spool/lan/inbox."), page);
		note->setWordWrap(true);
		layout->addWidget(note);
		layout->addStretch();

		connect(enabled, &QCheckBox::toggled, this, [this](bool on) {
			writeSetting(this, QStringLiteral("LanDiscovery.Enabled"),
			             on ? QStringLiteral("1") : QStringLiteral("0"));
		});

		auto runLan = [](const QStringList &args, QString &out) -> bool {
			QProcess process;
			process.start(QStringLiteral("/bin/lan"), args);
			if (!process.waitForStarted(5000) || !process.waitForFinished(30000)) {
				process.kill();
				return false;
			}
			out = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
			return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
		};

		auto selectedIp = [devices]() -> QString {
			auto *item = devices->currentItem();
			return item ? item->data(Qt::UserRole).toString() : QString();
		};

		connect(scan, &QPushButton::clicked, this, [this, devices, runLan]() {
			devices->clear();
			QString out;
			if (!runLan({QStringLiteral("scan")}, out)) {
				QMessageBox::warning(this, QStringLiteral("Локальная сеть"),
				                     QStringLiteral("Не удалось выполнить поиск устройств"));
				return;
			}
			const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
			for (const QString &line : lines) {
				const QString trimmed = line.trimmed();
				const qsizetype split = trimmed.indexOf(QStringLiteral("  "));
				if (split <= 0 || !trimmed.contains(QStringLiteral("SynapseOS"))) {
					continue;
				}
				auto *item = new QListWidgetItem(trimmed, devices);
				item->setData(Qt::UserRole, trimmed.left(split).trimmed());
			}
		});

		connect(message, &QPushButton::clicked, this, [this, selectedIp, runLan]() {
			const QString ip = selectedIp();
			if (ip.isEmpty()) {
				QMessageBox::information(this, QStringLiteral("Локальная сеть"),
				                         QStringLiteral("Сначала найдите устройство"));
				return;
			}
			bool accepted = false;
			QString text = QInputDialog::getText(this, QStringLiteral("Сообщение в локальной сети"),
			    QStringLiteral("Текст для %1:").arg(ip), QLineEdit::Normal, QString(), &accepted);
			if (!accepted || text.isEmpty()) {
				return;
			}
			QString out;
			if (!runLan({QStringLiteral("msg"), ip, text}, out)) {
				QMessageBox::warning(this, QStringLiteral("Локальная сеть"),
				                     QStringLiteral("Сообщение не доставлено"));
			}
		});

		connect(sendFile, &QPushButton::clicked, this, [this, selectedIp, runLan]() {
			const QString ip = selectedIp();
			if (ip.isEmpty()) {
				QMessageBox::information(this, QStringLiteral("Локальная сеть"),
				                         QStringLiteral("Сначала найдите устройство"));
				return;
			}
			const QString path = QFileDialog::getOpenFileName(this,
			    QStringLiteral("Файл для отправки"));
			if (path.isEmpty()) {
				return;
			}
			QString out;
			if (!runLan({QStringLiteral("send"), ip, path}, out)) {
				QMessageBox::warning(this, QStringLiteral("Локальная сеть"),
				                     QStringLiteral("Файл не доставлен"));
			}
		});

		connect(inbox, &QPushButton::clicked, this, [this, runLan]() {
			QString out;
			runLan({QStringLiteral("inbox")}, out);
			QMessageBox::information(this, QStringLiteral("Входящие"),
			                         out.isEmpty() ? QStringLiteral("Пусто") : out);
		});
	}

	// Управление адаптером Bluetooth через /dev/bthciN и утилиту btctl
	void buildBluetoothPage(QWidget *page) {
		auto *layout = new QVBoxLayout(page);
		auto *form = new QFormLayout();

		auto *adapter = new QComboBox(page);
		form->addRow(QStringLiteral("Адаптер"), adapter);

		auto *role = new QComboBox(page);
		role->addItem(QStringLiteral("Обычный компьютер"), QStringLiteral("host"));
		role->addItem(QStringLiteral("Bluetooth-колонка"), QStringLiteral("speaker"));
		role->addItem(QStringLiteral("Гарнитура с микрофоном"), QStringLiteral("headset"));
		{
			const int current = role->findData(readSetting(QStringLiteral("Bluetooth.Role")));
			role->setCurrentIndex(current < 0 ? 0 : current);
		}

		auto *name = new QLineEdit(readSetting(QStringLiteral("Bluetooth.Name")), page);
		name->setPlaceholderText(QStringLiteral("SynapseOS"));
		name->setMinimumWidth(260);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->addRow(QStringLiteral("Режим работы"), role);
		form->addRow(QStringLiteral("Имя адаптера"), name);
		layout->addLayout(form);

		auto *enabled = new QCheckBox(QStringLiteral("Bluetooth включён"), page);
		enabled->setChecked(readSetting(QStringLiteral("Bluetooth.Enabled")) == QStringLiteral("1"));
		layout->addWidget(enabled);
		auto *discoverable = new QCheckBox(QStringLiteral("Виден другим устройствам"), page);
		discoverable->setChecked(readSetting(QStringLiteral("Bluetooth.Discoverable")) !=
		                         QStringLiteral("0"));
		layout->addWidget(discoverable);

		auto *statusLabel = new QLabel(QStringLiteral("Статус: проверка..."), page);
		statusLabel->setWordWrap(true);
		statusLabel->setTextFormat(Qt::PlainText);
		layout->addWidget(statusLabel);

		auto *buttons = new QHBoxLayout();
		auto *mode = new QComboBox(page);
		mode->addItem(QStringLiteral("Все устройства"), QStringLiteral("discover"));
		mode->addItem(QStringLiteral("Классический Bluetooth"), QStringLiteral("inquiry"));
		mode->addItem(QStringLiteral("Bluetooth LE"), QStringLiteral("scan"));
		auto *scanBtn = new QPushButton(QStringLiteral("Найти устройства"), page);
		buttons->addWidget(mode);
		buttons->addWidget(scanBtn);
		buttons->addStretch();
		layout->addLayout(buttons);

		auto *devices = new QListWidget(page);
		devices->setMinimumHeight(140);
		layout->addWidget(devices, 1);

		auto *note = new QLabel(QStringLiteral(
		    "В режиме колонки и гарнитуры компьютер принимает звук с телефона. "
		    "Приём звука начнёт работать с появлением аудиопрофилей A2DP и HFP "
		    "в стеке Bluetooth."), page);
		note->setWordWrap(true);
		layout->addWidget(note);
		layout->addStretch();

		auto adapterInfo = [](const QByteArray &path, struct syn_bthci_info *info) -> bool {
			int fd = ::open(path.constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
			if (fd < 0) {
				return false;
			}
			info->version = SYN_BTHCI_ABI_VERSION;
			const int rc = ::ioctl(fd, SYN_BTHCI_IOCTL_INFO, info);
			::close(fd);
			return rc == 0 && info->version == SYN_BTHCI_ABI_VERSION;
		};

		auto *scanProcess = new QProcess(page);

		auto refreshStatus = [=]() {
			struct syn_bthci_info info{};
			const QByteArray path = adapter->currentData().toByteArray();
			if (path.isEmpty() || !adapterInfo(path, &info)) {
				statusLabel->setText(QStringLiteral("Bluetooth адаптер не найден"));
				return;
			}
			statusLabel->setText(QStringLiteral("USB %1:%2, интерфейс %3")
			    .arg(info.vendor, 4, 16, QLatin1Char('0'))
			    .arg(info.product, 4, 16, QLatin1Char('0'))
			    .arg(info.interface));
		};

		auto refreshAdapters = [=]() {
			const QByteArray selected = adapter->currentData().toByteArray();
			QList<QByteArray> paths;
			QStringList labels;
			for (unsigned i = 0; i < 8; ++i) {
				const QByteArray path = QByteArray("/dev/bthci") + QByteArray::number(i);
				struct syn_bthci_info info{};
				if (adapterInfo(path, &info)) {
					paths.append(path);
					labels.append(QStringLiteral("%1 (USB %2:%3)")
					    .arg(QString::fromUtf8(path))
					    .arg(info.vendor, 4, 16, QLatin1Char('0'))
					    .arg(info.product, 4, 16, QLatin1Char('0')));
				}
			}
			QList<QByteArray> listed;
			for (int i = 0; i < adapter->count(); ++i) {
				listed.append(adapter->itemData(i).toByteArray());
			}
			if (paths != listed) {
				const QSignalBlocker blocker(adapter);
				adapter->clear();
				for (int i = 0; i < paths.size(); ++i) {
					adapter->addItem(labels.at(i), paths.at(i));
				}
				if (paths.contains(selected)) {
					adapter->setCurrentIndex(adapter->findData(selected));
				}
			}
			const bool present = !paths.isEmpty();
			const bool scanning = scanProcess->state() != QProcess::NotRunning;
			scanBtn->setEnabled(present && !scanning);
			mode->setEnabled(!scanning);
			adapter->setEnabled(!scanning);
			if (!present) {
				devices->clear();
				statusLabel->setText(QStringLiteral("Bluetooth адаптер не найден"));
			}
		};

		auto scanBusy = [=](bool busy) {
			scanBtn->setEnabled(!busy && adapter->count() > 0);
			for (QWidget *widget : QList<QWidget *>{adapter, role, name, enabled, discoverable, mode}) {
				widget->setEnabled(!busy);
			}
		};

		// Список пополняется во время поиска. Имя иногда приходит только во втором пакете
		auto receiveDevices = [=]() {
			while (scanProcess->canReadLine()) {
				const auto line = QString::fromUtf8(scanProcess->readLine()).trimmed();
				if (line.size() < 18 || line[2] != ':' || line[5] != ':' || line[17] != ' ') {
					continue;
				}
				const auto address = line.left(17);
				QListWidgetItem *item = nullptr;
				for (int i = 0; i < devices->count(); ++i) {
					if (devices->item(i)->data(Qt::UserRole).toString() == address) {
						item = devices->item(i);
						break;
					}
				}
				if (!item) {
					item = new QListWidgetItem(devices);
					item->setData(Qt::UserRole, address);
				}
				item->setText(line);
				statusLabel->setText(QStringLiteral("Поиск продолжается. Найдено %1").arg(devices->count()));
			}
		};

		connect(scanBtn, &QPushButton::clicked, page, [=]() {
			if (scanProcess->state() != QProcess::NotRunning || adapter->currentIndex() < 0) {
				return;
			}
			devices->clear();
			scanBusy(true);
			statusLabel->setText(QStringLiteral("Идёт поиск. Включите видимость на другом устройстве."));
			const auto action = mode->currentData().toString();
			QStringList args{QStringLiteral("--dev"), QString::fromUtf8(adapter->currentData().toByteArray()),
			                 action, QStringLiteral("--live"), QStringLiteral("--time"), QStringLiteral("8")};
			if (action != QStringLiteral("inquiry")) {
				args.append(QStringLiteral("--active"));
			}
			std::fprintf(stderr, "bluetooth: begin %s\n", qPrintable(action));
			scanProcess->start(QStringLiteral("/bin/btctl"), args);
		});
		connect(scanProcess, &QProcess::readyReadStandardOutput, page, receiveDevices);
		connect(scanProcess, &QProcess::errorOccurred, page, [=](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart) {
				scanBusy(false);
				statusLabel->setText(QStringLiteral("Не удалось запустить btctl. %1").arg(scanProcess->errorString()));
				std::fprintf(stderr, "bluetooth: btctl failed to start\n");
			}
		});
		connect(scanProcess, &QProcess::finished, page, [=](int code, QProcess::ExitStatus exitStatus) {
			receiveDevices();
			scanBusy(false);
			const QString error = QString::fromUtf8(scanProcess->readAllStandardError()).trimmed();
			// В журнале только этап, число ответов и статус. Имена и адреса остаются в окне
			for (const auto &line : error.split(QLatin1Char('\n'))) {
				if (line.startsWith(QStringLiteral("btctl: discovery "))) {
					std::fprintf(stderr, "bluetooth: %s\n", qPrintable(line));
				}
			}
			std::fprintf(stderr, "bluetooth: exit=%d normal=%d devices=%d\n",
			             code, exitStatus == QProcess::NormalExit, devices->count());
			if (exitStatus != QProcess::NormalExit || code != 0) {
				const auto reason = error.isEmpty() ? scanProcess->errorString() : error.section('\n', -1);
				statusLabel->setText(QStringLiteral("Поиск завершён с ошибкой. %1").arg(reason));
			} else if (!devices->count()) {
				statusLabel->setText(QStringLiteral("Устройства не найдены. Включите режим сопряжения и повторите поиск."));
			} else {
				statusLabel->setText(QStringLiteral("Найдено устройств: %1").arg(devices->count()));
			}
		});

		connect(adapter, &QComboBox::currentIndexChanged, page, [=]() {
			devices->clear();
			refreshStatus();
		});

		connect(enabled, &QCheckBox::toggled, this, [this](bool on) {
			writeSetting(this, QStringLiteral("Bluetooth.Enabled"),
			             on ? QStringLiteral("1") : QStringLiteral("0"));
		});
		connect(discoverable, &QCheckBox::toggled, this, [this](bool on) {
			writeSetting(this, QStringLiteral("Bluetooth.Discoverable"),
			             on ? QStringLiteral("1") : QStringLiteral("0"));
		});
		connect(role, &QComboBox::currentIndexChanged, this, [this, role]() {
			writeSetting(this, QStringLiteral("Bluetooth.Role"), role->currentData().toString());
		});
		connect(name, &QLineEdit::editingFinished, this, [this, name]() {
			writeSetting(this, QStringLiteral("Bluetooth.Name"), name->text().trimmed());
		});

		auto *deviceTimer = new QTimer(page);
		deviceTimer->setInterval(3000);
		connect(deviceTimer, &QTimer::timeout, page, [=]() {
			if (page->isVisible()) {
				refreshAdapters();
			}
		});
		deviceTimer->start();
		refreshAdapters();
		refreshStatus();
	}

	// Показать вкладку управления беспроводными сетями напрямую через /dev/wifi
	void addWifiPage(QTabWidget *tabs) {
		QWidget *page = new QWidget(tabs);
		page->setObjectName(QStringLiteral("wifi"));
		QVBoxLayout *layout = new QVBoxLayout(page);

		auto *adapter = new QComboBox(page);
		layout->addWidget(adapter);
		QLabel *statusLabel = new QLabel(QStringLiteral("Статус: проверка..."), page);
		statusLabel->setWordWrap(true);
		layout->addWidget(statusLabel);

		QListWidget *networks = new QListWidget(page);
		networks->setMinimumHeight(170);
		layout->addWidget(networks);

		QFormLayout *form = new QFormLayout();
		QLineEdit *ssidEdit = new QLineEdit(page);
		QLineEdit *passEdit = new QLineEdit(page);
		passEdit->setEchoMode(QLineEdit::Password);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->addRow(QStringLiteral("Имя сети (SSID)"), ssidEdit);
		form->addRow(QStringLiteral("Пароль"), passEdit);
		layout->addLayout(form);

		QHBoxLayout *buttons = new QHBoxLayout();
		QPushButton *scanBtn = new QPushButton(QStringLiteral("Сканировать"), page);
		QPushButton *connectBtn = new QPushButton(QStringLiteral("Подключиться"), page);
		QPushButton *disconnectBtn = new QPushButton(QStringLiteral("Отключиться"), page);
		buttons->addWidget(scanBtn);
		buttons->addWidget(connectBtn);
		buttons->addWidget(disconnectBtn);
		layout->addLayout(buttons);

		auto refreshStatus = [adapter, statusLabel]() {
			int fd = ::open(adapter->currentData().toByteArray().constData(), O_RDWR);
			if (fd < 0) {
				statusLabel->setText(QStringLiteral("Выбранный Wi-Fi адаптер недоступен"));
				return;
			}
			struct syn_wifi_status st{};
			st.version = SYN_WIFI_ABI_VERSION;
			int rc = ::ioctl(fd, SYN_WIFI_IOCTL_STATUS, &st);
			::close(fd);
			if (rc < 0) {
				statusLabel->setText(QStringLiteral("Ошибка запроса состояния адаптера"));
				return;
			}
			if (!st.enabled) {
				statusLabel->setText(QStringLiteral("Адаптер выключен"));
				return;
			}
			if (!st.associated || st.ssid_length == 0 || st.ssid_length > SYN_WIFI_SSID_LIMIT) {
				statusLabel->setText(QStringLiteral("Статус: не подключено (адаптер включён)"));
				return;
			}
			const QString ssid = QString::fromUtf8(reinterpret_cast<const char *>(st.ssid), st.ssid_length);
			const QString ip = QStringLiteral("%1.%2.%3.%4")
			    .arg((st.ipv4 >> 24) & 0xff).arg((st.ipv4 >> 16) & 0xff)
			    .arg((st.ipv4 >> 8) & 0xff).arg(st.ipv4 & 0xff);
			statusLabel->setText(QStringLiteral("Подключено: %1  |  Канал: %2  |  IPv4: %3  |  %4 Mb/s")
			    .arg(ssid).arg(st.channel).arg(ip).arg(st.link_mbps));
		};

		auto *scanTimer = new QTimer(page);
		scanTimer->setInterval(250);
		auto refreshScan = [=]() {
			networks->clear();
			int fd = ::open(adapter->currentData().toByteArray().constData(), O_RDWR | O_NONBLOCK);
			if (fd < 0) {
				scanTimer->stop();
				scanBtn->setEnabled(true);
				refreshStatus();
				return;
			}
			struct syn_wifi_scan sc{};
			sc.version = SYN_WIFI_ABI_VERSION;
			int rc = ::ioctl(fd, SYN_WIFI_IOCTL_SCAN, &sc);
			const int error = errno;
			::close(fd);
			if (rc < 0 && error == EAGAIN) {
				statusLabel->setText(QStringLiteral("Поиск сетей…"));
				scanBtn->setEnabled(false);
				scanTimer->start();
				return;
			}
			scanTimer->stop();
			scanBtn->setEnabled(true);
			if (rc >= 0) {
				const unsigned cnt = sc.count <= SYN_WIFI_SCAN_LIMIT ? sc.count : SYN_WIFI_SCAN_LIMIT;
				for (unsigned i = 0; i < cnt; i++) {
					const struct syn_wifi_bss &b = sc.entries[i];
					if (b.ssid_length == 0 || b.ssid_length > SYN_WIFI_SSID_LIMIT) {
						continue;
					}
					const QString ssid = QString::fromUtf8(reinterpret_cast<const char *>(b.ssid), b.ssid_length);
					const QString sec = b.security == SYN_WIFI_SECURITY_WPA2_PSK ?
					    QStringLiteral("WPA2") : QStringLiteral("Open");
					const QString label = QStringLiteral("%1   (%2 dBm, ch %3, %4)")
					    .arg(ssid).arg(static_cast<int>(b.rssi_dbm)).arg(b.channel).arg(sec);
					QListWidgetItem *item = new QListWidgetItem(label, networks);
					item->setData(Qt::UserRole, ssid);
				}
			} else {
				statusLabel->setText(QStringLiteral("Ошибка сканирования: %1")
				    .arg(QString::fromLocal8Bit(std::strerror(error))));
				return;
			}
			refreshStatus();
		};

		connect(scanTimer, &QTimer::timeout, page, refreshScan);
		connect(networks, &QListWidget::itemClicked, this, [ssidEdit](QListWidgetItem *item) {
			if (item) {
				ssidEdit->setText(item->data(Qt::UserRole).toString());
			}
		});

		connect(scanBtn, &QPushButton::clicked, this, [refreshScan]() {
			refreshScan();
		});

		connect(connectBtn, &QPushButton::clicked, this, [this, adapter, ssidEdit, passEdit, statusLabel, refreshStatus]() {
			const QByteArray ssidBytes = ssidEdit->text().toUtf8();
			if (ssidBytes.isEmpty() || ssidBytes.size() > static_cast<int>(SYN_WIFI_SSID_LIMIT)) {
				QMessageBox::warning(this, QStringLiteral("Wi-Fi"), QStringLiteral("Некорректное имя сети (SSID)"));
				return;
			}
			const QByteArray path = adapter->currentData().toByteArray();
			QString device;
			if (path == "/dev/wifi-usb" || numberedUsbWifi(path)) {
				device = QString::fromLatin1(path.mid(sizeof("/dev/wifi-") - 1));
			} else if (path == "/dev/wifi-onboard") {
				device = QStringLiteral("onboard");
			} else if (path == "/dev/wifi") {
				device = QStringLiteral("auto");
			} else {
				QMessageBox::warning(this, QStringLiteral("Wi-Fi"), QStringLiteral("Выбранный адаптер недоступен"));
				return;
			}
			QByteArray passBytes = passEdit->text().toUtf8();
			if ((!passBytes.isEmpty() && passBytes.size() < 8) ||
			    passBytes.size() > static_cast<int>(SYN_WIFI_PASSWORD_LIMIT)) {
				passBytes.fill(0);
				QMessageBox::warning(this, QStringLiteral("Wi-Fi"), QStringLiteral("Для WPA2 требуется от 8 до 63 байт"));
				return;
			}
			struct syn_wifi_connect conn{};
			conn.version = SYN_WIFI_ABI_VERSION;
			conn.ssid_length = static_cast<uint8_t>(ssidBytes.size());
			std::memcpy(conn.ssid, ssidBytes.constData(), conn.ssid_length);
			conn.password_length = static_cast<uint8_t>(passBytes.size());
			std::memcpy(conn.password, passBytes.constData(), conn.password_length);
			passBytes.fill(0);
			passEdit->clear();
			QByteArray input(reinterpret_cast<const char *>(&conn), sizeof(conn));
			for (volatile auto &byte : conn.password) {
				byte = 0;
			}
			QString output;
			const bool accepted = runPrivileged(this, QStringLiteral("/bin/wifi"),
			    {QStringLiteral("--connect-stdin"), device}, input, output);
			input.fill(0);
			if (!accepted) {
				if (output != QStringLiteral("WIFI_PROFILE_FAILED")) {
					QMessageBox::warning(this, QStringLiteral("Wi-Fi"),
					                     QStringLiteral("Запрос подключения отклонён. Проверьте права администратора и адаптер"));
					return;
				}
				QMessageBox::warning(this, QStringLiteral("Wi-Fi"),
				                     QStringLiteral("Запрос отправлен, но не удалось сохранить профиль выбранного адаптера"));
			}
			statusLabel->setText(QStringLiteral("Подключение к %1...").arg(QString::fromUtf8(ssidBytes)));
			QTimer::singleShot(2500, this, refreshStatus);
			QTimer::singleShot(5000, this, refreshStatus);
		});

		connect(disconnectBtn, &QPushButton::clicked, this, [adapter, refreshStatus]() {
			int fd = ::open(adapter->currentData().toByteArray().constData(), O_RDWR);
			if (fd >= 0) {
				uint32_t ver = SYN_WIFI_ABI_VERSION;
				::ioctl(fd, SYN_WIFI_IOCTL_DISCONNECT, &ver);
				::close(fd);
			}
			refreshStatus();
		});

		auto refreshAdapters = [=]() {
			const QByteArray selected = adapter->currentData().toByteArray();
			QList<QByteArray> paths;
			QList<QByteArray> candidates{QByteArray("/dev/wifi-usb")};
			for (char slot = '1'; slot <= '7'; slot++) {
				candidates.append(QByteArray("/dev/wifi-usb") + slot);
			}
			candidates.append("/dev/wifi-onboard");
			for (const QByteArray &path : candidates) {
				const int fd = ::open(path.constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
				if (fd >= 0) {
					::close(fd);
					paths.append(path);
				}
			}
			if (paths.isEmpty()) {
				const int fd = ::open("/dev/wifi", O_RDWR | O_NONBLOCK | O_CLOEXEC);
				if (fd >= 0) {
					::close(fd);
					paths.append("/dev/wifi");
				}
			}
			QList<QByteArray> listed;
			for (int i = 0; i < adapter->count(); ++i) {
				listed.append(adapter->itemData(i).toByteArray());
			}
			if (paths != listed) {
				const QSignalBlocker blocker(adapter);
				adapter->clear();
				for (const QByteArray &path : paths) {
					const QString label = path == "/dev/wifi-usb" ? QStringLiteral("USB Wi-Fi") :
					    path == "/dev/wifi-onboard" ? QStringLiteral("Встроенный Wi-Fi") :
					    numberedUsbWifi(path) ? QStringLiteral("USB Wi-Fi %1").arg(QString::fromLatin1(path.right(1))) :
					    QStringLiteral("Wi-Fi");
					adapter->addItem(label, path);
				}
				if (paths.contains(selected)) {
					adapter->setCurrentIndex(adapter->findData(selected));
				} else {
					scanTimer->stop();
					networks->clear();
					ssidEdit->clear();
					passEdit->clear();
				}
			}
			const bool present = !paths.isEmpty();
			scanBtn->setEnabled(present && !scanTimer->isActive());
			connectBtn->setEnabled(present);
			disconnectBtn->setEnabled(present);
			if (!present) {
				statusLabel->setText(QStringLiteral("Wi-Fi адаптеры не обнаружены"));
			} else if (!scanTimer->isActive() && paths != listed) {
				refreshStatus();
			}
		};
		connect(adapter, &QComboBox::currentIndexChanged, page, [=]() {
			scanTimer->stop();
			scanBtn->setEnabled(true);
			networks->clear();
			ssidEdit->clear();
			passEdit->clear();
			refreshStatus();
		});
		auto *deviceTimer = new QTimer(page);
		deviceTimer->setInterval(3000);
		connect(deviceTimer, &QTimer::timeout, page, refreshAdapters);
		const int index = tabs->addTab(page, QStringLiteral("Wi-Fi"));
		connect(tabs, &QTabWidget::currentChanged, page, [=](int current) {
			if (current == index) {
				refreshAdapters();
				if (adapter->count() && !scanTimer->isActive()) refreshStatus();
				deviceTimer->start();
			} else {
				deviceTimer->stop();
			}
		});
	}

	// Показать краткую справку о доступных действиях на рабочем столе
    static QByteArray readReport(const QString &name) {
        QFile source(name);
        return source.open(QIODevice::ReadOnly) ? source.read(16384) : QByteArray();
    }

    // Показать HDA через каталог выходов контроллера, даже если PulseAudio не запущен
    static void addHdaOutputs(QWidget *page, QFormLayout *form) {
        struct Output {
            quint32 codec, pin, config, flags;
        };
        struct Outputs {
            quint32 count;
            Output entries[8];
        };
        constexpr unsigned long queryOutputs = 0x4601;
        constexpr unsigned long selectOutput = 0x4602;
        auto *native = new QComboBox(page);
        auto *choose = new QPushButton(QStringLiteral("Выбрать выход HDA"), page);
        auto *message = new QLabel(page);
        message->setWordWrap(true);
        form->addRow(QStringLiteral("Выходы HDA"), native);
        form->addRow(choose);
        form->addRow(message);
        auto outputs = [=]() {
            if (!page->isVisible() || native->view()->isVisible()) {
                return;
            }
            const QVariant previous = native->currentData();
            const QSignalBlocker block(native);
            native->clear();
            QStringList errors;
            const auto paths = QDir(QStringLiteral("/dev")).entryList(
                {QStringLiteral("audio[0-9]*")}, QDir::System | QDir::Files, QDir::Name);
            for (const QString &name : paths) {
                const QString path = QStringLiteral("/dev/") + name;
                const QByteArray node = QFile::encodeName(path);
                const int fd = ::open(node.constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
                Outputs info = {};
                const bool read = fd >= 0 && ioctl(fd, queryOutputs, &info) == 0;
                const int error = read ? EPROTO : errno;
                if (fd >= 0) {
                    ::close(fd);
                }
                if (!read || info.count > std::size(info.entries)) {
                    errors << name + QStringLiteral(": ") + QString::fromLocal8Bit(std::strerror(error));
                    continue;
                }

                for (quint32 index = 0; index < info.count; ++index) {
                    const auto &output = info.entries[index];
                    const unsigned kind = (output.config >> 20) & 15;
                    QString label;
                    if (output.flags & 1)
                        label = QStringLiteral("HDMI / DisplayPort");
                    else if (kind == 1)
                        label = QStringLiteral("Динамики");
                    else if (kind == 2)
                        label = QStringLiteral("Наушники 3,5 мм");
                    else
                        label = QStringLiteral("Аналоговый выход");
                    label += QStringLiteral(" (%1, pin 0x%2)").arg(name).arg(output.pin, 2, 16, QLatin1Char('0'));
                    if (output.flags & 2) {
                        label += QStringLiteral(" — активен");
                    }
                    native->addItem(label, QVariantList{path, index});
                }
            }

            const int selected = native->findData(previous);
            if (selected >= 0) {
                native->setCurrentIndex(selected);
            }
            choose->setEnabled(native->count() > 0);
            message->setText(errors.isEmpty() ? (native->count() ? QString() :
                QStringLiteral("Доступных выходов HDA нет")) : errors.join(QLatin1Char('\n')));
        };
        auto *timer = new QTimer(page);
        connect(timer, &QTimer::timeout, page, outputs);
        timer->start(2000);
        connect(choose, &QPushButton::clicked, page, [=]() {
            const QVariantList data = native->currentData().toList();
            if (data.size() != 2) {
                return;
            }
            const QByteArray node = QFile::encodeName(data[0].toString());
            int index = data[1].toInt();
            int fd = ::open(node.constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK);
            const bool ok = fd >= 0 && ioctl(fd, selectOutput, &index) == 0;
            const int error = errno;
            if (fd >= 0) {
                ::close(fd);
            }
            outputs();
            if (!ok) {
                QMessageBox::warning(page, QStringLiteral("Звук"), QString::fromLocal8Bit(std::strerror(error)));
            }
        });
        QTimer::singleShot(0, page, outputs);
    }

    void buildSoundPage(QWidget *page) {
        auto *form = new QFormLayout(page);
        addHdaOutputs(page, form);
        addRecordingInputs(page, form);
        auto *device = new QComboBox(page);
        auto *gain = new QSlider(Qt::Horizontal, page);
        gain->setRange(0, 100);
        auto *level = new QLabel(page);
        auto *mute = new QCheckBox(QStringLiteral("Выключить звук"), page);
        auto *apply = new QPushButton(QStringLiteral("Применить"), page);
        auto *status = new QLabel(page);
        status->setWordWrap(true);
        form->addRow(QStringLiteral("Выход"), device);
        auto *volumeRow = new QHBoxLayout;
        volumeRow->addWidget(gain);
        volumeRow->addWidget(level);
        form->addRow(QStringLiteral("Общая громкость"), volumeRow);
        form->addRow(mute);
        form->addRow(apply);
        form->addRow(status);
        auto displayGain = [level](int value) { level->setText(QString::number(value) + "%"); };
        connect(gain, &QSlider::valueChanged, page, displayGain);
        const QString control = QStringLiteral("/proc/audio-settings");
        const auto current = readReport(control).simplified().split(' ');
        if (current.size() == 3) {
            device->addItem(QStringLiteral("Автоматически"), "auto");
            if (QFileInfo::exists("/dev/audio-hdmi")) device->addItem(QStringLiteral("HDMI"), "hdmi");
            if (QFileInfo::exists("/dev/audio-jack")) device->addItem(QStringLiteral("Наушники 3,5 мм"), "jack");
            device->setCurrentIndex(qMax(0, device->findData(QString::fromLatin1(current[0]))));
            gain->setValue(current[1].toInt());
            mute->setChecked(current[2] == "1");
            displayGain(gain->value());
            status->setText(QStringLiteral("Громкость применяется к воспроизведению. Выход меняется при следующем открытии системного звукового устройства."));
            connect(apply, &QPushButton::clicked, page, [=]() {
                const QByteArray value = device->currentData().toByteArray() + " " + QByteArray::number(gain->value()) +
                                         (mute->isChecked() ? " 1\n" : " 0\n");
                QSaveFile saved("/etc/audio.conf");
                if (!saved.open(QIODevice::WriteOnly) || saved.write(value) != value.size()) {
                    status->setText(saved.errorString());
                    return;
                }
                const QByteArray before = readReport(control);
                auto set = [&](const QByteArray &data) {
                    QFile backend(control);
                    return backend.open(QIODevice::WriteOnly | QIODevice::Unbuffered) && backend.write(data) == data.size();
                };
                if (!set(value)) { status->setText(QStringLiteral("Ядро отклонило параметры звука")); return; }
                if (!saved.commit()) { set(before); status->setText(saved.errorString()); return; }
                status->setText(QStringLiteral("Параметры звука применены и сохранены"));
            });
            return;
        }
        // PulseAudio управляет системными выходами на настольных сборках с запущенным сервером
        auto pulse = [](const QStringList &args, QByteArray *output) {
            QTemporaryFile result;
            if (output && !result.open()) return false;
            QProcess cmd;
            if (output) cmd.setStandardOutputFile(result.fileName());
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("LC_ALL", "C");
            cmd.setProcessEnvironment(env);
            cmd.start(QFileInfo::exists("/usr/bin/pactl") ? "/usr/bin/pactl" : "/bin/pactl", args);
            if (!cmd.waitForFinished(1200) || cmd.exitCode() || cmd.exitStatus() != QProcess::NormalExit) return false;
            if (output) *output = result.readAll().trimmed();
            return true;
        };
        auto outputTitle = [](const QByteArray &id) {
            return id == "vault" ? QStringLiteral("Наушники XiiSound Vault USB") : QString::fromUtf8(id);
        };
        QByteArray sinks, selected;
        if (pulse({"list", "short", "sinks"}, &sinks) && pulse({"get-default-sink"}, &selected)) {
            for (const auto &row : sinks.split('\n')) {
                const auto fields = row.split('\t');
                if (fields.size() >= 2) device->addItem(outputTitle(fields[1]), fields[1]);
            }
            device->setCurrentIndex(qMax(0, device->findData(selected)));
        }
        // При отсутствии сервера работаем с реальным PCM контроллера текущего сеанса
        if (!device->count()) {
            auto nativeLevel = [device](unsigned long op, quint32 *v) {
                QByteArray node = device->currentData().toByteArray();
                int fd = ::open(node.constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK);
                if (fd < 0) return false;
                bool ok = ioctl(fd, op, v) == 0;
                ::close(fd);
                return ok;
            };
            const QStringList names = QDir("/dev").entryList({"audio[0-9]*"}, QDir::System | QDir::Files, QDir::Name);
            struct stat active = {};
            const bool known = ::stat("/dev/dsp", &active) == 0;
            for (const QString &name : names) {
                QByteArray node = "/dev/" + QFile::encodeName(name);
                device->addItem("HDA PCM " + name, node);
                struct stat st = {};
                if (known && !::stat(node.constData(), &st) && st.st_rdev == active.st_rdev)
                    device->setCurrentIndex(device->count() - 1);
            }
            auto refreshNative = [=]() {
                quint32 v[2] = {};
                bool ok = device->count() && nativeLevel(0x4603, v) && v[0] <= 100 && v[1] <= 1;
                if (ok) { gain->setValue(int(v[0])); mute->setChecked(v[1] != 0); }
                displayGain(gain->value());
                gain->setEnabled(ok);
                mute->setEnabled(ok);
                apply->setEnabled(ok);
                status->setText(ok ? QStringLiteral("Громкость PCM выбранного контроллера HDA") :
                                     QStringLiteral("Управление громкостью недоступно"));
                return ok;
            };
            connect(device, &QComboBox::currentIndexChanged, page, refreshNative);
            connect(apply, &QPushButton::clicked, page, [=]() {
                quint32 v[2] = {quint32(gain->value()), quint32(mute->isChecked())};
                bool ok = nativeLevel(0x4604, v);
                if (!refreshNative() || !ok || gain->value() != int(v[0]) || mute->isChecked() != bool(v[1]))
                    status->setText(QStringLiteral("Не удалось применить громкость HDA"));
            });
            refreshNative();
            return;
        }
        auto refresh = [=]() {
            QByteArray volume, muted;
            QString sink = device->currentData().toString();
            bool ok = !sink.isEmpty() && pulse({"get-sink-volume", sink}, &volume) && pulse({"get-sink-mute", sink}, &muted);
            if (ok) {
                int pct = volume.indexOf('%');
                int first = pct;
                while (first > 0 && volume[first - 1] >= '0' && volume[first - 1] <= '9') --first;
                ok = pct > first && (muted.endsWith("yes") || muted.endsWith("no"));
                if (ok) { gain->setValue(volume.mid(first, pct - first).toInt()); mute->setChecked(muted.endsWith("yes")); }
            }
            displayGain(gain->value());
            gain->setEnabled(ok); mute->setEnabled(ok); apply->setEnabled(ok);
            status->setText(ok ? QString() : QStringLiteral("Нет доступного выхода PulseAudio"));
        };
        // Не сбрасывать выбор, пока пользователь не нажал «Применить».
        connect(device, &QComboBox::activated, page, [device] {
            device->setProperty("pendingSink", device->currentData());
        });
        auto *scan = new QTimer(page);
        connect(scan, &QTimer::timeout, page, [=] {
            if (!page->isVisible() || device->view()->isVisible()) return;
            scan->stop();
            audioCommand(page, {"list", "short", "sinks"}, [=](bool ok, const QByteArray &list) {
                scan->start(2000);
                if (!ok || device->view()->isVisible()) return;
                const auto active = device->currentData();
                QList<QByteArray> ids;
                for (const auto &line : list.split('\n')) {
                    const auto id = line.split('\t').value(1);
                    if (!id.isEmpty()) ids.append(id);
                }
                bool changed = ids.size() != device->count();
                for (int i = 0; !changed && i < ids.size(); ++i)
                    changed = ids[i] != device->itemData(i).toByteArray();
                if (!changed) return;
                if (!ids.contains(device->property("pendingSink").toByteArray()))
                    device->setProperty("pendingSink", QVariant());
                {
                    QSignalBlocker pause(device);
                    device->clear();
                    for (const auto &id : ids) device->addItem(outputTitle(id), id);
                    device->setCurrentIndex(qMax(0, device->findData(active)));
                }
                refresh();
                // После регистрации нового выхода сервер может восстановить предпочтение.
                QTimer::singleShot(600, page, [=] {
                    audioCommand(page, {"get-default-sink"}, [=](bool ready, const QByteArray &id) {
                        if (!ready || device->view()->isVisible() || device->property("pendingSink").isValid()) return;
                        const int index = device->findData(id);
                        if (index >= 0) device->setCurrentIndex(index);
                    });
                });
            });
        });
        scan->start(2000);
        connect(device, &QComboBox::currentIndexChanged, page, refresh);
        refresh();
        connect(apply, &QPushButton::clicked, page, [=]() {
            QString sink = device->currentData().toString();
            bool ok = pulse({"set-sink-volume", sink, QString::number(gain->value()) + "%"}, nullptr) &&
                      pulse({"set-sink-mute", sink, mute->isChecked() ? "1" : "0"}, nullptr) &&
                      pulse({"set-default-sink", sink}, nullptr);
            if (ok) {
                QSettings("SynapseOS", "Desktop").setValue("playback/sink", sink);
                device->setProperty("pendingSink", QVariant());
            }
            refresh();
            status->setText(ok ? QStringLiteral("Параметры звука применены") : QStringLiteral("Ошибка управления PulseAudio"));
        });
    }

    void buildAboutPage(QWidget *page) {
        auto *layout = new QVBoxLayout(page);
        auto *summary = new QPlainTextEdit(page);
        summary->setReadOnly(true);
        summary->setAccessibleName(QStringLiteral("Оборудование и датчики"));
        summary->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        layout->addWidget(summary);
        auto *update = new QPushButton(QStringLiteral("Обновить показания"), page);
        layout->addWidget(update);
        auto refresh = [summary]() {
            QStringList lines;
            lines << QStringLiteral("SynapseOS · Labwc и Qt 6") << QSysInfo::currentCpuArchitecture();
            auto fields = [](const QByteArray &text) {
                QHash<QByteArray, QByteArray> values;
                for (const auto &line : text.split('\n')) {
                    auto items = line.simplified().split(' ');
                    if (items.size() >= 2) values.insert(items[0], items[1]);
                }
                return values;
            };
            unsigned cores = 0;
            QByteArray model, implementer, part;
            for (const auto &row : readReport("/proc/cpuinfo").split('\n')) {
                int colon = row.indexOf(':');
                if (colon < 0) continue;
                QByteArray key = row.left(colon).trimmed(), value = row.mid(colon + 1).trimmed();
                if (key == "processor") ++cores;
                if (key == "model name") model = value;
                if (key == "CPU implementer") implementer = value;
                if (key == "CPU part") part = value;
            }
            if (model.isEmpty() && implementer == "0x41" && part == "0xd03") model = "ARM Cortex-A53";
            if (!model.isEmpty()) lines << QString::fromUtf8(model);
            if (cores) lines << QStringLiteral("Логических процессоров: %1").arg(cores);
            const auto sd = fields(readReport("/proc/storage"));
            if (sd.value("clock_hz").toUInt()) lines << QStringLiteral("microSD: %1 МГц, шина %2 бит")
                .arg(sd.value("clock_hz").toUInt() / 1000000).arg(sd.value("bus_width").toUInt());
            const auto memory = fields(readReport("/proc/meminfo"));
            if (memory.contains("MemTotal:")) {
                lines << QStringLiteral("ОЗУ: %1 МиБ всего, %2 МиБ доступно")
                    .arg(memory["MemTotal:"].toULongLong() / 1024).arg(memory["MemAvailable:"].toULongLong() / 1024);
            }
            lines << "" << QStringLiteral("Датчики температуры");
            const auto zones = readReport("/proc/thermal").trimmed().split('\n');
            if (zones.size() <= 1) lines << QStringLiteral("Нет показаний");
            for (const auto &zone : zones.mid(1)) {
                auto part = zone.simplified().split(' ');
                if (part.size() == 3) {
                    bool valid = false;
                    double degrees = part[1].toLongLong(&valid) / 1000.0;
                    lines << QString::fromUtf8(part[0]) + "   " +
                        (part[2] == "0" && valid ? QString::number(degrees, 'f', 1) + QStringLiteral(" °C") : QStringLiteral("нет показания"));
                }
            }
            const auto clocks = fields(readReport("/proc/power"));
            const auto rate = clocks.value("arm_measured_hz").toULongLong();
            if (rate) lines << QStringLiteral("Частота CPU: %1 МГц (диапазон %2-%3 МГц)")
                .arg(rate / 1000000).arg(clocks.value("arm_min_hz").toULongLong() / 1000000)
                .arg(clocks.value("arm_max_hz").toULongLong() / 1000000);
            if (clocks.value("firmware_throttle_valid") == "1") {
                const auto flags = clocks.value("firmware_throttle_flags").toUInt(nullptr, 0);
                auto yes = [](bool active) { return active ? QStringLiteral("да") : QStringLiteral("нет"); };
                lines << QStringLiteral("Пониженное напряжение: сейчас %1, с момента загрузки %2").arg(yes(flags & 1), yes(flags & (1u << 16)));
                lines << QStringLiteral("Троттлинг: сейчас %1, с момента загрузки %2").arg(yes(flags & 4), yes(flags & (1u << 18)));
            }
            auto media = readReport("/proc/media").trimmed();
            if (!media.isEmpty()) lines << "" << QStringLiteral("Дисплей и звук") << QString::fromUtf8(media);
            lines << "" << QStringLiteral("Print Screen: снимок экрана. Alt+Tab: переключение окон. Alt+Shift: раскладка.");
            summary->setPlainText(lines.join('\n'));
        };
        connect(update, &QPushButton::clicked, page, refresh);
        refresh();
    }
};

// Открыть настройки в уже загруженной Qt-сессии меню и освободить окно при закрытии
void MenuWindow::openSettings() {
	if (!settingsWindow) {
		settingsWindow = new SettingsWindow();
		settingsWindow->setAttribute(Qt::WA_DeleteOnClose);
	}
	settingsWindow->showNormal();
	settingsWindow->raise();
	settingsWindow->activateWindow();
	hide();
}


// Передать переключение уже запущенному меню без загрузки графической библиотеки
static bool notifyMenu(char command) {
	const char *runtime = std::getenv("XDG_RUNTIME_DIR");
	if (runtime == nullptr || runtime[0] == 0) {
		return false;
	}

	sockaddr_un address{};
	address.sun_family = AF_UNIX;
	if (std::snprintf(address.sun_path, sizeof(address.sun_path), "%s/synapse-desktop-menu",
	                  runtime) >= static_cast<int>(sizeof(address.sun_path))) {
		return false;
	}

	int descriptor = socket(AF_UNIX, SOCK_STREAM, 0);
	if (descriptor < 0) {
		return false;
	}

	bool delivered = connect(descriptor, reinterpret_cast<sockaddr *>(&address),
	                         sizeof(address)) == 0 &&
	                 send(descriptor, &command, 1, MSG_NOSIGNAL) == 1;
	int error = errno;
	close(descriptor);
	errno = error;
	return delivered;
}

// Открыть сокет меню в каталоге сеанса, сохранив действующую службу при повторном запуске
static int listenMenu(QByteArray &path, char command, bool &delivered) {
	const QByteArray runtime = qgetenv("XDG_RUNTIME_DIR");
	if (runtime.isEmpty()) {
		return -1;
	}

	path = runtime + "/synapse-desktop-menu";
	sockaddr_un address{};
	address.sun_family = AF_UNIX;
	if (size_t(path.size()) >= sizeof(address.sun_path)) {
		return -1;
	}
	std::memcpy(address.sun_path, path.constData(), size_t(path.size()) + 1);

	const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (fd < 0) {
		return -1;
	}
	auto bindSocket = [&]() { return bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)); };
	if (bindSocket() < 0) {
		if (errno != EADDRINUSE && errno != EEXIST) {
			close(fd);
			return -1;
		}
		delivered = notifyMenu(command);
		struct stat st{};
		if (delivered || errno != ECONNREFUSED || lstat(path.constData(), &st) < 0 ||
		    !S_ISSOCK(st.st_mode) || unlink(path.constData()) < 0 || bindSocket() < 0) {
			close(fd);
			return -1;
		}
	}
	if (listen(fd, 8) < 0) {
		unlink(path.constData());
		close(fd);
		return -1;
	}
	return fd;
}

// Qt следит за готовностью соединений, не задерживая отрисовку окна
static void watchMenu(int fd, QMainWindow *initial) {
	auto menu = std::make_shared<QPointer<QMainWindow>>(initial);
	auto *listener = new QSocketNotifier(fd, QSocketNotifier::Read, qApp);
	// Сначала принимаем команды панели, отложенная подготовка уступает первому открытию
	if (!initial) {
		QTimer::singleShot(1500, listener, [menu, listener] {
			QObject::connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::aboutToBlock,
			                 listener, [menu] {
				if (!menu->isNull()) {
					return;
				}

				QElapsedTimer elapsed;
				elapsed.start();
				auto *window = new MenuWindow();
				*menu = window;
				window->prepare();
				std::fprintf(stderr, "menu: prepare_ms=%lld\n", static_cast<long long>(elapsed.elapsed()));
			}, Qt::SingleShotConnection);
		});
	}

	QObject::connect(listener, &QSocketNotifier::activated, qApp, [fd, menu]() {
		int client = accept4(fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
		if (client < 0) {
			return;
		}

		auto *input = new QSocketNotifier(client, QSocketNotifier::Read, qApp);
		QObject::connect(input, &QObject::destroyed, [client]() { close(client); });
		QObject::connect(input, &QSocketNotifier::activated, input, [client, input, menu]() {
			char command;
			const ssize_t n = recv(client, &command, 1, 0);
			if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
				return;
			}
			input->setEnabled(false);
			input->deleteLater();
			if (n == 1 && command == 'T') {
				if (menu->isNull()) {
					QElapsedTimer elapsed;
					elapsed.start();
					*menu = new MenuWindow();
					if (elapsed.elapsed() >= 500)
						std::fprintf(stderr, "menu: create_ms=%lld\n", static_cast<long long>(elapsed.elapsed()));
				}
				auto *window = menu->data();
				if (window->isVisible()) {
					window->hide();
				} else {
					window->show();
					window->raise();
					window->activateWindow();
				}
			}
		});
		QTimer::singleShot(1000, input, &QObject::deleteLater);
	});
}

// В тесте записываем монотонные отметки и печатаем их только после закрытия окна
static long long startupMicros(bool enabled) {
    if (!enabled) return 0;
    struct timespec stamp = {};
    if (clock_gettime(CLOCK_MONOTONIC, &stamp) != 0) return 0;
    return stamp.tv_sec * 1000000LL + stamp.tv_nsec / 1000;
}

// Выбрать меню программ либо окно настроек и проверить его в госте
int main(int argc, char **argv) {
	if (argc == 2 && std::strcmp(argv[1], "--logout") == 0) {
		return endDesktopSession() ? 0 : 1;
	}

	const bool timing = std::getenv("SYNAPSE_PI_WINDOW_TIMING") != nullptr;
	const auto entered = startupMicros(timing);
	const bool notificationClient = argc == 4 && std::strcmp(argv[1], "--notify") == 0;
	bool settingsMode = false;
	bool monitorMode = false;
	QString subsystem;
	bool selfTest = false;
	bool serviceMode = false;
	for (int index = 1; index < argc; index++) {
		settingsMode |= std::strcmp(argv[index], "--settings") == 0;
		monitorMode |= std::strcmp(argv[index], "--monitor") == 0;
		if (std::strncmp(argv[index], "--subsystem=", 12) == 0) {
			subsystem = QString::fromUtf8(argv[index] + 12);
			settingsMode = true;
		}
		selfTest |= std::strcmp(argv[index], "--self-test") == 0;
		serviceMode |= std::strcmp(argv[index], "--menu-service") == 0;
	}

	if (!notificationClient && !settingsMode && !monitorMode && !selfTest && !serviceMode && notifyMenu('T')) {
		return 0;
	}

	QApplication application(argc, argv);
	const auto qtReady = startupMicros(timing);
	application.setStyle(QStringLiteral("Fusion"));
	applyDesktopPalette(desktopTheme());
	if (notificationClient) {
		auto request = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
		    QStringLiteral("/org/freedesktop/Notifications"), QStringLiteral("org.freedesktop.Notifications"),
		    QStringLiteral("Notify"));
		request.setArguments({QStringLiteral("synapse-desktop"), 0U, QString(), QString::fromUtf8(argv[2]),
		    QString::fromUtf8(argv[3]), QStringList(), QVariantMap(), -1});
		const QDBusMessage reply = QDBusConnection::sessionBus().call(request, QDBus::Block, 5000);
		if (reply.type() != QDBusMessage::ReplyMessage) {
			std::fprintf(stderr, "%s: %s\n", qPrintable(reply.errorName()), qPrintable(reply.errorMessage()));
			return 1;
		}
		return 0;
	}
	auto *notifications = new DesktopNotifications(&application);
	if (serviceMode && !notifications->start()) {
		std::fprintf(stderr, "D-Bus notification service is unavailable\n");
	}
	QByteArray menuPath;
	bool delivered = false;
	int menuFd = (!settingsMode && !monitorMode && !selfTest) ?
	    listenMenu(menuPath, serviceMode ? 'P' : 'T', delivered) : -1;
	if (delivered) {
		return 0;
	}
	bool persistent = menuFd >= 0;
	if (serviceMode && !persistent) {
		return 1;
	}
	if (serviceMode) {
		watchUsbAudio(&application, "/dev/usbmic0", "hollyland", false, 2);
		watchUsbAudio(&application, "/dev/usbmic1", "vault_mic", false, 1);
		watchUsbAudio(&application, "/dev/usbphones0", "vault", true, 2);
	}
	application.setQuitOnLastWindowClosed(!persistent);
	const auto paletteReady = startupMicros(timing);
	QMainWindow *window = serviceMode ? nullptr : monitorMode ? static_cast<QMainWindow *>(new MonitorWindow()) :
	    settingsMode ? static_cast<QMainWindow *>(new SettingsWindow(subsystem)) :
	                   static_cast<QMainWindow *>(new MenuWindow());
	const auto built = startupMicros(timing);
	if (!serviceMode) {
		window->show();
	}
	const auto shown = startupMicros(timing);
	if (persistent) {
		watchMenu(menuFd, window);
	}

	if (selfTest) {
		auto *menu = settingsMode || monitorMode ? nullptr : static_cast<MenuWindow *>(window);
		if (menu) {
			menu->startSearchTest();
		}
		auto *check = new QTimer(&application);
		QElapsedTimer elapsed;
		elapsed.start();
		QObject::connect(check, &QTimer::timeout, &application, [=, &application] {
			if (menu && !menu->ready() && elapsed.elapsed() < 10000) {
				return;
			}
			check->stop();
			const bool ready = monitorMode ? static_cast<MonitorWindow *>(window)->ready() :
			    settingsMode ? static_cast<SettingsWindow *>(window)->ready() : menu->finishSearchTest();
			std::puts(ready ? "SYNAPSE_DESKTOP_PASS" : "SYNAPSE_DESKTOP_FAIL");
			application.exit(ready ? 0 : 1);
		});
		check->start(menu ? 50 : 1500);
	}

	if (timing && (settingsMode || monitorMode)) {
		std::fprintf(stderr, "%s_PHASE pid=%ld main_us=%lld qt_us=%lld palette_us=%lld built_us=%lld show_us=%lld\n",
		            monitorMode ? "MONITOR" : "SETTINGS", static_cast<long>(getpid()), entered, qtReady, paletteReady, built, shown);
	}
	const int result = application.exec();
	if (persistent) {
		unlink(menuPath.constData());
		close(menuFd);
	}
	return result;
}
