// main.cpp: графическое управление заданиями backup
// Автор: Елчинян Арен Артурович, 2026. Qt 6, SynapseOS, пользовательские приложения
// Первое и последнее изменение: 17.12.2026. Доступ: общедоступный
#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QTimeEdit>
#include <QTime>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QRegularExpression>
#include <QProcess>
#include <QTimer>
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    if(app.arguments().contains("--scheduler")) {
        QTimer timer;
        QProcess process;
        auto due=[&]{
            if(process.state()==QProcess::NotRunning && QDir(QDir::homePath()+"/.synapse-backup").exists())
                process.start("/bin/backup",{"job","due"});
        };
        QObject::connect(&timer,&QTimer::timeout,due);
        timer.start(60000);
        due();
        return app.exec();
    }
    QWidget window; window.setWindowTitle("Synapse Backup");window.resize(740,480);
    QVBoxLayout layout(&window);
    auto *form=new QFormLayout;
    auto *jobs=new QComboBox; jobs->setEditable(true);
    auto *folders=new QPlainTextEdit;
    folders->setPlaceholderText("Каждая папка с новой строки");
    auto *dest=new QLineEdit;dest->setPlaceholderText("/media/backup или sftp:user@host:/repository");
    auto *time=new QTimeEdit(QTime(23,0));time->setDisplayFormat("HH:mm");
    auto *daily=new QCheckBox("Ежедневно в текущем сеансе");
    auto *status=new QLabel("Удалённый архив требует настроенного restic и RESTIC_PASSWORD_FILE");
    status->setWordWrap(true);
    auto *buttons=new QHBoxLayout;
    auto button=[&](QString text){auto b=new QPushButton(text);buttons->addWidget(b);return b;};
    auto add=button("Добавить папку"),save=button("Сохранить"),run=button("Запустить"),restore=button("Восстановить TAR");
    form->addRow("Задание",jobs);form->addRow("Источники",folders);form->addRow("Назначение",dest);
    form->addRow(daily,time);layout.addLayout(form);layout.addLayout(buttons);layout.addWidget(status);
    QDir dir(QDir::homePath()+"/.synapse-backup");
    auto refresh=[&]{
        QFile f(dir.filePath(jobs->currentText()));
        if(!QRegularExpression("^[a-zA-Z0-9_-]{1,64}$").match(jobs->currentText()).hasMatch() ||
           !QFileInfo(f).isFile() || QFileInfo(f).isSymLink() || !f.open(QIODevice::ReadOnly))return;
        auto when=QString::fromUtf8(f.readLine()).trimmed();
        daily->setChecked(when!="off");if(daily->isChecked())time->setTime(QTime::fromString(when,"HH:mm"));
        dest->setText(QString::fromUtf8(f.readLine()).chopped(1));folders->setPlainText(QString::fromUtf8(f.readAll()));
    };
    jobs->addItems(dir.entryList(QDir::Files|QDir::NoSymLinks));refresh();
    QObject::connect(jobs,&QComboBox::activated,&window,refresh);
    QObject::connect(add,&QPushButton::clicked,[&]{auto p=QFileDialog::getExistingDirectory(&window,"Источник");if(!p.isEmpty())folders->appendPlainText(p);});
    QProcess proc;
    auto invoke=[&](QStringList a){
        if(proc.state()!=QProcess::NotRunning)return;
        status->setText("Выполняется…");proc.start("/bin/backup",a);
    };
    QObject::connect(&proc,&QProcess::finished,[&](int code,QProcess::ExitStatus exit){
        status->setText(!code && exit==QProcess::NormalExit?"Готово":QString("Ошибка задания, код %1").arg(code));
        if(!code && proc.arguments().value(1)=="save"){
            auto name=proc.arguments().value(2);if(jobs->findText(name)<0)jobs->addItem(name);
        }
    });
    QObject::connect(&proc,&QProcess::errorOccurred,[&]{status->setText(proc.errorString());});
    QObject::connect(save,&QPushButton::clicked,[&]{
        QStringList a={"job","save",jobs->currentText(),daily->isChecked()?time->text():"off",dest->text()};
        a+=folders->toPlainText().split('\n',Qt::SkipEmptyParts);invoke(a);
    });
    QObject::connect(run,&QPushButton::clicked,[&]{invoke({"job","run",jobs->currentText()});});
    QObject::connect(restore,&QPushButton::clicked,[&]{
        auto file=QFileDialog::getOpenFileName(&window,"Архив");if(file.isEmpty())return;
        auto path=QFileDialog::getExistingDirectory(&window,"Пустая папка");
        if(!path.isEmpty())invoke({"restore",file,path});
    });
    window.show();return app.exec();
}
