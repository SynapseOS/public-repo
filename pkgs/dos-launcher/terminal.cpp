// terminal.cpp: Отдельный DOS-терминал и поверхность VGA в графическом сеансе
// Автор: Елчинян Арен Артурович, 2026, архитектура AMD64 и ARM64, ABI Qt6 и POSIX
// Подсистема: графические приложения, первое и последнее изменение: 03.12.2026, доступ: общедоступный
#include "terminal.h"
#include <QProcess>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QLabel>
#include <QVBoxLayout>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QImage>
#include <QPixmap>
#include <QtEndian>
#include <QKeyEvent>
#include <QFileInfo>
#include <QDebug>
#include <unistd.h>

// Держать поток кадров в RAM, если системная общая память доступна
static QString frameDirectory() {
    const QFileInfo shared(QStringLiteral("/dev/shm"));
    if (shared.isDir() && shared.isWritable()) {
        return shared.filePath() + QStringLiteral("/synapse-dos-XXXXXX");
    }
    return QDir::tempPath() + QStringLiteral("/synapse-dos-XXXXXX");
}

class DosScreen final : public QLabel {
public:
    // Привязать ввод только к процессу своего окна
    DosScreen(QProcess *process, QWidget *parent) : QLabel(parent), process_(process) {
        setFocusPolicy(Qt::StrongFocus);
    }
protected:
    // Передать поддерживаемую клавишу виртуальному контроллеру
    void keyPressEvent(QKeyEvent *event) override {
        send(event, true);
    }
    // Снять состояние клавиши в виртуальном контроллере
    void keyReleaseEvent(QKeyEvent *event) override {
        send(event, false);
    }
private:
    // Сопоставить клавишу с кодом AT-клавиатуры
    void send(QKeyEvent *event, bool pressed) {
        if (event->isAutoRepeat()) {
            return;
        }
        unsigned code = 0;
        switch (event->key()) {
        case Qt::Key_Escape: code = 1; break;
        case Qt::Key_Return: case Qt::Key_Enter: code = 28; break;
        case Qt::Key_Control: code = 29; break;
        case Qt::Key_Shift: code = 42; break;
        case Qt::Key_Alt: code = 56; break;
        case Qt::Key_Space: code = 57; break;
        case Qt::Key_Up: code = 72; break;
        case Qt::Key_Left: code = 75; break;
        case Qt::Key_Right: code = 77; break;
        case Qt::Key_Down: code = 80; break;
        case Qt::Key_Tab: code = 15; break;
        case Qt::Key_Backspace: code = 14; break;
        case Qt::Key_0: code = 11; break;
        case Qt::Key_Minus: code = 12; break;
        case Qt::Key_Equal: code = 13; break;
        case Qt::Key_W: code = 17; break;
        case Qt::Key_A: code = 30; break;
        case Qt::Key_S: code = 31; break;
        case Qt::Key_D: code = 32; break;
        case Qt::Key_Y: code = 21; break;
        case Qt::Key_N: code = 49; break;
        default:
            if (event->key() >= Qt::Key_1 && event->key() <= Qt::Key_9) {
                code = 2u + unsigned(event->key() - Qt::Key_1);
            } else if (event->key() >= Qt::Key_F1 && event->key() <= Qt::Key_F10) {
                code = 59u + unsigned(event->key() - Qt::Key_F1);
            } else if (event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z) {
                static const unsigned letters[] = {
                    30,48,46,32,18,33,34,35,23,36,37,38,50,49,24,25,16,19,31,20,22,47,17,45,21,44
                };
                code = letters[event->key() - Qt::Key_A];
            }
            break;
        }
        if (code != 0) {
            QByteArray packet;
            packet.append(char(255));
            packet.append(char(code));
            packet.append(pressed ? char(1) : char(0));
            const qint64 accepted = process_->write(packet);
            if (accepted == packet.size() && process_->bytesToWrite() > 0) {
                process_->waitForBytesWritten(50);
            }
            if (qEnvironmentVariableIsSet("SYNDOS_TRACE_INPUT")) {
                qInfo() << "DOS input" << code << pressed << "pending" << process_->bytesToWrite();
            }
            event->accept();
        }
    }
    QProcess *process_;
};

// Настроить окно и запустить исполнитель без посредничества shell
DosTerminal::DosTerminal(const QString &root, const QString &program, const QStringList &arguments)
    : process_(new QProcess(this)), text_(new QPlainTextEdit(this)), input_(new QLineEdit(this)),
      screen_(new DosScreen(process_, this)), temporary_(new QTemporaryDir(frameDirectory())) {
    // Сохранять порядок вывода программы и её сообщений об ошибках
    process_->setProcessChannelMode(QProcess::MergedChannels);
    setWindowTitle(QStringLiteral("DOS-терминал"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(900, 650);
    auto *layout = new QVBoxLayout(this);
    screen_->setMinimumSize(320, 200);
    screen_->setAlignment(Qt::AlignCenter);
    screen_->hide();
    layout->addWidget(screen_, 2);
    text_->setReadOnly(true);
    text_->setMaximumBlockCount(2000);
    text_->setStyleSheet("background:#10141b;color:#e5e9f0;font-family:monospace;border:1px solid #394352");
    layout->addWidget(text_, 1);
    input_->setPlaceholderText(QStringLiteral("Команда DOS и Enter"));
    layout->addWidget(input_);
    connect(input_, &QLineEdit::returnPressed, this, [this]() {
        process_->write(input_->text().toUtf8() + '\n');
        input_->clear();
    });
    connect(process_, &QProcess::readyReadStandardOutput, this, [this]() {
        output(process_->readAllStandardOutput());
    });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        output((QStringLiteral("Ошибка запуска: ") + process_->errorString() + '\n').toUtf8());
    });
    connect(process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int code, QProcess::ExitStatus) {
            output(process_->readAllStandardOutput());
            refreshFrame();
            output(QStringLiteral("\nКод завершения: %1\n").arg(code).toUtf8());
            input_->setEnabled(false);
        });
    const QString config = qEnvironmentVariable("SYNDOS_CONFIG",
        QDir::homePath() + "/.config/synapse/dos.ini");
    QSettings settings(config, QSettings::IniFormat);
    const QString cache = QDir::homePath() + "/.cache/synapse/dos";
    QDir().mkpath(cache);
    const QFileInfo cacheInfo(cache);
    if (!cacheInfo.isSymLink() && cacheInfo.ownerId() == getuid()) {
        QFile::setPermissions(cache, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    if (!temporary_->isValid()) {
        output("Cannot create private framebuffer directory\n");
        return;
    }
    frame_ = temporary_->filePath("framebuffer");
    QStringList args = {"--root", root, "--cache", cache, "--framebuffer", frame_,
        "--memory", QString::number(qBound(2, settings.value("DOS/MemoryMiB", 32).toInt(), 256)),
        "--engine", settings.value("DOS/Engine", "jit").toString()};
    args << "--cache-limit" << QString::number(qBound(4, settings.value("DOS/CacheMiB", 64).toInt(), 256));
    const QString shared = settings.value("DOS/SharedDirectory").toString();
    if (!shared.isEmpty()) {
        args << "--shared" << shared;
        if (settings.value("DOS/SharedWritable", false).toBool()) {
            args << "--shared-write";
        }
    }
    if (qEnvironmentVariableIsSet("SYNDOS_HOST_TESTING")) {
        args << "--host-testing";
    }
    if (qEnvironmentVariableIsSet("SYNDOS_TRACE_RUNTIME")) {
        args << "--trace";
    }
    if (!program.isEmpty()) {
        args << "--" << program;
        args << arguments;
    }
    process_->start(qEnvironmentVariable("SYNDOS_RUNTIME", "/bin/dos-run"), args);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() { refreshFrame(); });
    timer->start(40);
    input_->setFocus();
}

// Дождаться завершения исполнителя перед освобождением его файлов
DosTerminal::~DosTerminal() {
    if (process_->state() != QProcess::NotRunning) {
        process_->terminate();
        if (!process_->waitForFinished(3000)) {
            process_->kill();
            process_->waitForFinished(1000);
        }
    }
    delete temporary_;
}

// Сохранить текст как текст и убрать возвраты каретки из DOS
void DosTerminal::output(const QByteArray &bytes) {
    if (qEnvironmentVariableIsSet("SYNDOS_TRACE_INPUT")) {
        qInfo().noquote() << QString::fromLocal8Bit(bytes);
    }
    QString value = QString::fromLocal8Bit(bytes);
    value.remove('\r');
    QTextCursor cursor = text_->textCursor();
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(value);
    text_->setTextCursor(cursor);
    text_->ensureCursorVisible();
}

// Проверить размер кадра, палитру и последовательность обновления
void DosTerminal::refreshFrame() {
    QFile file(frame_);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray header = file.read(16);
    if (header.size() != 16 || header.left(4) != "DOSF") {
        return;
    }
    const auto *head = reinterpret_cast<const uchar *>(header.constData());
    const quint32 nextSequence = qFromLittleEndian<quint32>(head + 4);
    if ((nextSequence & 1U) != 0 || (hasFrame_ && nextSequence == lastSequence_) || !file.seek(0)) {
        return;
    }
    const QByteArray bytes = file.read(64785);
    if (bytes.size() != 64784 || bytes.left(4) != "DOSF") {
        return;
    }
    const auto *raw = reinterpret_cast<const uchar *>(bytes.constData());
    const quint32 sequence = qFromLittleEndian<quint32>(raw + 4);
    if ((sequence & 1U) != 0 || qFromLittleEndian<quint32>(raw + 8) != 320 ||
        qFromLittleEndian<quint32>(raw + 12) != 200 || !file.seek(4)) {
        return;
    }
    const QByteArray second = file.read(4);
    if (second.size() != 4 || qFromLittleEndian<quint32>(
        reinterpret_cast<const uchar *>(second.constData())) != sequence) {
        return;
    }
    lastSequence_ = sequence;
    hasFrame_ = true;
    QImage image(raw + 784, 320, 200, 320, QImage::Format_Indexed8);
    QList<QRgb> palette;
    palette.reserve(256);
    for (int i = 0; i < 256; ++i) {
        palette.append(qRgb(raw[16 + i * 3], raw[17 + i * 3], raw[18 + i * 3]));
    }
    image.setColorTable(palette);
    screen_->setPixmap(QPixmap::fromImage(image).scaled(screen_->size(),
        Qt::KeepAspectRatio, Qt::FastTransformation));
    if (screen_->isHidden()) {
        screen_->show();
        screen_->setFocus();
    }
}
