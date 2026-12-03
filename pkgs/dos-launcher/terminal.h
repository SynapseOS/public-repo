// terminal.h: Окно DOS с текстовым терминалом и выводом VGA
// Автор: Елчинян Арен Артурович, 2026, архитектура AMD64 и ARM64, ABI Qt6 и POSIX
// Подсистема: графические приложения, первое и последнее изменение: 03.12.2026, доступ: общедоступный
#pragma once
#include <QWidget>
#include <QString>
#include <QStringList>
class QProcess;
class QPlainTextEdit;
class QLineEdit;
class QLabel;
class QTemporaryDir;

class DosTerminal final : public QWidget {
public:
    // Создать отдельное окно и процесс исполнителя
    DosTerminal(const QString &root, const QString &program = {}, const QStringList &arguments = {});
    // Остановить только принадлежащий окну процесс до удаления временного кадра
    ~DosTerminal() override;
private:
    // Перенести очередной согласованный кадр в поверхность Qt Wayland
    void refreshFrame();
    // Добавить вывод без интерпретации его как разметки
    void output(const QByteArray &bytes);
    QProcess *process_;
    QPlainTextEdit *text_;
    QLineEdit *input_;
    QLabel *screen_;
    QTemporaryDir *temporary_;
    QString frame_;
    quint32 lastSequence_ = 0;
    bool hasFrame_ = false;
};
