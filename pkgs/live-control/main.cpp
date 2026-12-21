// Проверки Live-сеанса выполняются от имени пользователя, без повышения прав.
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTabWidget tabs;
    tabs.setWindowTitle("SynapseOS Live");
    tabs.resize(820, 540);
    QTemporaryDir tmp;
    QProcess job;
    auto button = [](QLayout *layout, QString title, auto action) {
        auto *b = new QPushButton(title);
        layout->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, b, action);
    };
    auto output = [](QLayout *layout) {
        auto *box = new QPlainTextEdit;
        box->setReadOnly(true);
        box->setMaximumBlockCount(1200);
        layout->addWidget(box);
        return box;
    };
    auto run = [&](QPlainTextEdit *box, QString path, QStringList args = {}, int stop = 0) {
        if (job.state() != QProcess::NotRunning) {
            QMessageBox::information(&tabs, "Live", "Дождитесь завершения текущей операции.");
            return;
        }
        job.disconnect();
        job.setProcessChannelMode(QProcess::MergedChannels);
        box->setPlainText(path + " " + args.join(' '));
        QObject::connect(&job,&QProcess::readyReadStandardOutput,box,[&,box] {
            box->appendPlainText(QString::fromLocal8Bit(job.readAllStandardOutput()));
        });
        QObject::connect(&job,&QProcess::errorOccurred,box,[&,box] {box->appendPlainText(job.errorString());});
        QObject::connect(&job,&QProcess::finished,box,[box](int code,QProcess::ExitStatus status) {
            box->appendPlainText(status == QProcess::NormalExit ? QString("Код выхода %1").arg(code) : "Процесс прерван");
        });
        job.start(path,args);
        if (stop) {
            auto *timer = new QTimer(&job);
            timer->setSingleShot(true);
            QObject::connect(timer,&QTimer::timeout,&job,&QProcess::terminate);
            QObject::connect(&job,&QProcess::finished,timer,&QTimer::stop);
            timer->start(stop);
        }
    };
    QWidget hw;
    auto *layout = new QVBoxLayout(&hw);
    auto *first = new QHBoxLayout;
    auto *second = new QHBoxLayout;
    layout->addLayout(first);
    layout->addLayout(second);
    auto *log = output(layout);
    tabs.addTab(&hw,"Оборудование");
    button(first,"Система",[&]{run(log,"/bin/hwinfo");});
    button(first,"PCI",[&]{run(log,"/bin/lspci");});
    button(first,"USB",[&]{run(log,"/bin/lsusb");});
    button(first,"OpenGL",[&]{
        QOpenGLContext ctx;
        QOffscreenSurface surface;
        if (ctx.create()) {
            surface.setFormat(ctx.format());
            surface.create();
            if (ctx.makeCurrent(&surface)) {
                log->setPlainText("OpenGL приложения");
                for (auto k : {GL_VENDOR, GL_RENDERER, GL_VERSION}) {
                    auto *s = ctx.functions()->glGetString(k);
                    if (s) log->appendPlainText(QString::fromUtf8(reinterpret_cast<const char *>(s)));
                }
                ctx.doneCurrent();
                return;
            }
        }
        log->setPlainText("Контекст OpenGL недоступен.");
    });
    auto *camera = new QComboBox;
    for (auto path : QDir("/dev").entryList({"video*"},QDir::System | QDir::Files))
        camera->addItem("/dev/"+path);
    second->addWidget(camera);
    button(second,"Камера",[&]{
        if (camera->currentText().isEmpty()) log->setPlainText("Камера не обнаружена в /dev");
        else run(log,"/bin/recorder",{"preview",camera->currentText()});
    });
    button(second,"Динамики",[&]{
        if (!tmp.isValid()) return;
        QFile tone(tmp.filePath("tone.raw"));
        if (!tone.open(QIODevice::WriteOnly)) return;
        for (int i=0;i<48000;++i) {
            qint16 pair[2]={0,0};
            pair[i/24000]=qint16(4000*std::sin(i*6.283185307*440/48000));
            tone.write(reinterpret_cast<const char*>(pair),4);
        }
        tone.close();
        run(log,"/usr/bin/paplay",{"--raw","--format=s16le","--rate=48000","--channels=2",tone.fileName()});
    });
    button(second,"Микрофон (4 с)",[&]{
        if (tmp.isValid()) run(log,"/bin/recorder",{"voice",tmp.filePath("voice.wav")},4000);
    });
    button(second,"Прослушать",[&]{
        if (tmp.isValid()) run(log,"/usr/bin/paplay",{tmp.filePath("voice.wav")});
    });
    log->setPlainText("Проверки запускаются вручную. Тест звука воспроизводит левый и правый каналы по очереди. Запись микрофона хранится только до закрытия окна.");
    QWidget disks;
    auto *dl = new QVBoxLayout(&disks);
    tabs.addTab(&disks,"Управление разделами");
    auto *tools = new QHBoxLayout;
    dl->addLayout(tools);
    auto *target = new QComboBox;
    target->addItem("Выберите диск или образ",QString());
    for (auto path : QDir("/dev").entryList(QDir::System | QDir::Files))
        if (QRegularExpression("^(vd[a-z]|sd[a-z]|nvme[0-9]+n[0-9]+)$").match(path).hasMatch())
            target->addItem("/dev/"+path,"/dev/"+path);
    tools->addWidget(target);
    auto *report = output(dl);
    auto path = [&]{return target->currentData().toString();};
    auto refresh = [&]{
        if (path().isEmpty()) run(report,"/bin/lsblk");
        else run(report,"/bin/sgdisk",{"-p",path()});
    };
    button(tools,"Открыть RAW",[&]{
        auto file = QFileDialog::getOpenFileName(&tabs,"Образ диска",QDir::homePath(),"RAW (*.raw *.img)",nullptr,QFileDialog::DontUseNativeDialog);
        if (file.isEmpty() || !QFileInfo(file).isFile()) return;
        target->addItem(file,file);
        target->setCurrentIndex(target->count()-1);
        refresh();
    });
    button(tools,"Разметка",refresh);
    button(tools,"Все диски",[&]{run(report,"/bin/lsblk");});
    auto *row = new QHBoxLayout;
    dl->addLayout(row);
    auto number = [&](QString title,int value) {
        auto *s = new QSpinBox;
        s->setRange(1,2147483647);
        s->setValue(value);
        s->setPrefix(title+" ");
        s->setSuffix(" МиБ");
        row->addWidget(s);
        return s;
    };
    auto *begin = number("Начало",1);
    auto *end = number("Конец",128);
    button(row,"Создать раздел",[&]{
        auto dev = path();
        if (dev.isEmpty() || begin->value()>=end->value()) return;
        if (!QFileInfo(dev).isWritable()) {
            report->setPlainText("Нет доступа к записи. Для системного диска откройте Console Live и запустите rescue.");
            return;
        }
        auto a=QString::number(begin->value())+"MiB", b=QString::number(end->value())+"MiB";
        if (QMessageBox::question(&tabs,"Записать таблицу разделов?",
            "Добавить раздел GPT на "+dev+" от "+a+" до "+b+" без форматирования?",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
            run(report,"/bin/sgdisk",{"-n",QString("0:%1M:+%2M").arg(begin->value()).arg(end->value()-begin->value()),"-p",dev});
    });
    report->setPlainText("Выберите диск и нажмите «Разметка». Новый раздел создаётся в свободном месте подготовленной GPT. Доступ ограничен правами сеанса.");
    if (app.arguments().contains("--disks")) tabs.setCurrentIndex(1);
    tabs.show();
    int result=app.exec();
    if (job.state()!=QProcess::NotRunning) {
        if (job.program()=="/bin/sgdisk") job.waitForFinished(-1);
        else { job.terminate(); if (!job.waitForFinished(2000)) job.kill(); }
    }
    return result;
}
