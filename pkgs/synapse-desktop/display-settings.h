#pragma once
#include "../labwc/panel-abi.h"
#include <QRandomGenerator>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <QMessageBox>

struct DisplaySession {
    unsigned id=0, phase=0;
    int error=0;
    unsigned width=0, height=0, logicalW=0, logicalH=0, actual=0, maximum=0, hz=0, fps=0;
    static QString path() { return qEnvironmentVariable("XDG_RUNTIME_DIR") + "/syn-display/"; }
    bool read() {
        QFile file(path()+"status");
        if (!file.open(QIODevice::ReadOnly)) return false;
        return sscanf(file.read(256).constData(), "%u %u %d %u %u %u %u %u %u %u %u",
            &id,&phase,&error,&width,&height,&logicalW,&logicalH,&actual,&maximum,&hz,&fps)==11 &&
            width && height && logicalW && logicalH;
    }
    static bool send(unsigned id, unsigned op, QSize size={}, unsigned hz=0, unsigned fps=0) {
        QSaveFile file(path()+"request");
        QByteArray data=QStringLiteral("%1 %2 %3 %4 %5 %6\n").arg(id).arg(op)
            .arg(qMax(0,size.width())).arg(qMax(0,size.height())).arg(hz).arg(fps).toLatin1();
        return file.open(QIODevice::WriteOnly) && file.write(data)==data.size() && file.commit();
    }
};

static QString monitorName(const unsigned char *edid) {
    unsigned sum=0;
    for (int i=0;i<128;i++) sum+=edid[i];
    if ((sum&255) || memcmp(edid,"\0\xff\xff\xff\xff\xff\xff\0",8)) return {};
    unsigned code=edid[8]*256+edid[9];
    QString vendor;
    for (int shift : {10,5,0}) vendor+=QChar('A'-1+((code>>shift)&31));
    QString name;
    for (int i=54;i<=108;i+=18) {
        if (edid[i] || edid[i+1] || (edid[i+3]!=252 && edid[i+3]!=254)) continue;
        auto value=QString::fromLatin1(reinterpret_cast<const char*>(edid+i+5),13).trimmed();
        if (value.size()>name.size()) name=value;
        if (edid[i+3]==252) break;
    }
    return QStringLiteral("%1 %2 [%3]").arg(vendor,name).arg(edid[10]+edid[11]*256,4,16,QChar('0'));
}

static void previewDisplay(QWidget *page, QPushButton *button, QLabel *status, QSize size, unsigned hz, unsigned fps) {
    const unsigned id=QRandomGenerator::global()->bounded(2u,0x7fffffffu);
    if (!DisplaySession::send(id,1,size,hz,fps)) {
        status->setText(QStringLiteral("Не удалось отправить режим композитору."));
        return;
    }
    button->setEnabled(false);
    status->setText(QStringLiteral("Проверяем режим…"));
    auto *poll=new QTimer(page);
    QObject::connect(poll,&QTimer::timeout,page,[=,ticks=0,answered=false]() mutable {
        DisplaySession s;
        bool ours=s.read() && s.id==id;
        if (++ticks>40) {
            DisplaySession::send(id,3);
            status->setText(QStringLiteral("Нет подтверждения от композитора. Запрошен возврат."));
        } else if (!ours || s.phase==1) return;
        else if (s.phase==2) {
            if (answered) return;
            poll->stop();
            QMessageBox box(QMessageBox::Question,QStringLiteral("Экран"),QString(),
                QMessageBox::Yes|QMessageBox::No,page);
            box.button(QMessageBox::Yes)->setText(QStringLiteral("Сохранить"));
            box.button(QMessageBox::No)->setText(QStringLiteral("Вернуть"));
            box.setDefaultButton(QMessageBox::No);
            QTimer countdown;
            int seconds=12;
            auto update=[&]() { box.setText(QStringLiteral("Оставить этот режим? Возврат через %1 с.").arg(seconds)); };
            update();
            QObject::connect(&countdown,&QTimer::timeout,&box,[&]() {
                if (--seconds<=0) box.reject(); else update();
            });
            countdown.start(1000);
            bool keep=box.exec()==QMessageBox::Yes;
            answered=true;
            ticks=0;
            DisplaySession::send(id,keep ? 2 : 3);
            status->setProperty("keep",keep);
            poll->start(200);
            return;
        } else if (s.error) {
            status->setText(QStringLiteral("Ошибка изменения или сохранения режима (%1). Проверьте текущий режим.").arg(s.error));
        } else {
            status->setText(answered && status->property("keep").toBool() ?
                QStringLiteral("Режим сохранён.") : QStringLiteral("Восстановлен предыдущий режим."));
        }
        button->setEnabled(true);
        poll->stop();
        poll->deleteLater();
    });
    poll->start(200);
}
