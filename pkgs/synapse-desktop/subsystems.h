// subsystems.h: Настройки установленных подсистем SynapseOS Desktop
// Автор: Елчинян Арен Артурович, 2026. AMD64, ABI Qt6 и POSIX
// Подсистема: графическая оболочка. Первое изменение: 21.11.2026. Последнее изменение: 16.12.2026. Общедоступно
#pragma once
#include "../labwc/posix-profile.h"
#include <QRegularExpression>
#include <QDoubleSpinBox>
#include <QCompleter>
#include <QtEndian>
#include <QFontInfo>
#include <QLocale>
#include <QMap>
#include <QFileDialog>
#include <QInputDialog>
#include <QScrollArea>
#include <QSpinBox>
#include <QSignalBlocker>
#include <climits>
#include <sys/file.h>

// Записывать только существующий файл, настройки Android разделяются с работающими окнами
static bool writeSubsystemFile(const QString &path, const QByteArray &bytes, bool profile = false) {
	if (geteuid() != 0 && path.startsWith(QStringLiteral("/proc/"))) {
		QString output;
		return runPrivileged(nullptr, QStringLiteral("/bin/tee"), {path}, bytes, output);
	}
	QFile file(path);
	if (!file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly | QIODevice::Unbuffered)) {
		return false;
	}
	if (profile && flock(file.handle(), LOCK_EX) != 0) {
		return false;
	}
	if (file.write(bytes) != bytes.size() || !file.flush()) {
		return false;
	}
	return !profile || (file.resize(bytes.size()) && fsync(file.handle()) == 0);
}

// Сохранить профиль POSIX для следующего графического входа пользователя
static void posixControls(QWidget *page, QFormLayout *form) {
	const QString home = QDir::homePath();
	const posix_profile profile = read_posix_profile(QFile::encodeName(home).constData());
	auto *mask = new QLineEdit(page);
	mask->setPlaceholderText(QStringLiteral("Наследовать"));
	mask->setMaxLength(3);
	if (profile.mask >= 0) {
		mask->setText(QString::number(profile.mask, 8).rightJustified(3, '0'));
	}
	form->addRow(QStringLiteral("Маска создания файлов (umask)"), mask);
	struct rlimit limit;
	auto *files = new QSpinBox(page);
	const bool limits = getrlimit(RLIMIT_NOFILE, &limit) == 0 && limit.rlim_max >= 128;
	files->setRange(0, limits ? int(qMin<rlim_t>(INT_MAX, limit.rlim_max)) : 0);
	files->setSpecialValueText(QStringLiteral("Наследовать"));
	files->setValue(profile.files);
	files->setEnabled(limits);
	form->addRow(QStringLiteral("Открытых файлов на процесс"), files);

	auto *memory = new QComboBox(page);
	memory->addItem(QStringLiteral("Без отдельного ограничения"), 0);
	memory->addItem(QStringLiteral("Экономный режим, 512 МиБ"), 512);
	memory->addItem(QStringLiteral("Стандартный режим, 2 ГиБ"), 2048);
	memory->addItem(QStringLiteral("Большие задачи, 4 ГиБ"), 4096);
	const int memoryIndex = memory->findData(static_cast<int>(profile.memory_mib));
	memory->setCurrentIndex(memoryIndex >= 0 ? memoryIndex : 0);
	memory->setToolTip(QStringLiteral("Мягкий RLIMIT_AS для каждого процесса нового графического сеанса"));
	form->addRow(QStringLiteral("Память на процесс"), memory);

	auto *populate = new QComboBox(page);
	populate->addItem(QStringLiteral("Ленивое выделение памяти"), 0);
	populate->addItem(QStringLiteral("Выделять страницы сразу"), 1);
	populate->setCurrentIndex(profile.populate ? 1 : 0);
	populate->setToolTip(QStringLiteral("Ленивый режим выделяет память при первом обращении к странице"));
	form->addRow(QStringLiteral("Выделение памяти"), populate);

	auto *nice = new QSpinBox(page);
	nice->setRange(-20, 19);
	nice->setValue(profile.nice);
	form->addRow(QStringLiteral("Приоритет процессов (nice)"), nice);

	auto *stack = new QSpinBox(page);
	stack->setRange(0, 4096);
	stack->setSpecialValueText(QStringLiteral("Без отдельного ограничения"));
	stack->setSuffix(QStringLiteral(" МиБ"));
	stack->setValue(static_cast<int>(profile.stack_mib));
	form->addRow(QStringLiteral("Размер стека на процесс"), stack);

	auto *apply = new QPushButton(QStringLiteral("Сохранить для следующего входа"), page);
	form->addRow(apply);
	auto *status = new QLabel(page);
	status->setWordWrap(true);
	form->addRow(status);
	QObject::connect(apply, &QPushButton::clicked, page, [=]() {
		const QString text = mask->text().trimmed();
		bool valid = false;
		const int mode = text.isEmpty() ? -1 : text.toInt(&valid, 8);
		if ((!text.isEmpty() && (!valid || text.contains(QRegularExpression("[^0-7]")))) ||
		    (files->value() && files->value() < 128)) {
			QMessageBox::warning(page, "POSIX", QStringLiteral("Укажите маску от 000 до 777 и лимит от 128 или выберите наследование"));
			return;
		}
		char path[128];
		posix_profile_path(path);
		QSaveFile file(QString::fromLatin1(path));
		const QByteArray data = "mask=" + QByteArray::number(mode) + "\nfiles=" +
		                        QByteArray::number(files->value()) + "\nmemory=" +
		                        QByteArray::number(memory->currentData().toInt()) + "\npopulate=" +
		                        QByteArray::number(populate->currentData().toInt()) + "\nnice=" +
		                        QByteArray::number(nice->value()) + "\nstack=" +
		                        QByteArray::number(stack->value()) + "\n";
		if (!file.open(QIODevice::WriteOnly) ||
		    !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
		    file.write(data) != data.size() || !file.commit()) {
			status->setText(QStringLiteral("Не удалось сохранить профиль сеанса"));
			return;
		}
		status->setText(QStringLiteral("Параметры будут применены при следующем входе"));
	});

	struct PosixNumberOption {
		const char *path;
		const char *label;
		int minimum;
		int maximum;
		const char *suffix;
	};

	auto numberControls = [page, form](const PosixNumberOption *settings, int count) {
		for (int i = 0; i < count; i++) {
			const QString path = QString::fromUtf8(settings[i].path);
			QFile file(path);
			bool valid = false;
			int current = settings[i].minimum;
			if (file.open(QIODevice::ReadOnly)) {
				current = file.read(32).trimmed().toInt(&valid);
			}
			auto *value = new QSpinBox(page);
			value->setRange(settings[i].minimum, settings[i].maximum);
			value->setValue(valid ? current : settings[i].minimum);
			if (settings[i].suffix != nullptr) {
				value->setSuffix(QString::fromUtf8(settings[i].suffix));
			}
			value->setEnabled(valid && QFileInfo(path).isWritable());
			if (!valid) {
				value->setToolTip(QStringLiteral("Ядро не предоставляет этот параметр"));
			}
			form->addRow(QString::fromUtf8(settings[i].label), value);
			QObject::connect(value, &QSpinBox::editingFinished, page, [=]() {
				const QByteArray requested = QByteArray::number(value->value()) + "\n";
				QFile actual(path);
				const bool ok = writeSubsystemFile(path, requested);
				if (actual.open(QIODevice::ReadOnly)) {
					value->setValue(actual.read(32).trimmed().toInt());
				}
				if (!ok) {
					QMessageBox::warning(page, "POSIX", QStringLiteral("Ядро отклонило значение."));
				}
			});
		}
	};
	static const PosixNumberOption network[] = {
		{"/proc/sys/net/core/rmem_default", "Буфер приёма по умолчанию", 1, INT_MAX, " Б"},
		{"/proc/sys/net/core/rmem_max", "Предельный буфер приёма", 1, INT_MAX, " Б"},
		{"/proc/sys/net/core/wmem_default", "Буфер передачи по умолчанию", 1, INT_MAX, " Б"},
		{"/proc/sys/net/core/wmem_max", "Предельный буфер передачи", 1, INT_MAX, " Б"},
		{"/proc/sys/net/ipv4/tcp_keepalive_time", "TCP keepalive", 10, 86400, " с"},
		{"/proc/sys/net/ipv4/tcp_fin_timeout", "Завершение TCP", 1, 600, " с"},
		{"/proc/sys/net/ipv4/ip_forward", "Маршрутизация IPv4, 0 или 1", 0, 1, nullptr},
	};
	numberControls(network, sizeof(network) / sizeof(network[0]));
}

// Добавить реальные пределы ядра, памяти и планировщика POSIX
static void posixKernelControls(QWidget *page, QFormLayout *form) {
	struct KernelNumberOption {
		const char *path;
		const char *label;
		int minimum;
		int maximum;
		const char *suffix;
	};
	static const KernelNumberOption settings[] = {
		{"/proc/sys/kernel/pid_max", "Максимум процессов", 32768, 4194304, nullptr},
		{"/proc/sys/kernel/threads-max", "Максимум потоков", 1024, INT_MAX, nullptr},
		{"/proc/sys/kernel/sched_rt_period_us", "Период планировщика RT", 1000, INT_MAX, " мкс"},
		{"/proc/sys/kernel/sched_rt_runtime_us", "Время RT в периоде", -1, INT_MAX, " мкс"},
		{"/proc/sys/vm/swappiness", "Использование подкачки", 0, 100, "%"},
		{"/proc/sys/vm/dirty_background_ratio", "Фоновая запись страниц", 1, 90, "%"},
		{"/proc/sys/vm/dirty_ratio", "Блокирующая запись страниц", 1, 90, "%"},
		{"/proc/sys/vm/max_map_count", "Отображений памяти на процесс", 65530, INT_MAX, nullptr},
	};
	for (const KernelNumberOption &setting : settings) {
		const QString path = QString::fromUtf8(setting.path);
		QFile file(path);
		bool valid = false;
		int current = setting.minimum;
		if (file.open(QIODevice::ReadOnly)) {
			current = file.read(32).trimmed().toInt(&valid);
		}
		auto *value = new QSpinBox(page);
		value->setRange(setting.minimum, setting.maximum);
		value->setValue(valid ? current : setting.minimum);
		if (setting.suffix != nullptr) {
			value->setSuffix(QString::fromUtf8(setting.suffix));
		}
		value->setEnabled(valid && QFileInfo(path).isWritable());
		if (!valid) {
			value->setToolTip(QStringLiteral("Ядро не предоставляет этот параметр"));
		}
		form->addRow(QString::fromUtf8(setting.label), value);
		QObject::connect(value, &QSpinBox::editingFinished, page, [=]() {
			const QByteArray requested = QByteArray::number(value->value()) + "\n";
			const bool ok = writeSubsystemFile(path, requested);
			QFile actual(path);
			if (actual.open(QIODevice::ReadOnly)) {
				value->setValue(actual.read(32).trimmed().toInt());
			}
			if (!ok) {
				QMessageBox::warning(page, "POSIX", QStringLiteral("Ядро отклонило значение."));
			}
		});
	}
}

// Название и значок берутся из ярлыка, который создаёт установщик
static QString androidTitle(const QString &package, const QString &profile, QIcon *icon) {
	const QString id = profile == QStringLiteral("main") ? package : package + QLatin1Char('.') + profile;
	QFile file(QStringLiteral("/usr/share/applications/%1.desktop").arg(id));
	QString title = package;
	if (file.open(QIODevice::ReadOnly)) {
		for (const QByteArray &line : file.read(4096).split('\n')) {
			if (line.startsWith("Name=")) {
				title = QString::fromUtf8(line.mid(5));
			} else if (line.startsWith("Icon=/")) {
				*icon = QIcon(QString::fromUtf8(line.mid(5)));
			}
		}
	}
	return title;
}

// Показать разрешения одной установки и сохранить решения пользователя
static void androidPermissions(QWidget *parent, const QString &title, const QString &package, const QString &profile) {
	QProcess query;
	query.start(QStringLiteral("/bin/android-run"), {QStringLiteral("--permissions"), package, profile});
	if (!query.waitForFinished(10000) || query.exitStatus() != QProcess::NormalExit || query.exitCode()) {
		QMessageBox::warning(parent, QStringLiteral("Android"), QStringLiteral("Не удалось прочитать разрешения."));
		return;
	}
	QDialog dialog(parent);
	dialog.setWindowTitle(QStringLiteral("Разрешения: ") + title);
	auto *layout = new QVBoxLayout(&dialog);
	auto *form = new QFormLayout();
	layout->addLayout(form);
	QList<QPair<QString, QComboBox *>> rows;
	for (const QByteArray &line : query.readAllStandardOutput().split('\n')) {
		const QList<QByteArray> fields = line.split('\t');
		if (fields.size() != 3) {
			continue;
		}
		auto *choice = new QComboBox(&dialog);
		choice->addItem(QStringLiteral("Спрашивать"), QStringLiteral("ask"));
		choice->addItem(QStringLiteral("Разрешено"), QStringLiteral("allow"));
		choice->addItem(QStringLiteral("Запрещено"), QStringLiteral("deny"));
		choice->setCurrentIndex(qMax(0, choice->findData(QString::fromUtf8(fields[1]))));
		choice->setProperty("saved", choice->currentIndex());
		auto *label = new QLabel(QString::fromUtf8(fields[2]), &dialog);
		label->setTextFormat(Qt::PlainText);
		label->setWordWrap(true);
		form->addRow(label, choice);
		rows.append({QString::fromUtf8(fields[0]), choice});
	}
	if (rows.isEmpty()) {
		layout->addWidget(new QLabel(QStringLiteral("Приложение не запрашивает особых разрешений."), &dialog));
	}
	auto *buttons = new QDialogButtonBox(&dialog);
	if (!rows.isEmpty()) {
		buttons->addButton(QStringLiteral("Сохранить"), QDialogButtonBox::AcceptRole);
	}
	buttons->addButton(QStringLiteral("Закрыть"), QDialogButtonBox::RejectRole);
	layout->addWidget(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	for (const auto &row : rows) {
		if (row.second->currentIndex() == row.second->property("saved").toInt()) {
			continue;
		}
		if (QProcess::execute(QStringLiteral("/bin/android-run"), {QStringLiteral("--set-permission"), package, profile,
		        row.first, row.second->currentData().toString()})) {
			QMessageBox::warning(parent, QStringLiteral("Android"), QStringLiteral("Не удалось сохранить разрешение."));
			return;
		}
	}
}

// Управлять установленными приложениями Android и их клонами
static void androidPackages(QWidget *parent) {
	enum { Package = Qt::UserRole, Profile };
	auto *dialog = new QDialog(parent);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowTitle(QStringLiteral("Приложения Android"));
	dialog->resize(640, 440);
	auto *layout = new QVBoxLayout(dialog);
	auto *list = new QListWidget(dialog);
	list->setIconSize(QSize(32, 32));
	layout->addWidget(list);
	auto *actions = new QHBoxLayout();
	auto *storage = new QHBoxLayout();
	layout->addLayout(actions);
	layout->addLayout(storage);
	auto button = [dialog](QHBoxLayout *row, const QString &title) {
		auto *created = new QPushButton(title, dialog);
		row->addWidget(created);
		return created;
	};
	auto *open = button(actions, QStringLiteral("Открыть"));
	auto *stop = button(actions, QStringLiteral("Остановить"));
	auto *install = button(actions, QStringLiteral("Установить…"));
	auto *clone = button(actions, QStringLiteral("Клонировать…"));
	auto *access = button(storage, QStringLiteral("Разрешения…"));
	auto *cache = button(storage, QStringLiteral("Очистить кэш"));
	auto *data = button(storage, QStringLiteral("Стереть данные…"));
	auto *remove = button(storage, QStringLiteral("Удалить…"));
	auto *status = new QLabel(dialog);
	status->setWordWrap(true);
	status->setTextFormat(Qt::PlainText);
	layout->addWidget(status);

	auto refresh = [=]() {
		QFile registry(QStringLiteral("/synapse/subsys/android/packages/identities"));
		if (registry.exists() && !registry.open(QIODevice::ReadOnly)) {
			status->setText(QStringLiteral("Не удалось прочитать список установок."));
			return;
		}
		const auto *current = list->currentItem();
		const QString selected = current ? current->data(Package).toString() + '\t' + current->data(Profile).toString() :
		    QString();
		list->clear();
		while (registry.isOpen() && !registry.atEnd()) {
			const QList<QByteArray> fields = registry.readLine().simplified().split(' ');
			if (fields.size() != 5 && fields.size() != 7 && fields.size() != 8) {
				continue;
			}
			const QString package = QString::fromUtf8(fields[3]);
			const QString profile = fields.size() >= 7 ? QString::fromUtf8(fields[5]) : QStringLiteral("main");
			QIcon icon = QApplication::style()->standardIcon(QStyle::SP_FileIcon);
			const QString title = androidTitle(package, profile, &icon);
			auto *item = new QListWidgetItem(icon, title + QStringLiteral("\n") + package, list);
			item->setData(Package, package);
			item->setData(Profile, profile);
			if (selected == package + '\t' + profile) {
				list->setCurrentItem(item);
			}
		}
		if (list->count() && !list->currentItem()) {
			list->setCurrentRow(0);
		}
		for (auto *control : {open, stop, access, cache, data, remove}) {
			control->setEnabled(list->currentItem() != nullptr);
		}
		if (!list->count()) {
			status->setText(QStringLiteral("Приложений пока нет. Нажмите «Установить…» и выберите файл APK."));
		}
	};
	auto title = [=]() {
		return list->currentItem()->text().section('\n', 0, 0);
	};
	auto manage = [=](const QString &action, const QString &done) {
		auto *item = list->currentItem();
		auto *job = new QProcess(dialog);
		job->setProcessChannelMode(QProcess::MergedChannels);
		dialog->setEnabled(false);
		status->setText(QStringLiteral("Выполняется…"));
		QObject::connect(job, &QProcess::finished, dialog, [=](int code, QProcess::ExitStatus result) {
			const QString detail = QString::fromUtf8(job->readAll()).trimmed();
			dialog->setEnabled(true);
			refresh();
			status->setText(code == 0 && result == QProcess::NormalExit ? done :
			    QStringLiteral("Не удалось выполнить действие.\n") + detail.right(500));
			job->deleteLater();
		});
		QObject::connect(job, &QProcess::errorOccurred, dialog, [=](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart) {
				dialog->setEnabled(true);
				status->setText(job->errorString());
				job->deleteLater();
			}
		});
		job->start(QStringLiteral("/bin/android-run"),
		    {action, item->data(Package).toString(), item->data(Profile).toString()});
	};
	QObject::connect(open, &QPushButton::clicked, dialog, [=]() {
		auto *item = list->currentItem();
		if (!QProcess::startDetached(QStringLiteral("/bin/android-run"), {QStringLiteral("--open"),
		        item->data(Package).toString(), item->data(Profile).toString()})) {
			status->setText(QStringLiteral("Не удалось открыть приложение."));
		}
	});
	QObject::connect(stop, &QPushButton::clicked, dialog, [=]() {
		manage(QStringLiteral("--stop"), QStringLiteral("Приложение остановлено."));
	});
	QObject::connect(access, &QPushButton::clicked, dialog, [=]() {
		auto *item = list->currentItem();
		androidPermissions(dialog, title(), item->data(Package).toString(), item->data(Profile).toString());
	});
	QObject::connect(cache, &QPushButton::clicked, dialog, [=]() {
		manage(QStringLiteral("--clear-cache"), QStringLiteral("Кэш очищен."));
	});
	QObject::connect(data, &QPushButton::clicked, dialog, [=]() {
		QMessageBox question(QMessageBox::Warning, QStringLiteral("Android"),
		    QStringLiteral("Стереть все данные «%1»?\nВход в учётные записи и настройки приложения пропадут. "
		                   "Вернуть их нельзя.").arg(title()), QMessageBox::NoButton, dialog);
		question.setTextFormat(Qt::PlainText);
		auto *confirm = question.addButton(QStringLiteral("Стереть"), QMessageBox::DestructiveRole);
		auto *cancel = question.addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
		question.setDefaultButton(cancel);
		question.setEscapeButton(cancel);
		question.exec();
		if (question.clickedButton() == confirm) {
			manage(QStringLiteral("--clear-data"), QStringLiteral("Данные приложения стёрты."));
		}
	});
	QObject::connect(remove, &QPushButton::clicked, dialog, [=]() {
		QMessageBox question(QMessageBox::Question, QStringLiteral("Android"),
		    QStringLiteral("Удалить «%1»?\nСохранённые данные вернутся при новой установке от того же издателя.")
		        .arg(title()), QMessageBox::NoButton, dialog);
		question.setTextFormat(Qt::PlainText);
		auto *keep = question.addButton(QStringLiteral("Удалить, сохранить данные"), QMessageBox::AcceptRole);
		auto *erase = question.addButton(QStringLiteral("Удалить вместе с данными"), QMessageBox::DestructiveRole);
		auto *cancel = question.addButton(QStringLiteral("Отмена"), QMessageBox::RejectRole);
		question.setDefaultButton(cancel);
		question.setEscapeButton(cancel);
		question.exec();
		if (question.clickedButton() == keep) {
			manage(QStringLiteral("--uninstall-keep-data"), QStringLiteral("Приложение удалено, данные сохранены."));
		} else if (question.clickedButton() == erase) {
			manage(QStringLiteral("--uninstall"), QStringLiteral("Приложение и его данные удалены."));
		}
	});
	auto choose = [=](bool separate) {
		const QString path = QFileDialog::getOpenFileName(dialog, QStringLiteral("Выбрать APK"), {}, "APK (*.apk)");
		if (path.isEmpty()) {
			return;
		}
		QString profile = QStringLiteral("main");
		if (separate) {
			bool ok = false;
			profile = QInputDialog::getText(dialog, QStringLiteral("Клон Android"),
				QStringLiteral("Имя профиля (латиница, цифры, дефис, подчёркивание)"), QLineEdit::Normal, {}, &ok);
			if (!ok) {
				return;
			}
			if (profile == "main" || !QRegularExpression("^[a-zA-Z0-9_-]{1,32}$").match(profile).hasMatch()) {
				status->setText(QStringLiteral("Выберите имя клона длиной от 1 до 32 знаков."));
				return;
			}
		}
		if (!QProcess::startDetached(QStringLiteral("/bin/android-settings"),
		        {QStringLiteral("--android-install"), path, profile})) {
			status->setText(QStringLiteral("Не удалось открыть окно установки."));
		}
	};
	QObject::connect(install, &QPushButton::clicked, dialog, [=]() { choose(false); });
	QObject::connect(clone, &QPushButton::clicked, dialog, [=]() { choose(true); });

	// Установка идёт в отдельном окне, поэтому список следит за временем изменения реестра
	auto *watch = new QTimer(dialog);
	auto stamp = std::make_shared<QDateTime>();
	QObject::connect(watch, &QTimer::timeout, dialog, [=]() {
		const QDateTime modified = QFileInfo(QStringLiteral("/synapse/subsys/android/packages/identities")).lastModified();
		if (dialog->isEnabled() && modified != *stamp) {
			if (stamp->isValid()) {
				status->clear();
			}
			*stamp = modified;
			refresh();
		}
	});
	watch->start(1000);
	refresh();
	dialog->show();
}

// Личный каталог и файл блокировки должны проходить те же проверки, что и у android-run
static bool lockAndroidOptions(QFile &lock) {
	const QString directory = QFileInfo(lock).absolutePath();
	if (!QDir().mkpath(directory)) {
		return false;
	}
	const QByteArray path = QFile::encodeName(directory);
	const int dir = open(path.constData(), O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	struct stat st;
	if (dir < 0) {
		return false;
	}
	const bool owned = fstat(dir, &st) == 0 && st.st_uid == getuid() && fchmod(dir, 0700) == 0;
	const int fd = owned ? openat(dir, ".lock", O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600) : -1;
	close(dir);
	if (fd < 0) {
		return false;
	}
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != getuid() || st.st_nlink != 1 ||
	    fchmod(fd, 0600) != 0 || !lock.open(fd, QIODevice::ReadWrite, QFileDevice::AutoCloseHandle)) {
		close(fd);
		return false;
	}
	return flock(fd, LOCK_EX) == 0;
}

// Записать личный файл Android с атомарной заменой и правами 0600
static bool writeAndroidPrivateFile(const QString &path, const QByteArray &data) {
	const QString parent = QFileInfo(path).absolutePath();
	if (!QDir().mkpath(parent)) {
		return false;
	}
	chmod(QFile::encodeName(parent).constData(), 0700);
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) ||
	    !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
		return false;
	}
	return file.write(data) == data.size() && file.commit();
}

// Выбрать уровень совместимости, который читает установщик Android
static void androidApiControls(QWidget *page, QFormLayout *form) {
	const QString path = QStringLiteral("/synapse/subsys/android/api-profile");
	auto *profile = new QComboBox(page);
	profile->addItem(QStringLiteral("Android 8.0 · API 26"), 26);
	profile->addItem(QStringLiteral("Совместимость · API 24"), 24);
	QFile current(path);
	const QByteArray value = current.open(QIODevice::ReadOnly) ? current.read(16).trimmed() : QByteArray("26");
	profile->setCurrentIndex(value == "24" ? 1 : 0);
	profile->setEnabled(QFileInfo(path).exists() && QFileInfo(path).isWritable());
	form->addRow(QStringLiteral("Платформа приложений"), profile);
	QObject::connect(profile, &QComboBox::currentIndexChanged, page, [=]() {
		if (!writeSubsystemFile(path, profile->currentData().toString().toUtf8() + "\n", true)) {
			QMessageBox::warning(page, "Android", QStringLiteral("Не удалось сохранить профиль API."));
		}
	});
}

// Настроить общий журнал и число завершённых сеансов Android
static void androidLogControls(QWidget *page, QFormLayout *form) {
	const QString directory = QStringLiteral("/synapse/subsys/android/users/%1/log-settings").arg(getuid());
	auto readNumber = [=](const QString &name, int fallback) {
		QFile file(directory + "/" + name);
		return file.open(QIODevice::ReadOnly) ? file.read(16).trimmed().toInt() : fallback;
	};
	auto *mode = new QComboBox(page);
	mode->addItem(QStringLiteral("Выключен"), 0);
	mode->addItem(QStringLiteral("Полный"), 1);
	mode->setCurrentIndex(readNumber(QStringLiteral("global"), 0) == 1 ? 1 : 0);
	form->addRow(QStringLiteral("Общий журнал"), mode);
	auto *keep = new QSpinBox(page);
	keep->setRange(1, 20);
	keep->setValue(readNumber(QStringLiteral("keep"), 5));
	form->addRow(QStringLiteral("Хранить сеансов на профиль"), keep);
	auto *apply = new QPushButton(QStringLiteral("Сохранить параметры журнала"), page);
	form->addRow(apply);
	auto *status = new QLabel(page);
	status->setWordWrap(true);
	form->addRow(status);
	QObject::connect(apply, &QPushButton::clicked, page, [=]() {
		QFile lock(directory + "/.lock");
		const bool locked = lockAndroidOptions(lock);
		const bool saved = locked &&
			writeAndroidPrivateFile(directory + "/global", mode->currentData().toString().toUtf8() + "\n") &&
			writeAndroidPrivateFile(directory + "/keep", QByteArray::number(keep->value()) + "\n");
		if (locked) {
			flock(lock.handle(), LOCK_UN);
		}
		status->setText(saved ? QStringLiteral("Настройки журнала сохранены") :
		               QStringLiteral("Не удалось сохранить настройки журнала"));
	});
	auto *folder = new QPushButton(QStringLiteral("Открыть каталог журналов"), page);
	form->addRow(folder);
	QObject::connect(folder, &QPushButton::clicked, page, [=]() {
		QProcess::startDetached(QStringLiteral("/bin/synapse-files"),
		                        {QStringLiteral("/synapse/subsys/android/users/%1/logs").arg(getuid())});
	});
}

// Настроить журнал отдельного приложения или клона без отдельного окна Android
static void androidPackageLogControls(QWidget *page, QFormLayout *form) {
	auto *installed = new QComboBox(page);
	form->addRow(QStringLiteral("Приложение или клон"), installed);
	auto *packageMode = new QComboBox(page);
	auto *cloneMode = new QComboBox(page);
	for (auto *mode : {packageMode, cloneMode}) {
		mode->addItem(QStringLiteral("Наследовать"), -1);
		mode->addItem(QStringLiteral("Выключен"), 0);
		mode->addItem(QStringLiteral("Полный"), 1);
	}
	form->addRow(QStringLiteral("Журнал всех профилей"), packageMode);
	form->addRow(QStringLiteral("Журнал выбранного клона"), cloneMode);
	QProcess listing;
	listing.start(QStringLiteral("/bin/android-run"), {QStringLiteral("--list")});
	if (listing.waitForFinished(5000) && listing.exitCode() == 0) {
		const QList<QByteArray> rows = listing.readAllStandardOutput().split('\n');
		for (const QByteArray &row : rows) {
			const QList<QByteArray> fields = row.split('\t');
			if (fields.size() < 4) {
				continue;
			}
			const QString package = QString::fromUtf8(fields[0]);
			const QString profile = QString::fromUtf8(fields[1]);
			installed->addItem(package + QStringLiteral(" · ") + profile);
			const int index = installed->count() - 1;
			installed->setItemData(index, package, Qt::UserRole);
			installed->setItemData(index, profile, Qt::UserRole + 1);
		}
	}
	installed->setEnabled(installed->count() > 0);
	packageMode->setEnabled(installed->count() > 0);
	cloneMode->setEnabled(installed->count() > 0);
	const QString root = QStringLiteral("/synapse/subsys/android/users/%1/log-settings").arg(getuid());
	auto readMode = [=](const QString &path) {
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.read(4).trimmed().toInt() : -1;
	};
	auto refresh = [=]() {
		const QString package = installed->currentData(Qt::UserRole).toString();
		const QString profile = installed->currentData(Qt::UserRole + 1).toString();
		const QString directory = root + QStringLiteral("/packages/") + package;
		packageMode->setCurrentIndex(qMax(0, packageMode->findData(readMode(directory + QStringLiteral("/mode")))));
		cloneMode->setCurrentIndex(qMax(0, cloneMode->findData(readMode(directory + QStringLiteral("/clone.") + profile))));
		form->setRowVisible(cloneMode, installed->count() > 0 && profile != QStringLiteral("main"));
	};
	QObject::connect(installed, &QComboBox::currentIndexChanged, page, refresh);
	refresh();
	auto *apply = new QPushButton(QStringLiteral("Сохранить журнал приложения"), page);
	apply->setEnabled(installed->count() > 0);
	installed->setPlaceholderText(QStringLiteral("Нет установленных приложений"));
	form->addRow(apply);
	auto *status = new QLabel(page);
	status->setWordWrap(true);
	form->addRow(status);
	QObject::connect(apply, &QPushButton::clicked, page, [=]() {
		const QString package = installed->currentData(Qt::UserRole).toString();
		const QString profile = installed->currentData(Qt::UserRole + 1).toString();
		if (package.isEmpty() || profile.isEmpty()) {
			return;
		}
		const QString packages = root + QStringLiteral("/packages");
		const QString directory = packages + QStringLiteral("/") + package;
		QFile lock(root + QStringLiteral("/.lock"));
		const bool locked = lockAndroidOptions(lock);
		bool saved = locked && QDir().mkpath(directory);
		if (saved) {
			chmod(QFile::encodeName(packages).constData(), 0700);
			chmod(QFile::encodeName(directory).constData(), 0700);
		}
		auto store = [=](const QString &name, int value) {
			const QString path = directory + QStringLiteral("/") + name;
			return value < 0 ? (QFile::remove(path) || !QFileInfo::exists(path)) :
			    writeAndroidPrivateFile(path, QByteArray::number(value) + "\n");
		};
		saved = saved && store(QStringLiteral("mode"), packageMode->currentData().toInt()) &&
		    (profile == QStringLiteral("main") || store(QStringLiteral("clone.") + profile, cloneMode->currentData().toInt()));
		if (locked) {
			flock(lock.handle(), LOCK_UN);
		}
		status->setText(saved ? QStringLiteral("Настройки журнала приложения сохранены") :
		    QStringLiteral("Не удалось сохранить настройки журнала приложения"));
	});
}

// Настроить ручной источник координат Android для текущего пользователя
static void androidGpsControls(QWidget *page, QFormLayout *form) {
	const QString path = QStringLiteral("/synapse/subsys/android/users/%1/location/manual").arg(getuid());
	bool enabled = false;
	double savedLatitude = 55.755833, savedLongitude = 37.617278;
	QFile current(path);
	if (current.open(QIODevice::ReadOnly)) {
		const QList<QByteArray> parts = current.readAll().simplified().split(' ');
		if (parts.size() >= 6 && parts[0] == "GPS1") {
			enabled = parts[1] == "1";
			savedLatitude = parts[4].toDouble();
			savedLongitude = parts[5].toDouble();
		}
	}
	auto *manual = new QCheckBox(QStringLiteral("Использовать ручной GPS"), page);
	manual->setChecked(enabled);
	form->addRow(manual);
	auto *latitude = new QDoubleSpinBox(page);
	latitude->setRange(-90.0, 90.0);
	latitude->setDecimals(6);
	latitude->setValue(savedLatitude);
	form->addRow(QStringLiteral("Широта"), latitude);
	auto *longitude = new QDoubleSpinBox(page);
	longitude->setRange(-180.0, 180.0);
	longitude->setDecimals(6);
	longitude->setValue(savedLongitude);
	form->addRow(QStringLiteral("Долгота"), longitude);
	for (auto *coordinate : {latitude, longitude}) {
		coordinate->setSuffix(QStringLiteral("°"));
		coordinate->setEnabled(enabled);
		QObject::connect(manual, &QCheckBox::toggled, coordinate, &QWidget::setEnabled);
	}
	auto *apply = new QPushButton(QStringLiteral("Применить местоположение"), page);
	form->addRow(apply);
	auto *status = new QLabel(page);
	status->setWordWrap(true);
	form->addRow(status);
	QObject::connect(apply, &QPushButton::clicked, page, [=]() {
		timespec wall = {}, monotonic = {};
		if (clock_gettime(CLOCK_REALTIME, &wall) != 0 || clock_gettime(CLOCK_MONOTONIC, &monotonic) != 0) {
			status->setText(QStringLiteral("Не удалось прочитать системные часы"));
			return;
		}
		QFile lock(QFileInfo(path).absolutePath() + "/.lock");
		const bool locked = lockAndroidOptions(lock);
		const long long milliseconds = static_cast<long long>(wall.tv_sec) * 1000 + wall.tv_nsec / 1000000;
		const long long nanoseconds = static_cast<long long>(monotonic.tv_sec) * 1000000000 + monotonic.tv_nsec;
		const QByteArray data = "GPS1 " + QByteArray::number(manual->isChecked() ? 1 : 0) + " " +
			QByteArray::number(milliseconds) + " " + QByteArray::number(nanoseconds) + " " +
			QByteArray::number(latitude->value(), 'g', 17) + " " + QByteArray::number(longitude->value(), 'g', 17) + "\n";
		const bool saved = locked && writeAndroidPrivateFile(path, data);
		if (locked) {
			flock(lock.handle(), LOCK_UN);
		}
		status->setText(saved ? (manual->isChecked() ? QStringLiteral("Ручные координаты применены") :
			QStringLiteral("Ручной GPS выключен")) : QStringLiteral("Не удалось сохранить местоположение"));
	});
}

// Сохранять только параметры открытой группы, не меняя значения на других вкладках
static bool saveAndroidOptions(const QString &directory, const QMap<QString, QByteArray> &values) {
	QFile lock(directory + QStringLiteral("/.lock"));
	if (!lockAndroidOptions(lock)) {
		return false;
	}
	for (auto it = values.cbegin(); it != values.cend(); ++it) {
		const QString path = directory + QStringLiteral("/") + it.key();
		if (it.value().isEmpty()) {
			if (!QFile::remove(path) && QFileInfo::exists(path)) {
				return false;
			}
		} else if (!writeAndroidPrivateFile(path, it.value() + "\n")) {
			return false;
		}
	}
	return true;
}

// Прочитать имена поясов из индекса Android RT без загрузки правил переходов
static QStringList androidTimeZones() {
	QFile db(QStringLiteral("/usr/share/android-rt/zoneinfo"));
	if (!db.open(QIODevice::ReadOnly)) {
		return {};
	}
	const QByteArray header = db.read(12);
	if (header.size() != 12 || !header.startsWith("SYNTZ001")) {
		return {};
	}
	const quint32 count = qFromBigEndian<quint32>(header.constData() + 8);
	if (count > 4096) {
		return {};
	}
	QStringList names;
	for (quint32 i = 0; i < count; ++i) {
		const QByteArray record = db.read(9);
		if (record.size() != 9) {
			return {};
		}
		const int size = static_cast<unsigned char>(record.at(8));
		const QByteArray id = db.read(size);
		if (!size || id.size() != size) {
			return {};
		}
		if (size <= 63 && !id.startsWith('@')) {
			names.append(QString::fromLatin1(id));
		}
	}
	return names;
}

// Изменения до нажатия «Сохранить» видны только в образце этой вкладки
static void androidGeneralControls(QWidget *page, QFormLayout *form, QFormLayout *launch) {
	const QString directory = QStringLiteral("/synapse/subsys/android/users/%1/general").arg(getuid());
	auto readValue = [=](const QString &name) {
		QFile file(directory + QStringLiteral("/") + name);
		return file.open(QIODevice::ReadOnly) ? file.read(72).trimmed() : QByteArray();
	};
	auto *language = new QComboBox(page);
	language->addItem(QStringLiteral("Как в системе"), QByteArray());
	language->addItem(QStringLiteral("Русский"), QByteArray("ru"));
	language->addItem(QStringLiteral("English"), QByteArray("en"));
	language->setCurrentIndex(qMax(0, language->findData(readValue(QStringLiteral("language")))));
	form->addRow(QStringLiteral("Язык приложений"), language);
	auto *zone = new QLineEdit(page);
	zone->setPlaceholderText(QStringLiteral("Как в системе"));
	zone->setClearButtonEnabled(true);
	const QStringList zones = androidTimeZones();
	if (!zones.isEmpty()) {
		auto *completer = new QCompleter(zones, zone);
		completer->setCaseSensitivity(Qt::CaseInsensitive);
		completer->setFilterMode(Qt::MatchContains);
		zone->setCompleter(completer);
	}
	zone->setToolTip(QStringLiteral("Введите город латиницей, например Moscow. Очистите поле для системного пояса."));
	zone->setMaxLength(63);
	zone->setText(QString::fromUtf8(readValue(QStringLiteral("zone"))));
	form->addRow(QStringLiteral("Часовой пояс"), zone);
	auto *clock = new QComboBox(page);
	clock->addItem(QStringLiteral("По языку приложения"), QByteArray());
	clock->addItem(QStringLiteral("24 часа · 14:30"), QByteArray("24"));
	clock->addItem(QStringLiteral("12 часов · 2:30 PM"), QByteArray("12"));
	clock->setCurrentIndex(qMax(0, clock->findData(readValue(QStringLiteral("clock-hours")))));
	form->addRow(QStringLiteral("Формат времени"), clock);
	auto *animation = new QComboBox(page);
	animation->addItem(QStringLiteral("Без анимаций"), QByteArray("0"));
	animation->addItem(QStringLiteral("Вдвое короче"), QByteArray("50"));
	animation->addItem(QStringLiteral("Обычная"), QByteArray("100"));
	animation->addItem(QStringLiteral("В полтора раза дольше"), QByteArray("150"));
	animation->addItem(QStringLiteral("Вдвое дольше"), QByteArray("200"));
	const int speed = animation->findData(readValue(QStringLiteral("animation-percent")));
	animation->setCurrentIndex(speed < 0 ? 2 : speed);
	form->addRow(QStringLiteral("Длительность анимаций"), animation);
	auto *font = new QSpinBox(page);
	font->setRange(50, 200);
	font->setSingleStep(5);
	font->setSuffix(QStringLiteral(" %"));
	const double savedScale = readValue(QStringLiteral("font-scale")).toDouble();
	font->setValue(savedScale >= 0.5 && savedScale <= 2.0 ? qRound(100 * savedScale) : 100);
	form->addRow(QStringLiteral("Масштаб текста"), font);
	auto *sample = new QLabel(page);
	sample->setWordWrap(true);
	form->addRow(QStringLiteral("Образец"), sample);
	auto preview = [=]() {
		const bool english = language->currentData().toByteArray() == "en" ||
		    (!language->currentIndex() && QLocale::system().language() == QLocale::English);
		const bool shortDay = clock->currentIndex() == 2 || (!clock->currentIndex() && english);
		QFont type = page->font();
		type.setPixelSize(qMax(1, qRound(QFontInfo(type).pixelSize() * font->value() / 100.0)));
		sample->setFont(type);
		sample->setText((english ? QStringLiteral("Today") : QStringLiteral("Сегодня")) +
		    (shortDay ? QStringLiteral(" · 2:30 PM") : QStringLiteral(" · 14:30")));
	};
	QObject::connect(font, &QSpinBox::valueChanged, page, preview);
	QObject::connect(language, &QComboBox::currentIndexChanged, page, preview);
	QObject::connect(clock, &QComboBox::currentIndexChanged, page, preview);
	preview();

	auto *actions = new QHBoxLayout();
	auto *apply = new QPushButton(QStringLiteral("Сохранить"), page);
	auto *defaults = new QPushButton(QStringLiteral("По умолчанию"), page);
	actions->setSpacing(10);
	actions->addWidget(apply);
	actions->addWidget(defaults);
	form->addRow(actions);
	auto *status = new QLabel(QStringLiteral("Параметры применятся при следующем запуске приложений."), page);
	status->setWordWrap(true);
	form->addRow(status);
	QObject::connect(defaults, &QPushButton::clicked, page, [=]() {
		language->setCurrentIndex(0);
		zone->clear();
		clock->setCurrentIndex(0);
		font->setValue(100);
		animation->setCurrentIndex(2);
		status->setText(QStringLiteral("Нажмите «Сохранить», чтобы применить стандартные параметры."));
	});
	QObject::connect(apply, &QPushButton::clicked, page, [=]() {
		QString zoneText = zone->text().trimmed();
		const QRegularExpression zoneId(QStringLiteral("^[A-Za-z0-9_+\\-]+(?:/[A-Za-z0-9_+\\-]+)*$"));
		if (!zoneText.isEmpty() && !zones.isEmpty()) {
			const auto found = std::find_if(zones.cbegin(), zones.cend(), [&](const QString &id) {
				return id.compare(zoneText, Qt::CaseInsensitive) == 0;
			});
			if (found == zones.cend()) {
				status->setText(QStringLiteral("Такого пояса нет в Android RT. Выберите вариант из списка."));
				zone->setFocus();
				return;
			}
			zoneText = *found;
			zone->setText(zoneText);
		}
		if (!zoneText.isEmpty() && !zoneId.match(zoneText).hasMatch()) {
			status->setText(QStringLiteral("Укажите часовой пояс в формате Europe/Moscow."));
			zone->setFocus();
			return;
		}
		const bool saved = saveAndroidOptions(directory, {
		    {QStringLiteral("language"), language->currentData().toByteArray()},
		    {QStringLiteral("zone"), zoneText.toUtf8()},
		    {QStringLiteral("clock-hours"), clock->currentData().toByteArray()},
		    {QStringLiteral("animation-percent"), animation->currentData().toByteArray()},
		    {QStringLiteral("font-scale"), QByteArray::number(font->value() / 100.0, 'f', 2)}
		});
		status->setText(saved ? QStringLiteral("Сохранено. Перезапустите приложения для применения изменений.") :
		    QStringLiteral("Не удалось сохранить параметры. Проверьте права на каталог профиля."));
	});

	auto *launchPage = launch->parentWidget();
	auto *heap = new QSpinBox(launchPage);
	heap->setRange(0, 4096);
	heap->setSingleStep(64);
	heap->setSuffix(QStringLiteral(" МиБ"));
	heap->setSpecialValueText(QStringLiteral("Автоматически"));
	const int heapValue = readValue(QStringLiteral("heap-mib")).toInt();
	heap->setValue(heapValue >= 16 && heapValue <= 4096 ? heapValue : 0);
	heap->setToolTip(QStringLiteral("Предел управляемой памяти Java на процесс"));
	QObject::connect(heap, &QSpinBox::editingFinished, heap, [heap]() {
		if (heap->value() > 0 && heap->value() < 16) {
			heap->setValue(16);
		}
	});
	launch->addRow(QStringLiteral("Память на приложение"), heap);
	auto *rebuild = new QCheckBox(QStringLiteral("Пересобирать код при каждом запуске"), launchPage);
	rebuild->setChecked(readValue(QStringLiteral("rebuild")) == "1");
	rebuild->setToolTip(QStringLiteral("Игнорировать сохранённый AOT-кэш и собирать код заново"));
	launch->addRow(rebuild);
	auto *strict = new QCheckBox(QStringLiteral("Строгая проверка при установке"), launchPage);
	strict->setChecked(readValue(QStringLiteral("strict")) == "1");
	strict->setToolTip(QStringLiteral("Отклонять приложения с неразрешёнными ссылками DEX "
	                                  "и неподдерживаемыми нативными библиотеками"));
	launch->addRow(strict);
	auto *saveLaunch = new QPushButton(QStringLiteral("Сохранить"), launchPage);
	launch->addRow(saveLaunch);
	auto *result = new QLabel(launchPage);
	result->setWordWrap(true);
	launch->addRow(result);
	QObject::connect(saveLaunch, &QPushButton::clicked, launchPage, [=]() {
		if (heap->value() > 0 && heap->value() < 16) {
			result->setText(QStringLiteral("Укажите 0 для автоматического режима или не менее 16 МиБ."));
			return;
		}
		const bool saved = saveAndroidOptions(directory, {
		    {QStringLiteral("heap-mib"), QByteArray::number(heap->value())},
		    {QStringLiteral("rebuild"), rebuild->isChecked() ? QByteArray("1") : QByteArray()},
		    {QStringLiteral("strict"), strict->isChecked() ? QByteArray("1") : QByteArray()}
		});
		result->setText(saved ? QStringLiteral("Параметры запуска сохранены.") :
		    QStringLiteral("Не удалось сохранить параметры запуска."));
	});
}

// Ориентация и размеры действующих окон и параметры новых процессов
static void androidControls(QWidget *page, QFormLayout *form, int version) {
	const bool dimensions = version >= 2;
	const QString path = QStringLiteral("/synapse/subsys/android/data/orientation-%1").arg(getuid());
	QFile file(path);
	QList<QByteArray> parts;
	bool readable = file.open(QIODevice::ReadOnly) && flock(file.handle(), LOCK_SH) == 0;
	if (readable) {
		parts = file.read(80).simplified().split(' ');
		file.close();
	} else {
		auto *message = new QLabel(QStringLiteral(
		    "Профиль Android для этого сеанса ещё не создан. Показаны значения по умолчанию"), page);
		message->setWordWrap(true);
		form->addRow(message);
	}
	const bool phones = version >= 4;
	const bool writable = readable && QFileInfo(path).isWritable();
	struct Phone { const char *name, *id; int height, width, dpi; };
	static const Phone models[] = {
		{"Google Pixel 5", "pixel5", 2340, 1080, 440},
		{"Google Pixel 6", "pixel6", 2400, 1080, 420},
		{"Google Pixel 6 Pro", "pixel6pro", 3120, 1440, 560}
	};
	const int storedLong = parts.value(1).toInt(), storedShort = parts.value(2).toInt();
	const int storedDensity = parts.value(4).toInt();
	auto *device = new QComboBox(page);
	int selection = 0;
	if (phones) {
		device->addItem(QStringLiteral("Компактное окно Desktop"));
		for (const auto &model : models) {
			device->addItem(QStringLiteral("%1 · %2×%3 · %4 dpi")
				.arg(QString::fromUtf8(model.name)).arg(model.width).arg(model.height).arg(model.dpi));
			if (parts.value(5) == "1" && model.height == storedLong && model.width == storedShort &&
			    model.dpi == storedDensity) {
				selection = device->count() - 1;
			}
		}
		device->addItem(QStringLiteral("Свой размер и плотность"));
		if (!selection && storedLong && storedShort) {
			selection = device->count() - 1;
		}
		device->setCurrentIndex(selection);
		device->setEnabled(writable);
		form->addRow(QStringLiteral("Экран устройства"), device);
	} else {
		device->hide();
	}
	auto *orientation = new QComboBox(page);
	orientation->addItems({QStringLiteral("По приложению и экрану"), QStringLiteral("Книжная"),
	                       QStringLiteral("Альбомная")});
	if (phones) {
		orientation->addItem(QStringLiteral("По приложению, с поворотом на 90°"));
	}
	orientation->setCurrentIndex(qBound(0, parts.value(0).toInt(), orientation->count() - 1));
	orientation->setEnabled(writable);
	form->addRow(QStringLiteral("Ориентация"), orientation);
	auto *rotate = new QPushButton(QStringLiteral("Повернуть на 90°"), page);
	if (phones) {
		rotate->setEnabled(writable);
		form->addRow(rotate);
	} else {
		rotate->hide();
	}
	auto *longer = new QSpinBox(page);
	auto *shorter = new QSpinBox(page);
	auto *density = new QSpinBox(page);
	auto *sizing = new QCheckBox(QStringLiteral("Задать размер окна"), page);
	sizing->setChecked(storedLong >= 420 && storedShort >= 240);
	if (dimensions) {
		longer->setRange(420, phones ? 4096 : 1920);
		shorter->setRange(240, phones ? 4096 : 1200);
		longer->setValue(sizing->isChecked() ? storedLong : 520);
		shorter->setValue(sizing->isChecked() ? storedShort : 300);
		if (!phones) {
			form->addRow(sizing);
			longer->setEnabled(sizing->isChecked());
			shorter->setEnabled(sizing->isChecked());
			QObject::connect(sizing, &QCheckBox::toggled, longer, &QWidget::setEnabled);
			QObject::connect(sizing, &QCheckBox::toggled, shorter, &QWidget::setEnabled);
		} else {
			sizing->hide();
		}
		form->addRow(QStringLiteral("Длинная сторона, пикс."), longer);
		form->addRow(QStringLiteral("Короткая сторона, пикс."), shorter);
	} else {
		longer->hide();
		shorter->hide();
		sizing->hide();
	}
	if (phones) {
		density->setRange(120, 640);
		density->setValue(storedDensity >= 120 && storedDensity <= 640 ? storedDensity : 160);
		form->addRow(QStringLiteral("Плотность Android, dpi"), density);
	} else {
		density->hide();
	}
	auto *summary = new QLabel(page);
	if (phones) {
		summary->setWordWrap(true);
		form->addRow(QStringLiteral("Рабочая область"), summary);
	} else {
		summary->hide();
	}
	auto *objects = new QSpinBox(page);
	if (version >= 3) {
		objects->setRange(version >= 5 ? 0 : 512, 65536);
		if (version >= 5) {
			objects->setSpecialValueText(QStringLiteral("Автоматически"));
			QObject::connect(objects, &QSpinBox::editingFinished, objects, [objects]() {
				if (objects->value() > 0 && objects->value() < 512) {
					objects->setValue(512);
				}
			});
		}
		objects->setSingleStep(512);
		const int stored = parts.value(3).toInt();
		objects->setValue(stored >= 512 && stored <= 65536 ? stored : (version >= 5 ? 0 : 4096));
		form->addRow(QStringLiteral("Лимит Java-объектов"), objects);
	} else {
		objects->hide();
	}
	auto *apply = new QPushButton(QStringLiteral("Применить"), page);
	apply->setEnabled(writable);
	form->addRow(apply);
	auto *status = new QLabel(page);
	status->setWordWrap(true);
	form->addRow(status);
	auto save = [=]() {
		const int index = device->currentIndex();
		const bool preset = phones && index > 0 && index < device->count() - 1;
		const bool custom = phones ? index == device->count() - 1 : sizing->isChecked();
		const int h = preset ? models[index - 1].height : custom ? longer->value() : 0;
		const int w = preset ? models[index - 1].width : custom ? shorter->value() : 0;
		const int dpi = preset ? models[index - 1].dpi : custom ? density->value() : 160;
		if (custom && w > h) {
			QMessageBox::warning(page, "Android", QStringLiteral("Короткая сторона превышает длинную."));
			return;
		}
		QByteArray data = QByteArray::number(orientation->currentIndex()) + "\n";
		if ((dimensions && (preset || custom)) || version >= 3) {
			data += QByteArray::number(h) + " " + QByteArray::number(w) + "\n";
		}
		if (version >= 3) {
			data += QByteArray::number(objects->value()) + "\n";
		}
		if (phones) {
			data += QByteArray::number(dpi) + (preset ? " 1 " : " 0 ") +
			        (preset ? models[index - 1].id : custom ? "custom" : "desktop") + "\n";
		}
		if (!writeSubsystemFile(path, data, true)) {
			QMessageBox::warning(page, "Android", QStringLiteral("Не удалось сохранить профиль окна."));
			status->clear();
		} else {
			status->setText(QStringLiteral("Профиль сохранён. Лимит объектов применяется при запуске."));
		}
	};
	QObject::connect(apply, &QPushButton::clicked, page, save);
	if (phones) {
		auto customFields = [=]() {
			const int index = device->currentIndex();
			const bool custom = index == device->count() - 1;
			form->setRowVisible(longer, custom);
			form->setRowVisible(shorter, custom);
			form->setRowVisible(density, custom);
			status->clear();
			if (index <= 0) {
				summary->setText(QStringLiteral("По размеру окна рабочего стола"));
				return;
			}
			const int dpi = custom ? density->value() : models[index - 1].dpi;
			const int h = custom ? longer->value() : models[index - 1].height;
			const int w = custom ? shorter->value() : models[index - 1].width;
			const bool wide = orientation->currentIndex() == 2;
			summary->setText(QStringLiteral("%1 × %2 dp · %3 dpi")
			    .arg(qRound((wide ? h : w) * 160.0 / dpi)).arg(qRound((wide ? w : h) * 160.0 / dpi)).arg(dpi));
		};
		customFields();
		for (auto *size : {longer, shorter, density}) {
			QObject::connect(size, &QSpinBox::valueChanged, page, customFields);
		}
		QObject::connect(device, &QComboBox::currentIndexChanged, page, [=]() {
			customFields();
			if (device->currentIndex() != device->count() - 1) {
				save();
			}
		});
		QObject::connect(orientation, &QComboBox::currentIndexChanged, page, customFields);
		QObject::connect(orientation, &QComboBox::currentIndexChanged, page, save);
		QObject::connect(rotate, &QPushButton::clicked, page, [=]() {
			const QByteArray rotated("3210");
			QFile current(path);
			char previous;
			if (!current.open(QIODevice::ReadWrite | QIODevice::ExistingOnly | QIODevice::Unbuffered) ||
			    flock(current.handle(), LOCK_EX) != 0 || current.read(&previous, 1) != 1 ||
			    previous < '0' || previous > '3' || !current.seek(0) ||
			    current.write(rotated.constData() + (previous - '0'), 1) != 1 ||
			    !current.flush() || fsync(current.handle()) != 0) {
				QMessageBox::warning(page, "Android", QStringLiteral("Не удалось повернуть экран."));
				return;
			}
			const QSignalBlocker blocked(orientation);
			orientation->setCurrentIndex(rotated.at(previous - '0') - '0');
			customFields();
		});
	}
}

// Управлять состоянием по контракту подсистемы, независимо от текущего значения переключателя
static void subsystemToggle(QWidget *page, QFormLayout *form, const QString &name) {
	const QString path = name == "android" ? QStringLiteral("/synapse/subsys/android/enabled") :
	                     "/etc/synapse/subsystems/" + name + ".enabled";
	QFile file(path);
	QByteArray value;
	if (file.open(QIODevice::ReadOnly)) {
		value = file.read(8).trimmed();
	}
	auto *toggle = new QCheckBox(QStringLiteral("Включена"), page);
	toggle->setChecked(value == "1");
	toggle->setEnabled((value == "0" || value == "1") && QFileInfo(path).isWritable());
	form->addRow(toggle);
	if (value != "0" && value != "1") {
		form->addRow(new QLabel(QStringLiteral("Состояние подсистемы недоступно."), page));
	}
	QObject::connect(toggle, &QCheckBox::clicked, page, [=](bool enabled) {
		if (!writeSubsystemFile(path, enabled ? "1" : "0")) {
			toggle->setChecked(!enabled);
			QMessageBox::warning(page, name, QStringLiteral("Не удалось изменить состояние подсистемы."));
		}
	});
}

// Разделить страницу на карточки, чтобы близкие параметры читались вместе
static QFormLayout *settingsSection(QWidget *page, QFormLayout *root, const QString &title) {
	auto *heading = new QLabel(title, page);
	heading->setObjectName(QStringLiteral("settingsHeading"));
	root->addRow(heading);
	auto *frame = new QFrame(page);
	frame->setObjectName(QStringLiteral("settingsCard"));
	frame->setFrameShape(QFrame::NoFrame);
	auto *form = new QFormLayout(frame);
	form->setContentsMargins(12, 10, 12, 10);
	form->setHorizontalSpacing(12);
	form->setVerticalSpacing(7);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	root->addRow(frame);
	return form;
}

// Настроить общий профиль DOS для лаунчера и командного исполнителя
static void dosControls(QWidget *page, QFormLayout *form) {
    const QString path = qEnvironmentVariable("SYNDOS_CONFIG",
        QDir::homePath() + QStringLiteral("/.config/synapse/dos.ini"));
    QSettings settings(path, QSettings::IniFormat);
    auto *state = new QLabel(QStringLiteral("Проверка модуля DOS"), page);
    form->addRow(state);
    auto *probe = new QProcess(page);
    QObject::connect(probe, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), page,
        [=](int result, QProcess::ExitStatus status) {
            state->setText(status == QProcess::NormalExit && result == 0 ?
                QStringLiteral("Модуль DOS загружен") : QStringLiteral("Модуль DOS недоступен"));
            probe->deleteLater();
        });
    QObject::connect(probe, &QProcess::errorOccurred, page, [=](QProcess::ProcessError) {
        state->setText(QStringLiteral("Исполнитель DOS не установлен"));
    });
    probe->start(QStringLiteral("/bin/dos-run"), {QStringLiteral("--kernel-status")});
    auto *enabled = new QCheckBox(QStringLiteral("Разрешить новые запуски DOS"), page);
    enabled->setChecked(settings.value("DOS/Enabled", true).toBool());
    form->addRow(enabled);
    auto *engine = new QComboBox(page);
    engine->addItem(QStringLiteral("JIT с кэшем"), QStringLiteral("jit"));
    engine->addItem(QStringLiteral("Интерпретатор для диагностики"), QStringLiteral("interpreter"));
    engine->setCurrentIndex(settings.value("DOS/Engine", "jit").toString() == "interpreter" ? 1 : 0);
    form->addRow(QStringLiteral("Исполнение"), engine);
    auto *memory = new QSpinBox(page);
    memory->setRange(2, 256);
    memory->setSuffix(QStringLiteral(" МиБ"));
    memory->setValue(settings.value("DOS/MemoryMiB", 32).toInt());
    form->addRow(QStringLiteral("Память гостя"), memory);
    auto *cache = new QSpinBox(page);
    cache->setRange(4, 256);
    cache->setSuffix(QStringLiteral(" МиБ"));
    cache->setValue(settings.value("DOS/CacheMiB", 64).toInt());
    form->addRow(QStringLiteral("Лимит кэша JIT"), cache);
    auto *root = new QLineEdit(settings.value("DOS/RootC",
        QDir::homePath() + "/.local/share/synapse/dos/default").toString(), page);
    form->addRow(QStringLiteral("Каталог диска C:"), root);
    auto *shared = new QLineEdit(settings.value("DOS/SharedDirectory").toString(), page);
    shared->setPlaceholderText(QStringLiteral("Каталог VFS, в том числе смонтированный 9P"));
    form->addRow(QStringLiteral("Общие файлы, диск D:"), shared);
    auto *writable = new QCheckBox(QStringLiteral("Разрешить запись на D:"), page);
    writable->setChecked(settings.value("DOS/SharedWritable", false).toBool());
    form->addRow(writable);
    auto *video = new QLabel(QStringLiteral("VGA 13h и Mode X, окно Wayland"), page);
    form->addRow(QStringLiteral("Экран"), video);
    auto *save = new QPushButton(QStringLiteral("Сохранить настройки DOS"), page);
    form->addRow(save);
    QObject::connect(save, &QPushButton::clicked, page, [=]() {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSettings target(path, QSettings::IniFormat);
        target.setValue("DOS/Enabled", enabled->isChecked());
        target.setValue("DOS/Engine", engine->currentData());
        target.setValue("DOS/MemoryMiB", memory->value());
        target.setValue("DOS/CacheMiB", cache->value());
        target.setValue("DOS/RootC", root->text());
        target.setValue("DOS/SharedDirectory", shared->text());
        target.setValue("DOS/SharedWritable", writable->isChecked());
        target.sync();
        if (target.status() != QSettings::NoError) {
            QMessageBox::warning(page, "DOS", QStringLiteral("Не удалось сохранить настройки"));
        }
    });
    auto *launcher = new QPushButton(QStringLiteral("Открыть лаунчер DOS"), page);
    launcher->setEnabled(QFileInfo::exists(QStringLiteral("/bin/dos-launcher")));
    form->addRow(launcher);
    QObject::connect(launcher, &QPushButton::clicked, page, []() {
        QProcess::startDetached(QStringLiteral("/bin/dos-launcher"), {});
    });
}

// Добавить самостоятельные страницы подсистем в общий список настроек
static void discoverSubsystems(QTabWidget *pages, const QString &selected = {}) {
	auto add = [pages](const QString &id, const QString &title) {
		auto *page = new QWidget(pages);
		auto *form = new QFormLayout(page);
		form->setContentsMargins(18, 16, 18, 18);
		form->setVerticalSpacing(8);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		auto *scroll = new QScrollArea(pages);
		scroll->setObjectName(id);
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		scroll->setWidget(page);
		scroll->setProperty("settingsBuilt", true);
		pages->addTab(scroll, title);
		return form;
	};

	auto *posix = add(QStringLiteral("posix"), QStringLiteral("POSIX"));
	auto *posixPage = posix->parentWidget();
	auto *posixNote = new QLabel(QStringLiteral(
	    "Обязательная подсистема Linux ABI. Эти параметры наследуют процессы нового графического сеанса"), posixPage);
	posixNote->setWordWrap(true);
	posix->addRow(posixNote);
	auto *posixSession = settingsSection(posixPage, posix, QStringLiteral("Процессы и сеть"));
	posixControls(posixSession->parentWidget(), posixSession);
	auto *posixKernel = settingsSection(posixPage, posix, QStringLiteral("Ядро и память"));
	posixKernelControls(posixKernel->parentWidget(), posixKernel);

	const QDir registry(QStringLiteral("/usr/share/synapse/subsystems"));
	QSettings spec(registry.filePath(QStringLiteral("android.ini")), QSettings::IniFormat);
	spec.beginGroup(QStringLiteral("Subsystem"));
	auto *android = add(QStringLiteral("android"), QStringLiteral("Android"));
	auto *androidPage = android->parentWidget();
	const bool androidInstalled = QFileInfo(QStringLiteral("/bin/android-run")).isExecutable() &&
	    QFileInfo(QStringLiteral("/usr/share/android-rt/activity.template")).isFile();
	auto *header = new QHBoxLayout();
	auto *title = new QLabel(QStringLiteral("Android RT"), androidPage);
	QFont titleFont = title->font();
	titleFont.setPixelSize(21);
	titleFont.setBold(true);
	title->setFont(titleFont);
	header->addWidget(title, 1);
	auto *packages = new QPushButton(QStringLiteral("Приложения и клоны…"), androidPage);
	packages->setToolTip(QStringLiteral("Установить APK, открыть приложение или создать клон"));
	packages->setEnabled(androidInstalled);
	header->addWidget(packages);
	android->addRow(header);
	QObject::connect(packages, &QPushButton::clicked, androidPage, [=]() { androidPackages(androidPage); });

	if (!androidInstalled) {
		auto *notice = new QLabel(QStringLiteral("Установите пакет android-rt в магазине программ."), androidPage);
		notice->setWordWrap(true);
		android->addRow(notice);
	}
	auto *tabs = new QTabBar(androidPage);
	tabs->setAccessibleName(QStringLiteral("Разделы Android RT"));
	tabs->setDocumentMode(true);
	tabs->setExpanding(true);
	tabs->setDrawBase(false);
	android->addRow(tabs);
	QList<QWidget *> panels;
	auto tab = [&](const QString &label) {
		auto *panel = new QWidget(androidPage);
		auto *form = new QFormLayout(panel);
		form->setContentsMargins(0, 0, 0, 0);
		form->setVerticalSpacing(8);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		tabs->addTab(label);
		panels.append(panel);
		android->addRow(panel);
		android->setRowVisible(panel, panels.size() == 1);
		return form;
	};
	auto section = [](QFormLayout *parent, const QString &name) {
		auto *form = settingsSection(parent->parentWidget(), parent, name);
		form->setRowWrapPolicy(QFormLayout::WrapLongRows);
		form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
		form->setVerticalSpacing(10);
		return form;
	};
	auto *general = tab(QStringLiteral("Общие"));
	auto *display = tab(QStringLiteral("Экран"));
	auto *startup = tab(QStringLiteral("Запуск"));
	auto *location = tab(QStringLiteral("GPS"));
	auto *logs = tab(QStringLiteral("Журналы"));
	QObject::connect(tabs, &QTabBar::currentChanged, androidPage, [=](int current) {
		for (int i = 0; i < panels.size(); i++) {
			android->setRowVisible(panels[i], i == current);
		}
	});

	auto *personal = section(general, QStringLiteral("Язык, время и оформление"));
	auto *runtime = section(startup, QStringLiteral("Среда выполнения"));
	subsystemToggle(runtime->parentWidget(), runtime, QStringLiteral("android"));
	androidApiControls(runtime->parentWidget(), runtime);
	auto *launch = section(startup, QStringLiteral("Память и установка"));
	androidGeneralControls(personal->parentWidget(), personal, launch);

	auto *screen = section(display, QStringLiteral("Профиль окна"));
	androidControls(screen->parentWidget(), screen, spec.value(QStringLiteral("DisplayProfile"), 5).toInt());
	auto *gps = section(location, QStringLiteral("Местоположение для приложений"));
	androidGpsControls(gps->parentWidget(), gps);
	auto *journal = section(logs, QStringLiteral("Запись и хранение"));
	androidLogControls(journal->parentWidget(), journal);
	auto *exceptions = section(logs, QStringLiteral("Для отдельных приложений"));
	androidPackageLogControls(exceptions->parentWidget(), exceptions);

	auto *dos = add(QStringLiteral("dos"), QStringLiteral("DOS"));
	dosControls(dos->parentWidget(), dos);

	for (const auto &locked : {QPair<QString, QString>{QStringLiteral("winapi"), QStringLiteral("WinAPI")}}) {
		auto *form = add(locked.first, locked.second);
		auto *page = form->parentWidget();
		auto *enabled = new QCheckBox(QStringLiteral("Включить подсистему"), page);
		form->addRow(enabled);
		if (locked.first == QStringLiteral("winapi")) {
			auto *core = settingsSection(page, form, QStringLiteral("Совместимость и файлы"));
			auto *loader = settingsSection(page, form, QStringLiteral("Загрузка библиотек"));
			auto *graphics = settingsSection(page, form, QStringLiteral("Графика и ввод"));
			auto *system = settingsSection(page, form, QStringLiteral("Система"));
			auto *diagnostics = settingsSection(page, form, QStringLiteral("Диагностика"));
			auto choiceIn = [=](QFormLayout *target, const QString &name, const QStringList &values) {
				auto *value = new QComboBox(target->parentWidget());
				value->addItems(values);
				target->addRow(name, value);
			};
			auto textIn = [=](QFormLayout *target, const QString &name, const QString &value) {
				auto *field = new QLineEdit(value, target->parentWidget());
				target->addRow(name, field);
			};
			auto toggleIn = [=](QFormLayout *target, const QString &name) {
				auto *value = new QCheckBox(name, target->parentWidget());
				target->addRow(value);
			};
			choiceIn(core, QStringLiteral("Совместимость"), {QStringLiteral("Windows 7 SP1"), QStringLiteral("Windows 8.1"), QStringLiteral("Windows 10 22H2"), QStringLiteral("Windows 11 24H2")});
			choiceIn(core, QStringLiteral("Архитектура приложений"),
			    {QStringLiteral("x86_64 и x86"), QStringLiteral("Только x86_64"), QStringLiteral("Только x86")});
			choiceIn(core, QStringLiteral("Режим WoW64"), {QStringLiteral("Автоматически"), QStringLiteral("Выключен")});
			choiceIn(core, QStringLiteral("Язык системы"), {QStringLiteral("Русский"), QStringLiteral("Английский")});
			textIn(core, QStringLiteral("Каталог системы"), QStringLiteral("/synapse/subsys/winapi/system"));
			textIn(core, QStringLiteral("Диск C:"), QStringLiteral("/synapse/subsys/winapi/c"));
			textIn(core, QStringLiteral("Профиль пользователя"),
			    QDir::homePath() + QStringLiteral("/WinAPI"));
			choiceIn(loader, QStringLiteral("Поиск DLL"),
			    {QStringLiteral("Сначала системные"), QStringLiteral("Сначала из каталога программы")});
			choiceIn(loader, QStringLiteral("API Set Schema"), {QStringLiteral("Windows 10"), QStringLiteral("Минимальный")});
			choiceIn(loader, QStringLiteral("Манифесты"), {QStringLiteral("Учитывать"), QStringLiteral("Игнорировать")});
			choiceIn(loader, QStringLiteral("Разрешение имён"), {QStringLiteral("Без учёта регистра"), QStringLiteral("Строгое")});
			toggleIn(loader, QStringLiteral("Изолировать DLL каждой программы"));
			toggleIn(loader, QStringLiteral("Кэшировать загруженные образы"));
			choiceIn(graphics, QStringLiteral("Direct3D 11"), {QStringLiteral("Аппаратный"), QStringLiteral("Программный")});
			choiceIn(graphics, QStringLiteral("Direct3D 12"), {QStringLiteral("Автоматически"), QStringLiteral("Выключен")});
			choiceIn(graphics, QStringLiteral("OpenGL"), {QStringLiteral("Системный"), QStringLiteral("Программный")});
			choiceIn(graphics, QStringLiteral("Масштаб DPI"), {QStringLiteral("По экрану"), QStringLiteral("100%"), QStringLiteral("125%")});
			choiceIn(graphics, QStringLiteral("Игровые контроллеры"), {QStringLiteral("Системные"), QStringLiteral("Выключены")});
			toggleIn(graphics, QStringLiteral("Вертикальная синхронизация"));
			toggleIn(graphics, QStringLiteral("Методы ввода IME"));
			choiceIn(system, QStringLiteral("Исключения SEH"),
			    {QStringLiteral("Полная обработка"), QStringLiteral("Только совместимость")});
			choiceIn(system, QStringLiteral("Планировщик потоков"),
			    {QStringLiteral("Windows 10"), QStringLiteral("Совместимый")});
			choiceIn(system, QStringLiteral("Реестр"), {QStringLiteral("Транзакционный"), QStringLiteral("Простой")});
			choiceIn(system, QStringLiteral("Длинные пути"), {QStringLiteral("Включены"), QStringLiteral("Ограничение 260 знаков")});
			choiceIn(system, QStringLiteral("Аудио"), {QStringLiteral("Системный выход SynapseOS"), QStringLiteral("Выключен")});
			toggleIn(system, QStringLiteral("Поддержка Unicode UTF-16"));
			toggleIn(system, QStringLiteral("Изолировать программы в отдельных каталогах"));
			toggleIn(system, QStringLiteral("Разрешить службы Windows"));
			toggleIn(system, QStringLiteral("Разрешить фоновые задачи"));
			choiceIn(diagnostics, QStringLiteral("Журнал вызовов"),
			    {QStringLiteral("Выключен"), QStringLiteral("Только ошибки"), QStringLiteral("Все вызовы")});
			choiceIn(diagnostics, QStringLiteral("Аварийные дампы"),
			    {QStringLiteral("Сохранять"), QStringLiteral("Не сохранять")});
			toggleIn(diagnostics, QStringLiteral("Показывать диагностику запуска"));
			toggleIn(diagnostics, QStringLiteral("Проверять подписи драйверов"));
		}
	}

	for (const QFileInfo &info : registry.entryInfoList({QStringLiteral("*.ini")}, QDir::Files | QDir::NoSymLinks, QDir::Name)) {
		const QString id = info.completeBaseName();
		if (id == QStringLiteral("android") || id == QStringLiteral("posix") ||
		    id == QStringLiteral("winapi") || id == QStringLiteral("dos") ||
		    !QRegularExpression(QStringLiteral("^[a-z0-9_-]+$")).match(id).hasMatch()) {
			continue;
		}
		QSettings extra(info.absoluteFilePath(), QSettings::IniFormat);
		extra.beginGroup(QStringLiteral("Subsystem"));
		const QString editor = extra.value(QStringLiteral("SettingsExecutable")).toString();
		if (!QDir::isAbsolutePath(editor) || !QFileInfo(editor).isExecutable()) {
			continue;
		}
		auto *form = add(id, extra.value(QStringLiteral("Name"), id).toString());
		auto *open = new QPushButton(QStringLiteral("Открыть настройки подсистемы"), form->parentWidget());
		form->addRow(open);
		QObject::connect(open, &QPushButton::clicked, form->parentWidget(), [=]() {
			QProcess::startDetached(editor, {});
		});
	}

	if (!selected.isEmpty()) {
		for (int index = 0; index < pages->count(); ++index) {
			if (pages->widget(index)->objectName() == selected) {
				pages->setCurrentIndex(index);
				break;
			}
		}
	}
}
