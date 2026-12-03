// main.cpp: окно Wayland для проверки вывода кадров и узоров
// Автор: Елчинян Арен Артурович, 2026, архитектура x86_64, ABI Qt 6 и POSIX

// Описание файла: рисует тестовые кадры и показывает скорость отрисовки
// Подсистема: графические тесты
// Первое изменение: 02.12.2026
// Последнее изменение: 02.12.2026
// Доступ: общедоступный

#include <QApplication>
#include <QElapsedTimer>
#include <QFont>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QTimer>
#include <QWidget>

#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

class Formula final {
public:
    // Разобрать выражение один раз до начала отрисовки
    bool compile(const QString &text, QString *error) {
        source_ = text.toUtf8().toStdString();
        if (source_.size() > 256U) {
            *error = QStringLiteral("Формула длиннее 256 символов");
            return false;
        }

        const std::size_t equal = source_.find('=');
        if (equal != std::string::npos) {
            std::string target;
            for (std::size_t index = 0; index < equal; ++index) {
                if (!std::isspace(static_cast<unsigned char>(source_[index]))) {
                    target += source_[index];
                }
            }

            if (target != "frame[pos]") {
                *error = QStringLiteral("Слева от = должно быть frame[pos]");
                return false;
            }

            source_.erase(0, equal + 1U);
        }

        cursor_ = 0;
        depth_ = 0;
        nodes_.clear();
        error_.clear();
        root_ = parseExpression();
        skipSpaces();

        if (root_ < 0 || cursor_ != source_.size()) {
            if (error_.isEmpty()) {
                error_ = QStringLiteral("Лишний символ в позиции %1").arg(cursor_ + 1U);
            }
            *error = error_;
            return false;
        }

        return true;
    }

    // Вычислить выражение для одного пикселя
    double evaluate(int x, int y, std::uint32_t frame, const QImage &previous) const {
        Context context{x, y, previous.width(), previous.height(), frame, previous};
        return evaluateNode(root_, context);
    }

private:
    enum class Kind {
        Number, X, Y, Frame, Position, Width, Height, Pi, Add, Subtract, Multiply,
        Divide, Modulo, Negate, Sin, Cos, Tan, Sqrt, Abs, Min, Max, Rgb, Pixel, FramePixel
    };

    struct Node {
        Kind kind;
        int first = -1;
        int second = -1;
        int third = -1;
        double number = 0.0;
    };

    struct Context {
        int x;
        int y;
        int width;
        int height;
        std::uint32_t frame;
        const QImage &previous;
    };

    // Пропустить пробелы между частями формулы
    void skipSpaces() {
        while (cursor_ < source_.size() &&
               std::isspace(static_cast<unsigned char>(source_[cursor_]))) {
            ++cursor_;
        }
    }

    // Прочитать ожидаемый знак
    bool take(char symbol) {
        skipSpaces();
        if (cursor_ < source_.size() && source_[cursor_] == symbol) {
            ++cursor_;
            return true;
        }

        return false;
    }

    // Добавить узел в разобранное выражение
    int addNode(Kind kind, int first = -1, int second = -1, int third = -1, double number = 0.0) {
        if (nodes_.size() >= 128U) {
            error_ = QStringLiteral("Формула слишком сложная");
            return -1;
        }

        nodes_.push_back({kind, first, second, third, number});
        return static_cast<int>(nodes_.size() - 1U);
    }

    // Разобрать сложение и вычитание
    int parseExpression() {
        if (++depth_ > 32) {
            error_ = QStringLiteral("Слишком много вложенных скобок");
            --depth_;
            return -1;
        }

        int left = parseTerm();
        while (left >= 0) {
            Kind operation;
            if (take('+')) {
                operation = Kind::Add;
            } else if (take('-')) {
                operation = Kind::Subtract;
            } else {
                break;
            }

            const int right = parseTerm();
            if (right < 0) {
                left = -1;
                break;
            }

            left = addNode(operation, left, right);
        }

        --depth_;
        return left;
    }

    // Разобрать умножение, деление и остаток
    int parseTerm() {
        int left = parseUnary();
        while (left >= 0) {
            Kind operation;
            if (take('*')) {
                operation = Kind::Multiply;
            } else if (take('/')) {
                operation = Kind::Divide;
            } else if (take('%')) {
                operation = Kind::Modulo;
            } else {
                break;
            }

            const int right = parseUnary();
            if (right < 0) {
                return -1;
            }

            left = addNode(operation, left, right);
        }

        return left;
    }

    // Разобрать знак перед значением
    int parseUnary() {
        if (take('+')) {
            return parseUnary();
        }

        if (take('-')) {
            const int value = parseUnary();
            return value < 0 ? -1 : addNode(Kind::Negate, value);
        }

        return parsePrimary();
    }

    // Разобрать число с точкой и необязательной степенью десяти
    int parseNumber() {
        double value = 0.0;
        bool hasDigits = false;
        while (cursor_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[cursor_]))) {
            value = value * 10.0 + static_cast<double>(source_[cursor_++] - '0');
            hasDigits = true;
        }

        if (cursor_ < source_.size() && source_[cursor_] == '.') {
            ++cursor_;
            double place = 0.1;
            while (cursor_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[cursor_]))) {
                value += static_cast<double>(source_[cursor_++] - '0') * place;
                place *= 0.1;
                hasDigits = true;
            }
        }

        if (!hasDigits) {
            error_ = QStringLiteral("Ожидалось число в позиции %1").arg(cursor_ + 1U);
            return -1;
        }

        if (cursor_ < source_.size() && (source_[cursor_] == 'e' || source_[cursor_] == 'E')) {
            ++cursor_;
            int sign = 1;
            if (take('-')) {
                sign = -1;
            } else {
                (void)take('+');
            }

            int exponent = 0;
            bool exponentDigits = false;
            while (cursor_ < source_.size() && std::isdigit(static_cast<unsigned char>(source_[cursor_]))) {
                exponent = exponent * 10 + source_[cursor_++] - '0';
                if (exponent > 308) {
                    error_ = QStringLiteral("Слишком большая степень числа");
                    return -1;
                }
                exponentDigits = true;
            }

            if (!exponentDigits) {
                error_ = QStringLiteral("Ожидалась степень числа");
                return -1;
            }

            value *= std::pow(10.0, sign * exponent);
        }

        return addNode(Kind::Number, -1, -1, -1, value);
    }

    // Разобрать имя переменной или функцию
    int parseName() {
        const std::size_t begin = cursor_;
        while (cursor_ < source_.size() &&
               (std::isalnum(static_cast<unsigned char>(source_[cursor_])) || source_[cursor_] == '_')) {
            ++cursor_;
        }

        const std::string name = source_.substr(begin, cursor_ - begin);
        if (name == "frame" && take('[')) {
            const int index = parseExpression();
            if (index < 0 || !take(']')) {
                error_ = QStringLiteral("Ожидалась ] после frame[");
                return -1;
            }
            return addNode(Kind::FramePixel, index);
        }

        if (take('(')) {
            const int first = parseExpression();
            if (first < 0) {
                return -1;
            }

            int second = -1;
            int third = -1;
            if (take(',')) {
                second = parseExpression();
                if (second < 0) {
                    return -1;
                }
            }
            if (take(',')) {
                third = parseExpression();
                if (third < 0) {
                    return -1;
                }
            }
            if (!take(')')) {
                error_ = QStringLiteral("Ожидалась ) после функции %1").arg(QString::fromStdString(name));
                return -1;
            }

            if (second < 0 && third < 0) {
                if (name == "sin") {
                    return addNode(Kind::Sin, first);
                }
                if (name == "cos") {
                    return addNode(Kind::Cos, first);
                }
                if (name == "tan") {
                    return addNode(Kind::Tan, first);
                }
                if (name == "sqrt") {
                    return addNode(Kind::Sqrt, first);
                }
                if (name == "abs") {
                    return addNode(Kind::Abs, first);
                }
            }
            if (second >= 0 && third < 0) {
                if (name == "min") {
                    return addNode(Kind::Min, first, second);
                }
                if (name == "max") {
                    return addNode(Kind::Max, first, second);
                }
                if (name == "pixel") {
                    return addNode(Kind::Pixel, first, second);
                }
            }
            if (second >= 0 && third >= 0 && name == "rgb") {
                return addNode(Kind::Rgb, first, second, third);
            }
        } else {
            if (name == "x") {
                return addNode(Kind::X);
            }
            if (name == "y") {
                return addNode(Kind::Y);
            }
            if (name == "i") {
                return addNode(Kind::Frame);
            }
            if (name == "pos") {
                return addNode(Kind::Position);
            }
            if (name == "w") {
                return addNode(Kind::Width);
            }
            if (name == "h") {
                return addNode(Kind::Height);
            }
            if (name == "pi") {
                return addNode(Kind::Pi);
            }
        }

        error_ = QStringLiteral("Неизвестное имя или набор аргументов: %1").arg(QString::fromStdString(name));
        return -1;
    }

    // Разобрать значение в скобках, число или имя
    int parsePrimary() {
        skipSpaces();
        if (take('(')) {
            const int value = parseExpression();
            if (value < 0 || !take(')')) {
                error_ = QStringLiteral("Ожидалась закрывающая скобка");
                return -1;
            }
            return value;
        }

        if (cursor_ < source_.size() &&
            (std::isdigit(static_cast<unsigned char>(source_[cursor_])) || source_[cursor_] == '.')) {
            return parseNumber();
        }

        if (cursor_ < source_.size() && std::isalpha(static_cast<unsigned char>(source_[cursor_]))) {
            return parseName();
        }

        error_ = QStringLiteral("Ожидалось значение в позиции %1").arg(cursor_ + 1U);
        return -1;
    }

    // Привести конечное число к одному цветовому каналу
    static std::uint32_t channel(double value) {
        if (!std::isfinite(value)) {
            return 0U;
        }

        double wrapped = std::fmod(std::trunc(value), 256.0);
        if (wrapped < 0.0) {
            wrapped += 256.0;
        }
        return static_cast<std::uint32_t>(wrapped);
    }

    // Прочитать цвет из предыдущего готового кадра
    static double previousPixel(double x, double y, const Context &context) {
        if (!std::isfinite(x) || !std::isfinite(y) || x < 0.0 || y < 0.0 ||
            x >= context.width || y >= context.height) {
            return 0.0;
        }

        const auto *line = reinterpret_cast<const std::uint32_t *>(
            context.previous.constScanLine(static_cast<int>(y)));
        return static_cast<double>(line[static_cast<int>(x)] & 0x00ffffffU);
    }

    // Вычислить один узел с заданными координатами
    double evaluateNode(int index, const Context &context) const {
        const Node &node = nodes_[static_cast<std::size_t>(index)];
        switch (node.kind) {
        case Kind::Number:
            return node.number;
        case Kind::X:
            return context.x;
        case Kind::Y:
            return context.y;
        case Kind::Frame:
            return context.frame;
        case Kind::Position:
            return context.y * static_cast<double>(context.width) + context.x;
        case Kind::Width:
            return context.width;
        case Kind::Height:
            return context.height;
        case Kind::Pi:
            return 3.14159265358979323846;
        default:
            break;
        }

        const double first = evaluateNode(node.first, context);
        switch (node.kind) {
        case Kind::Negate:
            return -first;
        case Kind::Sin:
            return std::sin(first);
        case Kind::Cos:
            return std::cos(first);
        case Kind::Tan:
            return std::tan(first);
        case Kind::Sqrt:
            return first < 0.0 ? 0.0 : std::sqrt(first);
        case Kind::Abs:
            return std::fabs(first);
        case Kind::FramePixel: {
            const double count = static_cast<double>(context.width) * context.height;
            if (!std::isfinite(first) || first < 0.0 || first >= count || context.width <= 0) {
                return 0.0;
            }
            const std::int64_t position = static_cast<std::int64_t>(first);
            return previousPixel(position % context.width, position / context.width, context);
        }
        default:
            break;
        }

        const double second = evaluateNode(node.second, context);
        switch (node.kind) {
        case Kind::Add:
            return first + second;
        case Kind::Subtract:
            return first - second;
        case Kind::Multiply:
            return first * second;
        case Kind::Divide:
            return second == 0.0 ? 0.0 : first / second;
        case Kind::Modulo:
            return second == 0.0 ? 0.0 : std::fmod(first, second);
        case Kind::Min:
            return std::fmin(first, second);
        case Kind::Max:
            return std::fmax(first, second);
        case Kind::Pixel:
            return previousPixel(first, second, context);
        case Kind::Rgb: {
            const double third = evaluateNode(node.third, context);
            const std::uint32_t color = (channel(first) << 16U) | (channel(second) << 8U) |
                channel(third);
            return static_cast<double>(color);
        }
        default:
            return 0.0;
        }
    }

    std::string source_;
    std::size_t cursor_ = 0;
    int depth_ = 0;
    int root_ = -1;
    QString error_;
    std::vector<Node> nodes_;
};

class PatternWindow final : public QWidget {
public:
    // Подготовить окно и запустить непрерывное обновление
    PatternWindow() {
        setWindowTitle(QStringLiteral("Тест узоров Wayland"));
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(320, 240);
        resize(800, 600);

        formulaEdit_ = new QLineEdit(this);
        formulaEdit_->setText(QStringLiteral("frame[pos] = x * y * i"));
        formulaEdit_->setFont(QFont(QStringLiteral("DejaVu Sans Mono"), 10));
        formulaEdit_->setToolTip(QStringLiteral(
            "x, y, i, pos, w, h, pi\n"
            "sin, cos, tan, sqrt, abs, min, max, rgb\n"
            "pixel(x,y) и frame[pos] читают предыдущий кадр\n"
            "Пример: rgb(128+127*sin(x/20+i/10), 128+127*cos(y/20), 64)"));
        applyButton_ = new QPushButton(QStringLiteral("Применить"), this);
        connect(formulaEdit_, &QLineEdit::returnPressed, this, [this]() { applyFormula(); });
        connect(formulaEdit_, &QLineEdit::textEdited, this, [this]() {
            formulaError_ = QStringLiteral("Изменения формулы пока не применены");
            update();
        });
        connect(applyButton_, &QPushButton::clicked, this, [this]() { applyFormula(); });
        layoutEditor();

        Formula initial;
        QString error;
        if (initial.compile(formulaEdit_->text(), &error)) {
            formula_ = std::move(initial);
        } else {
            formulaError_ = error;
            (void)formula_.compile(QStringLiteral("0"), &error);
        }

        fpsClock_.start();
        timer_.setTimerType(Qt::PreciseTimer);
        connect(&timer_, &QTimer::timeout, this, QOverload<>::of(&PatternWindow::update));
        timer_.start(0);
    }

protected:
    // Нарисовать следующий кадр и обновить счётчик FPS
    void paintEvent(QPaintEvent *event) override {
        (void)event;

        if (frameImage_.size() != size() || previousImage_.size() != size()) {
            frameImage_ = QImage(size(), QImage::Format_RGB32);
            previousImage_ = QImage(size(), QImage::Format_RGB32);
            if (!previousImage_.isNull()) {
                previousImage_.fill(0xff000000U);
            }
        }

        QPainter painter(this);
        if (frameImage_.isNull() || previousImage_.isNull()) {
            painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("Недостаточно памяти для кадра"));
            return;
        }

        fillFrame();
        painter.drawImage(0, 0, frameImage_);

        ++framesInInterval_;
        const qint64 elapsed = fpsClock_.elapsed();
        if (elapsed >= 1000) {
            fps_ = static_cast<double>(framesInInterval_) * 1000.0 / static_cast<double>(elapsed);
            framesInInterval_ = 0;
            fpsClock_.restart();
            std::printf("pattern=%d frame=%u fps=%.1f\n", pattern_, frameNumber_, fps_);
            std::fflush(stdout);
        }

        painter.fillRect(0, 0, width(), 116, QColor(20, 28, 35));
        painter.setPen(Qt::white);
        painter.setFont(QFont(QStringLiteral("DejaVu Sans Mono"), 10));
        painter.drawText(12, 22, QStringLiteral("%1    Кадр: %2    FPS: %3")
            .arg(patternName(), QString::number(frameNumber_), QString::number(fps_, 'f', 1)));
        painter.drawText(12, 44, QStringLiteral("Стрелки: сменить узор    Esc: закрыть"));
        painter.setFont(QFont(QStringLiteral("DejaVu Sans Mono"), 9));
        painter.setPen(formulaError_.isEmpty() ? Qt::white : QColor(255, 180, 180));
        painter.drawText(12, 108, formulaError_.isEmpty()
            ? QStringLiteral("Формула: sin, cos, rgb, pixel(x,y), frame[pos] | пиксели из прошлого кадра")
            : formulaError_);

        std::swap(frameImage_, previousImage_);
        ++frameNumber_;
    }

    // Переключить узор стрелками или закрыть окно
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Right || event->key() == Qt::Key_Down) {
            pattern_ = (pattern_ + 1) % patternCount;
            update();
            return;
        }

        if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Up) {
            pattern_ = (pattern_ + patternCount - 1) % patternCount;
            update();
            return;
        }

        if (event->key() == Qt::Key_Escape) {
            close();
            return;
        }

        QWidget::keyPressEvent(event);
    }

    // Сохранить положение редактора при изменении размера окна
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        layoutEditor();
    }

private:
    static constexpr int patternCount = 5;

    // Расположить поле формулы и кнопку без наложения
    void layoutEditor() {
        if (formulaEdit_ == nullptr || applyButton_ == nullptr) {
            return;
        }

        formulaEdit_->setGeometry(12, 57, width() - 126, 30);
        applyButton_->setGeometry(width() - 106, 57, 94, 30);
    }

    // Проверить выражение и включить узор формулы
    void applyFormula() {
        Formula candidate;
        QString error;
        if (!candidate.compile(formulaEdit_->text(), &error)) {
            formulaError_ = error;
            update();
            return;
        }

        formula_ = std::move(candidate);
        formulaError_.clear();
        pattern_ = patternCount - 1;
        setFocus();
        update();
    }

    // Вернуть название выбранного узора
    QString patternName() const {
        switch (pattern_) {
        case 0:
            return QStringLiteral("x * y + кадр");
        case 1:
            return QStringLiteral("Исключающее ИЛИ");
        case 2:
            return QStringLiteral("Шахматная доска");
        case 3:
            return QStringLiteral("Кольца");
        default:
            return QStringLiteral("Формула");
        }
    }

    // Привести результат формулы к цвету RGB
    static std::uint32_t formulaColor(double value) {
        if (!std::isfinite(value)) {
            return 0xff000000U;
        }

        double wrapped = std::fmod(std::trunc(value), 16777216.0);
        if (wrapped < 0.0) {
            wrapped += 16777216.0;
        }
        return 0xff000000U | static_cast<std::uint32_t>(wrapped);
    }

    // Рассчитать цвет одного пикселя для текущего узора
    std::uint32_t pixelColor(int x, int y) const {
        const std::uint32_t ux = static_cast<std::uint32_t>(x);
        const std::uint32_t uy = static_cast<std::uint32_t>(y);

        switch (pattern_) {
        case 0:
            return 0xff000000U | (ux * uy + frameNumber_);
        case 1: {
            const std::uint32_t value = (ux ^ uy ^ frameNumber_) & 0xffU;
            return 0xff000000U | (value << 16U) | ((255U - value) << 8U) | value;
        }
        case 2: {
            const std::uint32_t tile = (((ux + frameNumber_) / 32U) ^ (uy / 32U)) & 1U;
            return tile == 0U ? 0xff185c91U : 0xfff4f6f7U;
        }
        case 3: {
            const std::int64_t dx = static_cast<std::int64_t>(x) - width() / 2;
            const std::int64_t dy = static_cast<std::int64_t>(y) - height() / 2;
            const std::uint32_t value = static_cast<std::uint32_t>((dx * dx + dy * dy) / 512) + frameNumber_;
            return 0xff000000U | ((value & 0xffU) << 16U) | (((value * 3U) & 0xffU) << 8U) |
                ((value * 5U) & 0xffU);
        }
        default:
            return formulaColor(formula_.evaluate(x, y, frameNumber_, previousImage_));
        }
    }

    // Заполнить изображение пикселями выбранного узора
    void fillFrame() {
        for (int y = 0; y < frameImage_.height(); ++y) {
            auto *line = reinterpret_cast<std::uint32_t *>(frameImage_.scanLine(y));
            for (int x = 0; x < frameImage_.width(); ++x) {
                line[x] = pixelColor(x, y);
            }
        }
    }

    QImage frameImage_;
    QImage previousImage_;
    QElapsedTimer fpsClock_;
    QTimer timer_;
    QLineEdit *formulaEdit_ = nullptr;
    QPushButton *applyButton_ = nullptr;
    Formula formula_;
    QString formulaError_;
    std::uint32_t frameNumber_ = 0;
    int framesInInterval_ = 0;
    int pattern_ = 0;
    double fps_ = 0.0;
};

// Проверить разбор формул, функции и чтение прошлого кадра
static int runSelfTest() {
    QImage previous(4, 4, QImage::Format_RGB32);
    previous.fill(0xff000000U);
    previous.setPixel(0, 0, 0xff000034U);
    previous.setPixel(1, 1, 0xff000012U);

    Formula formula;
    QString error;
    if (!formula.compile(QStringLiteral("frame[pos] = x * y * i"), &error) ||
        formula.evaluate(2, 3, 4, previous) != 24.0) {
        std::fprintf(stderr, "formula multiplication failed\n");
        return 1;
    }

    if (!formula.compile(QStringLiteral("sin(pi / 2) + cos(0)"), &error) ||
        std::fabs(formula.evaluate(0, 0, 0, previous) - 2.0) > 0.000001) {
        std::fprintf(stderr, "formula trigonometry failed\n");
        return 1;
    }

    if (!formula.compile(QStringLiteral("pixel(1, 1) + frame[0]"), &error) ||
        formula.evaluate(0, 0, 0, previous) != 70.0) {
        std::fprintf(stderr, "formula pixel read failed\n");
        return 1;
    }

    if (formula.compile(QStringLiteral("frame[pos] = sin("), &error)) {
        std::fprintf(stderr, "invalid formula accepted\n");
        return 1;
    }

    std::puts("WAYLAND_PATTERN_TEST_PASS");
    return 0;
}

// Открыть тестовое окно в графическом сеансе
int main(int argc, char **argv) {
    if (argc == 2 && std::strcmp(argv[1], "--self-test") == 0) {
        return runSelfTest();
    }

    QApplication application(argc, argv);
    PatternWindow window;
    window.show();
    window.setFocus();
    return application.exec();
}
