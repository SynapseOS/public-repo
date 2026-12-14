/*
    player.cpp: Медиаплеер VLC с выводом видео и звука для SynapseOS
    Автор: Елчинян Арен Артурович, 2026
    Архитектура: x86_64 и AArch64, ABI: Qt 6, libVLC и musl

    Описание: Интерфейс VLC на Qt 6 поверх libVLC: меню как в VLC, плейлист, полный экран,
    выбор аудиоустройства, эффекты, информация о медиа и снимки кадров
    Подсистема: мультимедиа
    Первое изменение: 21.11.2026
    Последнее изменение: 14.12.2026
    Доступ: общедоступный

    Родной Qt-интерфейс VLC 3 требует Qt 5, поэтому окно сделано заново на Qt 6.
    Видео приходит через vmem в кадрах RV32, звук через amem в OSS-устройство.
    Устройство открыто без блокировки: HDA тогда ведёт непрерывное кольцо DMA, а блокирующая
    запись проигрывает каждый кусок отдельно с хвостом тишины, и звук идёт рывками.
    Аудиоустройства берутся из каталога выходов HDA (ioctl 0x4601 и 0x4602 на /dev/dsp)
    и из отдельных узлов /dev/audio-hdmi и /dev/audio-jack на ARM64.
*/

#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimeEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <vlc/vlc.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <memory>
#include <poll.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr int kVolumeMax = 125;
constexpr int kVolumeStep = 5;
constexpr int kRecentMax = 10;
constexpr int kSeekRange = 10000;
constexpr int kHideDelay = 3000;
constexpr int kAudioFailedEvent = -1;
constexpr int kRolePath = Qt::UserRole;
constexpr int kRoleLocation = Qt::UserRole + 1;

// Каталог выходов HDA, раскладка совпадает с модулем ядра audio-hda
constexpr unsigned long kHdaOutputs = 0x4601;
constexpr unsigned long kHdaSelect = 0x4602;
constexpr unsigned kHdaMaxOutputs = 8;

struct HdaOutputInfo {
    uint32_t codec;
    uint32_t pin;
    uint32_t config;
    uint32_t flags;
};

struct HdaOutputList {
    uint32_t count;
    HdaOutputInfo outputs[kHdaMaxOutputs];
};

constexpr uint32_t kHdaFlagHdmi = 1;
constexpr uint32_t kHdaFlagActive = 2;
constexpr uint32_t kHdaFlagConnected = 4;

const char *const kSystemDevice = "/dev/dsp";
const char *const kFontFile = "/usr/share/fonts/opensans/OpenSans-Regular.ttf";
const char *const kLogoFile = "/usr/share/icons/hicolor/128x128/apps/vlc.png";
const char *const kIconFile = "/usr/share/icons/hicolor/48x48/apps/vlc.png";

QString appTitle() {
    return QStringLiteral("Медиапроигрыватель VLC");
}

const QStringList &mediaSuffixes() {
    static const QStringList suffixes = {
        QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("mkv"), QStringLiteral("webm"),
        QStringLiteral("avi"), QStringLiteral("mov"), QStringLiteral("mpeg"), QStringLiteral("mpg"),
        QStringLiteral("ts"), QStringLiteral("m2ts"), QStringLiteral("ogv"), QStringLiteral("flv"),
        QStringLiteral("3gp"), QStringLiteral("wmv"), QStringLiteral("mp3"), QStringLiteral("m4a"),
        QStringLiteral("aac"), QStringLiteral("wav"), QStringLiteral("flac"), QStringLiteral("ogg"),
        QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("wma"), QStringLiteral("mka"),
        QStringLiteral("m3u"), QStringLiteral("m3u8"), QStringLiteral("pls")};
    return suffixes;
}

QString mediaFilter() {
    QStringList patterns;
    for (const QString &suffix : mediaSuffixes()) {
        patterns.append(QStringLiteral("*.") + suffix);
    }
    return QStringLiteral("Медиафайлы (%1);;Все файлы (*)").arg(patterns.join(QLatin1Char(' ')));
}

// Время в стиле VLC: --:-- для неизвестной длительности, часы только при необходимости
QString timeText(qint64 milliseconds) {
    if (milliseconds < 0) {
        return QStringLiteral("--:--");
    }

    const qint64 seconds = milliseconds / 1000;
    const QLatin1Char zero('0');
    if (seconds >= 3600) {
        return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, zero)
            .arg(seconds % 60, 2, 10, zero);
    }
    return QStringLiteral("%1:%2").arg(seconds / 60, 2, 10, zero).arg(seconds % 60, 2, 10, zero);
}

// Имена дорожек libVLC собраны без перевода, приводим их к русскому виду
QString trackName(const char *name) {
    QString text = QString::fromUtf8(name ? name : "");
    if (text == QLatin1String("Disable")) {
        return QStringLiteral("Отключить");
    }
    if (text.startsWith(QLatin1String("Track "))) {
        text.replace(0, 6, QStringLiteral("Дорожка "));
    }
    return text;
}

// Отображаемое имя элемента плейлиста
QString displayName(const QString &source, bool location) {
    if (!location) {
        return QFileInfo(source).fileName();
    }

    const QUrl url(source);
    if (url.isLocalFile()) {
        return QFileInfo(url.toLocalFile()).fileName();
    }
    const QString name = url.fileName();
    return name.isEmpty() ? source : QUrl::fromPercentEncoding(name.toUtf8());
}

// Файлы плейлистов при обходе папки пропускаются, их треки и так лежат рядом
bool isPlaylistSuffix(const QString &suffix) {
    return suffix == QLatin1String("m3u") || suffix == QLatin1String("m3u8") || suffix == QLatin1String("pls");
}

bool looksLikeLocation(const QString &text) {
    const int scheme = text.indexOf(QLatin1String("://"));
    return scheme > 0 && scheme < 12;
}

// Рисованные значки панели управления, без зависимости от темы значков
enum class Glyph {
    Play,
    Pause,
    Stop,
    Previous,
    Next,
    Fullscreen,
    Settings,
    Playlist,
    Loop,
    LoopOne,
    Shuffle,
    Speaker,
    SpeakerMuted,
};

QIcon glyphIcon(Glyph glyph, const QColor &color) {
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    const QPen line(color, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);

    auto triangle = [&painter](QPointF a, QPointF b, QPointF c) {
        const QPointF points[3] = {a, b, c};
        painter.drawPolygon(points, 3);
    };

    switch (glyph) {
    case Glyph::Play:
        triangle({14, 9}, {39, 24}, {14, 39});
        break;
    case Glyph::Pause:
        painter.drawRoundedRect(QRectF(12, 10, 9, 28), 2, 2);
        painter.drawRoundedRect(QRectF(27, 10, 9, 28), 2, 2);
        break;
    case Glyph::Stop:
        painter.drawRoundedRect(QRectF(12, 12, 24, 24), 2, 2);
        break;
    case Glyph::Previous:
        painter.drawRect(QRectF(8, 12, 5, 24));
        triangle({26, 12}, {14, 24}, {26, 36});
        triangle({39, 12}, {27, 24}, {39, 36});
        break;
    case Glyph::Next:
        painter.drawRect(QRectF(35, 12, 5, 24));
        triangle({22, 12}, {34, 24}, {22, 36});
        triangle({9, 12}, {21, 24}, {9, 36});
        break;
    case Glyph::Fullscreen:
        painter.setPen(line);
        painter.setBrush(Qt::NoBrush);
        painter.drawPolyline(QPolygonF({{9, 18}, {9, 9}, {18, 9}}));
        painter.drawPolyline(QPolygonF({{30, 9}, {39, 9}, {39, 18}}));
        painter.drawPolyline(QPolygonF({{39, 30}, {39, 39}, {30, 39}}));
        painter.drawPolyline(QPolygonF({{18, 39}, {9, 39}, {9, 30}}));
        break;
    case Glyph::Settings:
        painter.setPen(line);
        for (int row = 0; row < 3; ++row) {
            const qreal y = 13 + row * 11;
            painter.drawLine(QPointF(8, y), QPointF(40, y));
        }
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(17, 13), 5, 5);
        painter.drawEllipse(QPointF(31, 24), 5, 5);
        painter.drawEllipse(QPointF(21, 35), 5, 5);
        break;
    case Glyph::Playlist:
        painter.setPen(line);
        for (int row = 0; row < 3; ++row) {
            const qreal y = 13 + row * 11;
            painter.drawLine(QPointF(19, y), QPointF(40, y));
        }
        painter.setPen(Qt::NoPen);
        for (int row = 0; row < 3; ++row) {
            painter.drawEllipse(QPointF(10, 13 + row * 11), 3, 3);
        }
        break;
    case Glyph::Loop:
    case Glyph::LoopOne: {
        painter.setPen(line);
        painter.setBrush(Qt::NoBrush);
        QPainterPath path;
        path.moveTo(30, 13);
        path.lineTo(16, 13);
        path.arcTo(QRectF(7, 13, 18, 22), 90, 180);
        path.lineTo(32, 35);
        path.arcTo(QRectF(23, 13, 18, 22), 270, 90);
        painter.drawPath(path);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        triangle({28, 6}, {37, 13}, {28, 20});
        if (glyph == Glyph::LoopOne) {
            QFont font = painter.font();
            font.setPixelSize(15);
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(color);
            painter.drawText(QRectF(14, 15, 20, 18), Qt::AlignCenter, QStringLiteral("1"));
        }
        break;
    }
    case Glyph::Shuffle: {
        painter.setPen(line);
        painter.setBrush(Qt::NoBrush);
        QPainterPath first;
        first.moveTo(7, 14);
        first.cubicTo(20, 14, 22, 34, 34, 34);
        QPainterPath second;
        second.moveTo(7, 34);
        second.cubicTo(20, 34, 22, 14, 34, 14);
        painter.drawPath(first);
        painter.drawPath(second);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        triangle({33, 8}, {42, 14}, {33, 20});
        triangle({33, 28}, {42, 34}, {33, 40});
        break;
    }
    case Glyph::Speaker:
    case Glyph::SpeakerMuted:
        painter.drawPolygon(QPolygonF({{6, 18}, {14, 18}, {24, 9}, {24, 39}, {14, 30}, {6, 30}}));
        painter.setPen(line);
        painter.setBrush(Qt::NoBrush);
        if (glyph == Glyph::Speaker) {
            painter.drawArc(QRectF(20, 16, 12, 16), -50 * 16, 100 * 16);
            painter.drawArc(QRectF(20, 10, 20, 28), -50 * 16, 100 * 16);
        } else {
            painter.drawLine(QPointF(30, 18), QPointF(40, 30));
            painter.drawLine(QPointF(40, 18), QPointF(30, 30));
        }
        break;
    }
    return QIcon(pixmap);
}

// Треугольный регулятор громкости как в VLC, выше 100% закрашивается в красный
class VolumeTriangle final : public QWidget {
public:
    explicit VolumeTriangle(QWidget *parent) : QWidget(parent) {
        setFixedSize(112, 26);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setToolTip(QStringLiteral("Громкость"));
    }

    std::function<void(int)> changed;

    int value() const {
        return volume;
    }

    void setValue(int value) {
        value = qBound(0, value, kVolumeMax);
        if (value != volume) {
            volume = value;
            update();
        }
    }

    void setMuted(bool value) {
        muted = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF area(2, 3, width() - 4, height() - 6);
        const QPointF points[3] = {area.bottomLeft(), area.bottomRight(), area.topRight()};
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Mid));
        painter.drawPolygon(points, 3);

        painter.save();
        painter.setClipRect(QRectF(area.left(), area.top(), area.width() * volume / kVolumeMax, area.height()));
        QLinearGradient gradient(area.topLeft(), area.topRight());
        if (muted) {
            gradient.setColorAt(0, palette().color(QPalette::Dark));
            gradient.setColorAt(1, palette().color(QPalette::Dark));
        } else {
            gradient.setColorAt(0, QColor(0x2e, 0xb8, 0x3c));
            gradient.setColorAt(100.0 / kVolumeMax, QColor(0xe6, 0xc2, 0x1a));
            gradient.setColorAt(1, QColor(0xe0, 0x3a, 0x2a));
        }
        painter.setBrush(gradient);
        painter.drawPolygon(points, 3);
        painter.restore();

        QFont font = painter.font();
        font.setPixelSize(10);
        painter.setFont(font);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(area.adjusted(0, -3, 0, 0), Qt::AlignLeft | Qt::AlignTop,
                         QStringLiteral("%1%").arg(volume));
    }

    void mousePressEvent(QMouseEvent *event) override {
        pick(event->position().x());
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (event->buttons() & Qt::LeftButton) {
            pick(event->position().x());
        }
    }

    void wheelEvent(QWheelEvent *event) override {
        const int steps = event->angleDelta().y() / 120;
        if (steps != 0) {
            emitValue(volume + steps * kVolumeStep);
        }
        event->accept();
    }

private:
    int volume = 100;
    bool muted = false;

    void pick(qreal x) {
        const qreal width = qMax<qreal>(1, this->width() - 4);
        emitValue(static_cast<int>(std::lround((x - 2) / width * kVolumeMax)));
    }

    void emitValue(int value) {
        setValue(value);
        if (changed) {
            changed(volume);
        }
    }
};

// Полоса перемотки: щелчок переносит позицию сразу, перетаскивание перематывает при отпускании
class SeekSlider final : public QSlider {
public:
    explicit SeekSlider(QWidget *parent) : QSlider(Qt::Horizontal, parent) {
        setRange(0, kSeekRange);
        setFocusPolicy(Qt::NoFocus);
        setPageStep(0);
        connect(this, &QSlider::sliderReleased, this, [this]() {
            if (seekRequested) {
                seekRequested(value());
            }
        });
    }

    std::function<void(int)> seekRequested;

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && isEnabled()) {
            QStyleOptionSlider option;
            initStyleOption(&option);
            const QRect handle = style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, this);
            const QPoint point = event->position().toPoint();
            if (!handle.contains(point)) {
                const QRect groove =
                    style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderGroove, this);
                const int span = qMax(1, groove.width() - handle.width());
                const int offset = point.x() - groove.x() - handle.width() / 2;
                setValue(QStyle::sliderValueFromPosition(minimum(), maximum(), offset, span));
                if (seekRequested) {
                    seekRequested(value());
                }
            }
        }
        QSlider::mousePressEvent(event);
    }
};

// Поверхность видео: соотношение сторон, обрезка и логотип в простое
class VideoWidget final : public QWidget {
public:
    explicit VideoWidget(QWidget *parent) : QWidget(parent), logo(QString::fromLatin1(kLogoFile)) {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMouseTracking(true);
        setMinimumSize(320, 180);
        setFocusPolicy(Qt::NoFocus);
    }

    std::function<void()> doubleClicked;
    std::function<void()> mouseMoved;
    std::function<void()> resized;
    std::function<void(int)> wheelSteps;
    std::function<void(const QPoint &)> contextMenu;

    void setImage(const QImage &value) {
        image = value;
        update();
    }

    void clear() {
        image = QImage();
        update();
    }

    const QImage &frame() const {
        return image;
    }

    void setSourceAspect(double value) {
        sourceAspect = value;
        update();
    }

    double aspect() const {
        return sourceAspect;
    }

    void setForcedAspect(double value) {
        forcedAspect = value;
        update();
    }

    void setCrop(double value) {
        crop = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (image.isNull()) {
            if (!logo.isNull()) {
                const QPixmap scaled = logo.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                painter.drawPixmap((width() - scaled.width()) / 2, (height() - scaled.height()) / 2, scaled);
            }
            return;
        }

        QRectF source(0, 0, image.width(), image.height());
        const double natural = sourceAspect > 0 ? sourceAspect : source.width() / source.height();
        double aspect = natural;
        if (crop > 0) {
            if (crop < natural) {
                const double keep = source.width() * crop / natural;
                source = QRectF((source.width() - keep) / 2, 0, keep, source.height());
            } else {
                const double keep = source.height() * natural / crop;
                source = QRectF(0, (source.height() - keep) / 2, source.width(), keep);
            }
            aspect = crop;
        }
        if (forcedAspect > 0) {
            aspect = forcedAspect;
        }

        QRectF target(rect());
        if (target.width() / target.height() > aspect) {
            const double fit = target.height() * aspect;
            target = QRectF((target.width() - fit) / 2, 0, fit, target.height());
        } else {
            const double fit = target.width() / aspect;
            target = QRectF(0, (target.height() - fit) / 2, target.width(), fit);
        }
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, image, source);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && doubleClicked) {
            doubleClicked();
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (mouseMoved) {
            mouseMoved();
        }
        QWidget::mouseMoveEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override {
        const int steps = event->angleDelta().y() / 120;
        if (steps != 0 && wheelSteps) {
            wheelSteps(steps);
        }
        event->accept();
    }

    void contextMenuEvent(QContextMenuEvent *event) override {
        if (contextMenu) {
            contextMenu(event->globalPos());
        }
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        if (resized) {
            resized();
        }
    }

private:
    QImage image;
    QPixmap logo;
    double sourceAspect = 0;
    double forcedAspect = 0;
    double crop = 0;
};

// Плейлист: перестановка перетаскиванием и приём файлов из других программ
class PlaylistView final : public QTreeWidget {
public:
    explicit PlaylistView(QWidget *parent) : QTreeWidget(parent) {
        setColumnCount(2);
        setHeaderLabels({QStringLiteral("Название"), QStringLiteral("Длительность")});
        header()->setStretchLastSection(false);
        header()->setSectionResizeMode(0, QHeaderView::Stretch);
        header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        setRootIsDecorated(false);
        setUniformRowHeights(true);
        setAlternatingRowColors(true);
        setSelectionMode(QAbstractItemView::ExtendedSelection);
        setDragDropMode(QAbstractItemView::InternalMove);
        setDefaultDropAction(Qt::MoveAction);
        setContextMenuPolicy(Qt::CustomContextMenu);
    }

    std::function<void(const QList<QUrl> &)> externalDrop;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override {
        if (event->source() != this && event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            return;
        }
        QTreeWidget::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent *event) override {
        if (event->source() != this && event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            return;
        }
        QTreeWidget::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent *event) override {
        if (event->source() != this && event->mimeData()->hasUrls()) {
            if (externalDrop) {
                externalDrop(event->mimeData()->urls());
            }
            event->acceptProposedAction();
            return;
        }
        QTreeWidget::dropEvent(event);
    }
};

// Один выход в меню Аудиоустройство
struct AudioDevice {
    QString label;
    QString path;
    int hdaIndex = -1;
    bool active = false;
};

// Прочитать каталог выходов HDA, на прочих устройствах ioctl не поддерживается
bool readHdaOutputs(HdaOutputList &list) {
    const int fd = open(kSystemDevice, O_WRONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        return false;
    }

    std::memset(&list, 0, sizeof(list));
    const bool ok = ioctl(fd, kHdaOutputs, &list) == 0 && list.count > 0 && list.count <= kHdaMaxOutputs;
    close(fd);
    return ok;
}

bool selectHdaOutput(int index) {
    const int fd = open(kSystemDevice, O_WRONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        return false;
    }

    const bool ok = ioctl(fd, kHdaSelect, &index) == 0;
    const int saved = errno;
    close(fd);
    errno = saved;
    return ok;
}

// Название выхода по конфигурации разъёма из спецификации HDA
QString hdaOutputLabel(const HdaOutputInfo &output, int hdmiNumber) {
    if (output.flags & kHdaFlagHdmi) {
        return QStringLiteral("HDMI / DisplayPort %1").arg(hdmiNumber);
    }

    const unsigned device = (output.config >> 20) & 15;
    const unsigned location = (output.config >> 24) & 63;
    const unsigned gross = location >> 4;
    const unsigned place = location & 15;
    QString name;
    switch (device) {
    case 1:
        name = QStringLiteral("Динамики");
        break;
    case 2:
        name = QStringLiteral("Наушники");
        break;
    case 4:
        name = QStringLiteral("S/PDIF");
        break;
    default:
        name = QStringLiteral("Линейный выход");
        break;
    }

    QString where;
    if (gross == 1) {
        where = QStringLiteral("встроенные");
    } else if (place == 1) {
        where = QStringLiteral("задняя панель");
    } else if (place == 2) {
        where = QStringLiteral("передняя панель");
    } else if (place == 3) {
        where = QStringLiteral("слева");
    } else if (place == 4) {
        where = QStringLiteral("справа");
    }
    return where.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, where);
}

struct VideoFrame {
    QMutex mutex;
    std::vector<unsigned char> storage;
    unsigned char *data = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    unsigned pitch = 0;
    std::atomic<bool> pending{false};
};

// Владеть экземпляром libVLC, текущим проигрывателем и звуковым устройством
// События libVLC приходят из его потоков и передаются в поток окна очередью Qt
class PlaybackEngine {
public:
    struct Listener {
        QObject *receiver = nullptr;
        std::function<void(int, unsigned)> event;
        std::function<void()> frame;
    };

    explicit PlaybackEngine(Listener value) : listener(std::move(value)) {
        std::vector<QByteArray> arguments = {
            QByteArrayLiteral("--no-video-title-show"),
        };
        if (QFileInfo::exists(QString::fromLatin1(kFontFile))) {
            arguments.push_back(QByteArrayLiteral("--freetype-font=") + kFontFile);
            arguments.push_back(QByteArrayLiteral("--freetype-monofont=") + kFontFile);
        }
        std::vector<const char *> pointers;
        for (const QByteArray &argument : arguments) {
            pointers.push_back(argument.constData());
        }
        instance = libvlc_new(static_cast<int>(pointers.size()), pointers.data());
    }

    ~PlaybackEngine() {
        stop();
        if (instance) {
            libvlc_release(instance);
        }
        closeAudio();
    }

    PlaybackEngine(const PlaybackEngine &) = delete;
    PlaybackEngine &operator=(const PlaybackEngine &) = delete;

    bool ready() const {
        return instance != nullptr;
    }

    libvlc_media_player_t *player() const {
        return current;
    }

    unsigned generation() const {
        return serial;
    }

    bool play(const QString &source, bool location) {
        stop();
        if (!instance || source.isEmpty()) {
            return false;
        }

        const QByteArray encoded = location ? source.toUtf8() : QFile::encodeName(source);
        libvlc_media_t *media = location ? libvlc_media_new_location(instance, encoded.constData())
                                         : libvlc_media_new_path(instance, encoded.constData());
        if (!media) {
            return false;
        }
        current = libvlc_media_player_new_from_media(media);
        libvlc_media_release(media);
        if (!current) {
            return false;
        }

        ++serial;
        context = std::make_unique<EventContext>(EventContext{this, serial});
        libvlc_event_manager_t *events = libvlc_media_player_event_manager(current);
        const libvlc_event_type_t types[] = {
            libvlc_MediaPlayerPlaying,     libvlc_MediaPlayerPaused,          libvlc_MediaPlayerStopped,
            libvlc_MediaPlayerEndReached,  libvlc_MediaPlayerEncounteredError, libvlc_MediaPlayerLengthChanged,
            libvlc_MediaPlayerESAdded,     libvlc_MediaPlayerESDeleted,       libvlc_MediaPlayerVout,
        };
        for (libvlc_event_type_t type : types) {
            libvlc_event_attach(events, type, onEvent, context.get());
        }

        audioReported = false;
        openAudio();
        libvlc_audio_set_callbacks(current, playAudio, nullptr, nullptr, flushAudio, drainAudio, this);
        libvlc_audio_set_format(current, "S16N", 48000, 2);
        libvlc_video_set_callbacks(current, lockVideo, unlockVideo, displayVideo, this);
        libvlc_video_set_format_callbacks(current, setupVideo, cleanupVideo);
        return libvlc_media_player_play(current) == 0;
    }

    // Остановить воспроизведение и отпустить звуковое устройство для других программ
    // drain - сначала доиграть звук, уже переданный в кольцо устройства, не дольше 500 мс
    void release(bool drain) {
        stop();
        QMutexLocker locker(&audioMutex);
        if (audioDevice < 0) {
            return;
        }
        for (int waited = 0; drain && waited < 500; waited += 10) {
            int queued = 0;
            if (ioctl(audioDevice, SNDCTL_DSP_GETODELAY, &queued) < 0 || queued <= 0) {
                break;
            }
            usleep(10000);
        }
        close(audioDevice);
        audioDevice = -1;
    }

    void stop() {
        if (current) {
            libvlc_media_player_stop(current);
            libvlc_media_player_release(current);
            current = nullptr;
        }
        context.reset();

        QMutexLocker locker(&frame.mutex);
        frame.storage.clear();
        frame.data = nullptr;
        frame.width = 0;
        frame.height = 0;
        frame.pending = false;
    }

    // Скопировать последний кадр в изображение, переиспользуя его память при том же размере
    bool takeFrame(QImage &image) {
        QMutexLocker locker(&frame.mutex);
        frame.pending = false;
        if (!frame.data || frame.width == 0 || frame.height == 0) {
            return false;
        }

        const int width = static_cast<int>(frame.width);
        const int height = static_cast<int>(frame.height);
        if (image.width() != width || image.height() != height || image.format() != QImage::Format_RGB32) {
            image = QImage(width, height, QImage::Format_RGB32);
        }
        if (image.isNull()) {
            return false;
        }

        const size_t row = static_cast<size_t>(width) * 4;
        for (int y = 0; y < height; ++y) {
            std::memcpy(image.scanLine(y), frame.data + static_cast<size_t>(y) * frame.pitch, row);
        }
        return true;
    }

    QString output() const {
        return outputPath;
    }

    bool setOutput(const QString &path) {
        closeAudio();
        outputPath = path;
        return openAudio();
    }

    bool audioOpen() {
        QMutexLocker locker(&audioMutex);
        return audioDevice >= 0;
    }

    int volume() const {
        return gain.load();
    }

    void setVolume(int value) {
        gain.store(qBound(0, value, kVolumeMax));
    }

    bool muted() const {
        return silent.load();
    }

    void setMuted(bool value) {
        silent.store(value);
    }

    int audioError() const {
        return lastAudioError.load();
    }

private:
    struct EventContext {
        PlaybackEngine *engine;
        unsigned generation;
    };

    Listener listener;
    libvlc_instance_t *instance = nullptr;
    libvlc_media_player_t *current = nullptr;
    std::unique_ptr<EventContext> context;
    unsigned serial = 0;
    VideoFrame frame;
    QString outputPath = QString::fromLatin1(kSystemDevice);
    QMutex audioMutex;
    int audioDevice = -1;
    std::atomic<int> gain{100};
    std::atomic<bool> silent{false};
    std::atomic<int> lastAudioError{0};
    std::atomic<bool> audioReported{false};

    void post(int type, unsigned generation) {
        if (!listener.receiver || !listener.event) {
            return;
        }
        auto handler = listener.event;
        QMetaObject::invokeMethod(listener.receiver, [handler, type, generation]() {
            handler(type, generation);
        }, Qt::QueuedConnection);
    }

    void reportAudio(int error) {
        lastAudioError = error;
        if (!audioReported.exchange(true)) {
            post(kAudioFailedEvent, serial);
        }
    }

    static void onEvent(const libvlc_event_t *event, void *data) {
        auto *context = static_cast<EventContext *>(data);
        if (event && context) {
            context->engine->post(event->type, context->generation);
        }
    }

    bool openAudio() {
        QMutexLocker locker(&audioMutex);
        if (audioDevice >= 0) {
            return true;
        }

        audioDevice = open(QFile::encodeName(outputPath).constData(), O_WRONLY | O_CLOEXEC | O_NONBLOCK);
        if (audioDevice < 0) {
            lastAudioError = errno;
            return false;
        }
        int format = AFMT_S16_LE;
        int channels = 2;
        int rate = 48000;
        if (ioctl(audioDevice, SNDCTL_DSP_SETFMT, &format) < 0 || ioctl(audioDevice, SNDCTL_DSP_CHANNELS, &channels) < 0 ||
            ioctl(audioDevice, SNDCTL_DSP_SPEED, &rate) < 0 || format != AFMT_S16_LE || channels != 2 || rate != 48000) {
            lastAudioError = errno ? errno : ENOTSUP;
            close(audioDevice);
            audioDevice = -1;
            return false;
        }
        lastAudioError = 0;
        return true;
    }

    void closeAudio() {
        QMutexLocker locker(&audioMutex);
        if (audioDevice >= 0) {
            close(audioDevice);
            audioDevice = -1;
        }
    }

    // RV32 с маской 0xff0000/0xff00/0xff совпадает с QImage::Format_RGB32
    // Шаг строки и число строк выровнены под SIMD-преобразователи VLC
    static unsigned setupVideo(void **opaque, char *chroma, unsigned *width, unsigned *height, unsigned *pitches,
                               unsigned *lines) {
        auto *engine = opaque ? static_cast<PlaybackEngine *>(*opaque) : nullptr;
        if (!engine || !chroma || !width || !height || !pitches || !lines || *width == 0 || *height == 0 ||
            *width > 16384 || *height > 16384) {
            return 0;
        }

        std::memcpy(chroma, "RV32", 4);
        const unsigned pitch = (*width * 4 + 31) & ~31U;
        const unsigned rows = (*height + 15) & ~15U;
        VideoFrame &frame = engine->frame;
        QMutexLocker locker(&frame.mutex);
        frame.storage.assign(static_cast<size_t>(pitch) * rows + 64, 0);
        const uintptr_t address = reinterpret_cast<uintptr_t>(frame.storage.data());
        frame.data = reinterpret_cast<unsigned char *>((address + 63) & ~uintptr_t(63));
        frame.width = *width;
        frame.height = *height;
        frame.pitch = pitch;
        pitches[0] = pitch;
        lines[0] = rows;
        return 1;
    }

    static void cleanupVideo(void *opaque) {
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (engine) {
            QMutexLocker locker(&engine->frame.mutex);
            engine->frame.storage.clear();
            engine->frame.data = nullptr;
            engine->frame.width = 0;
            engine->frame.height = 0;
        }
    }

    static void *lockVideo(void *opaque, void **planes) {
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (!engine || !planes) {
            return nullptr;
        }
        engine->frame.mutex.lock();
        planes[0] = engine->frame.data;
        return engine;
    }

    static void unlockVideo(void *opaque, void *picture, void *const *planes) {
        Q_UNUSED(picture);
        Q_UNUSED(planes);
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (engine) {
            engine->frame.mutex.unlock();
        }
    }

    // Новый кадр сообщается окну один раз, пока окно не забрало предыдущий
    static void displayVideo(void *opaque, void *picture) {
        Q_UNUSED(picture);
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (!engine || engine->frame.pending.exchange(true) || !engine->listener.receiver) {
            return;
        }
        auto handler = engine->listener.frame;
        if (handler) {
            QMetaObject::invokeMethod(engine->listener.receiver, [handler]() {
                handler();
            }, Qt::QueuedConnection);
        }
    }

    // Дописать буфер в кольцо устройства, при заполненном кольце ждать места до 2 с
    // Если устройство сообщает о готовности, но место ещё не освободилось, пауза 1 мс не даёт крутиться
    static bool writeAll(PlaybackEngine *engine, const int16_t *chunk, size_t bytes) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        size_t written = 0;
        bool signalled = false;
        while (written < bytes) {
            const ssize_t result = write(engine->audioDevice, reinterpret_cast<const char *>(chunk) + written,
                                         bytes - written);
            if (result > 0) {
                written += static_cast<size_t>(result);
                signalled = false;
                continue;
            }
            if (result < 0 && errno == EINTR) {
                continue;
            }
            const bool full = result < 0 && (errno == EAGAIN || errno == EWOULDBLOCK);
            if (!full || std::chrono::steady_clock::now() >= deadline) {
                engine->reportAudio(full || result == 0 ? EIO : errno);
                return false;
            }
            if (signalled) {
                usleep(1000);
            }

            struct pollfd ready = {engine->audioDevice, POLLOUT, 0};
            const int status = poll(&ready, 1, 20);
            if (status < 0 && errno != EINTR) {
                engine->reportAudio(errno);
                return false;
            }
            if (status > 0 && (ready.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                engine->reportAudio(EIO);
                return false;
            }
            signalled = status > 0;
        }
        return true;
    }

    static void playAudio(void *opaque, const void *samples, unsigned count, int64_t) {
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (!engine || !samples) {
            return;
        }
        QMutexLocker locker(&engine->audioMutex);
        if (engine->audioDevice < 0) {
            engine->reportAudio(engine->lastAudioError.load() ? engine->lastAudioError.load() : ENODEV);
            return;
        }

        const auto *source = static_cast<const int16_t *>(samples);
        const int level = engine->silent.load() ? 0 : engine->gain.load();
        int16_t chunk[2048];
        while (count) {
            const unsigned items = qMin(count, 1024U);
            for (unsigned index = 0; index < items * 2; ++index) {
                const int value = source[index] * level / 100;
                chunk[index] = static_cast<int16_t>(qBound(-32768, value, 32767));
            }

            if (!writeAll(engine, chunk, static_cast<size_t>(items) * 4)) {
                return;
            }
            source += items * 2;
            count -= items;
        }
    }

    static void flushAudio(void *opaque, int64_t) {
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (engine) {
            QMutexLocker locker(&engine->audioMutex);
            if (engine->audioDevice >= 0) {
                ioctl(engine->audioDevice, SNDCTL_DSP_RESET, 0);
            }
        }
    }

    static void drainAudio(void *opaque) {
        auto *engine = static_cast<PlaybackEngine *>(opaque);
        if (engine) {
            QMutexLocker locker(&engine->audioMutex);
            if (engine->audioDevice >= 0) {
                ioctl(engine->audioDevice, SNDCTL_DSP_SYNC, 0);
            }
        }
    }
};

// Состояние эквалайзера и настройки изображения, переживают смену медиа
struct EqualizerState {
    bool enabled = false;
    int preset = -1;
    float preamp = 0;
    std::vector<float> bands;
};

struct AdjustState {
    bool enabled = false;
    float contrast = 1;
    float brightness = 1;
    float hue = 0;
    float saturation = 1;
    float gamma = 1;
};

struct RatioChoice {
    const char *label;
    double value;
};

const RatioChoice kRatios[] = {
    {"По умолчанию", 0},     {"16:9", 16.0 / 9},      {"4:3", 4.0 / 3},       {"1:1", 1.0},
    {"16:10", 16.0 / 10},    {"2.21:1", 2.21},        {"2.35:1", 2.35},       {"2.39:1", 2.39},
    {"5:4", 5.0 / 4},
};

struct DeinterlaceChoice {
    const char *label;
    const char *mode;
};

const DeinterlaceChoice kDeinterlace[] = {
    {"Выключено", nullptr}, {"Blend", "blend"}, {"Bob", "bob"},   {"Linear", "linear"},
    {"X", "x"},             {"Yadif", "yadif"}, {"Yadif (2x)", "yadif2x"},
};

const float kRates[] = {0.25F, 0.5F, 0.67F, 0.8F, 0.9F, 1.0F, 1.1F, 1.25F, 1.5F, 2.0F, 3.0F, 4.0F};

class PlayerWindow final : public QMainWindow {
public:
    explicit PlayerWindow(const QStringList &sources)
        : engine(PlaybackEngine::Listener{this, [this](int type, unsigned generation) { engineEvent(type, generation); },
                                          [this]() { presentFrame(); }}),
          settings(QStringLiteral("SynapseOS"), QStringLiteral("vlc")) {
        setWindowTitle(appTitle());
        setWindowIcon(QIcon(QString::fromLatin1(kIconFile)));
        setAcceptDrops(true);
        setMinimumSize(480, 320);

        loadSettings();
        buildCentral();
        buildPlaylist();
        buildMenus();
        buildStatus();
        restoreLayout();

        uiTimer = new QTimer(this);
        uiTimer->setInterval(250);
        connect(uiTimer, &QTimer::timeout, this, &PlayerWindow::refresh);
        uiTimer->start();

        hideTimer = new QTimer(this);
        hideTimer->setSingleShot(true);
        hideTimer->setInterval(kHideDelay);
        connect(hideTimer, &QTimer::timeout, this, &PlayerWindow::hideOverlay);
        qApp->installEventFilter(this);

        if (!engine.ready()) {
            QMessageBox::critical(this, appTitle(), QStringLiteral("Не удалось запустить libVLC, модули не найдены"));
        }

        int first = -1;
        for (const QString &source : sources) {
            const int row = appendSource(source, looksLikeLocation(source));
            if (first < 0) {
                first = row;
            }
        }
        if (first >= 0) {
            playRow(first);
        }
        refresh();
    }

    ~PlayerWindow() override {
        qApp->removeEventFilter(this);
    }

protected:
    void closeEvent(QCloseEvent *event) override {
        saveSettings();
        engine.stop();
        QMainWindow::closeEvent(event);
    }

    void dragEnterEvent(QDragEnterEvent *event) override {
        if (event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
        }
    }

    void dropEvent(QDropEvent *event) override {
        addUrls(event->mimeData()->urls(), true);
        event->acceptProposedAction();
    }

    // Движение мыши в полноэкранном режиме показывает панель, щелчок по времени меняет его вид
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::MouseMove && isFullScreen()) {
            showOverlay();
        }
        if (watched == totalLabel && event->type() == QEvent::MouseButtonRelease) {
            showRemaining = !showRemaining;
            refresh();
            return true;
        }
        return QMainWindow::eventFilter(watched, event);
    }

private:
    PlaybackEngine engine;
    QSettings settings;

    VideoWidget *video = nullptr;
    QWidget *centralBox = nullptr;
    QVBoxLayout *centralLayout = nullptr;
    QWidget *controls = nullptr;
    SeekSlider *seek = nullptr;
    QLabel *elapsedLabel = nullptr;
    QLabel *totalLabel = nullptr;
    QToolButton *playButton = nullptr;
    QToolButton *loopButton = nullptr;
    QToolButton *shuffleButton = nullptr;
    QToolButton *muteButton = nullptr;
    QToolButton *playlistButton = nullptr;
    VolumeTriangle *volumeControl = nullptr;
    QLabel *speedLabel = nullptr;
    QLabel *timeStatus = nullptr;

    QDockWidget *playlistDock = nullptr;
    PlaylistView *playlist = nullptr;
    QLineEdit *filter = nullptr;
    QTreeWidgetItem *current = nullptr;
    QSet<QTreeWidgetItem *> playedRandom;

    QMenu *recentMenu = nullptr;
    QMenu *speedMenu = nullptr;
    QMenu *chapterMenu = nullptr;
    QMenu *audioTrackMenu = nullptr;
    QMenu *audioDeviceMenu = nullptr;
    QMenu *stereoMenu = nullptr;
    QMenu *videoTrackMenu = nullptr;
    QMenu *aspectMenu = nullptr;
    QMenu *cropMenu = nullptr;
    QMenu *deinterlaceMenu = nullptr;
    QMenu *subtitleTrackMenu = nullptr;
    QMenu *contextMenuPopup = nullptr;
    QAction *minimalAction = nullptr;
    QAction *statusAction = nullptr;
    QAction *fullscreenAction = nullptr;

    QTimer *uiTimer = nullptr;
    QTimer *hideTimer = nullptr;
    QPointer<QDialog> effectsDialog;
    QPointer<QDialog> infoDialog;

    QImage frames[2];
    int shownFrame = 0;
    bool showRemaining = false;
    bool showingPause = false;
    bool minimal = false;
    bool dockBeforeFullscreen = true;
    bool overlay = false;
    int loopMode = 0;
    bool shuffle = false;
    int failures = 0;
    float rate = 1.0F;
    int stereoMode = libvlc_AudioChannel_Stereo;
    int aspectIndex = 0;
    int cropIndex = 0;
    int deinterlaceIndex = 0;
    QString lastDirectory;
    QStringList recent;
    EqualizerState equalizer;
    AdjustState adjust;

    // Окно и элементы управления

    void loadSettings() {
        engine.setVolume(settings.value(QStringLiteral("volume"), 100).toInt());
        engine.setMuted(settings.value(QStringLiteral("muted"), false).toBool());
        loopMode = qBound(0, settings.value(QStringLiteral("loop"), 0).toInt(), 2);
        shuffle = settings.value(QStringLiteral("random"), false).toBool();
        lastDirectory = settings.value(QStringLiteral("directory"), QDir::homePath()).toString();
        recent = settings.value(QStringLiteral("recent")).toStringList();
        minimal = settings.value(QStringLiteral("minimal"), false).toBool();

        const unsigned bands = libvlc_audio_equalizer_get_band_count();
        equalizer.bands.assign(bands, 0.0F);
        equalizer.enabled = settings.value(QStringLiteral("eq/enabled"), false).toBool();
        equalizer.preset = settings.value(QStringLiteral("eq/preset"), -1).toInt();
        equalizer.preamp = settings.value(QStringLiteral("eq/preamp"), 0.0).toFloat();
        const QStringList values = settings.value(QStringLiteral("eq/bands")).toStringList();
        for (unsigned band = 0; band < bands && band < static_cast<unsigned>(values.size()); ++band) {
            equalizer.bands[band] = values.at(static_cast<int>(band)).toFloat();
        }

        adjust.enabled = settings.value(QStringLiteral("adjust/enabled"), false).toBool();
        adjust.contrast = settings.value(QStringLiteral("adjust/contrast"), 1.0).toFloat();
        adjust.brightness = settings.value(QStringLiteral("adjust/brightness"), 1.0).toFloat();
        adjust.hue = settings.value(QStringLiteral("adjust/hue"), 0.0).toFloat();
        adjust.saturation = settings.value(QStringLiteral("adjust/saturation"), 1.0).toFloat();
        adjust.gamma = settings.value(QStringLiteral("adjust/gamma"), 1.0).toFloat();
    }

    void saveSettings() {
        settings.setValue(QStringLiteral("volume"), engine.volume());
        settings.setValue(QStringLiteral("muted"), engine.muted());
        settings.setValue(QStringLiteral("loop"), loopMode);
        settings.setValue(QStringLiteral("random"), shuffle);
        settings.setValue(QStringLiteral("directory"), lastDirectory);
        settings.setValue(QStringLiteral("recent"), recent);
        settings.setValue(QStringLiteral("minimal"), minimal);
        if (!isFullScreen()) {
            settings.setValue(QStringLiteral("geometry"), saveGeometry());
            settings.setValue(QStringLiteral("playlist"), playlistDock->isVisible());
        }

        settings.setValue(QStringLiteral("eq/enabled"), equalizer.enabled);
        settings.setValue(QStringLiteral("eq/preset"), equalizer.preset);
        settings.setValue(QStringLiteral("eq/preamp"), equalizer.preamp);
        QStringList values;
        for (float band : equalizer.bands) {
            values.append(QString::number(static_cast<double>(band)));
        }
        settings.setValue(QStringLiteral("eq/bands"), values);

        settings.setValue(QStringLiteral("adjust/enabled"), adjust.enabled);
        settings.setValue(QStringLiteral("adjust/contrast"), adjust.contrast);
        settings.setValue(QStringLiteral("adjust/brightness"), adjust.brightness);
        settings.setValue(QStringLiteral("adjust/hue"), adjust.hue);
        settings.setValue(QStringLiteral("adjust/saturation"), adjust.saturation);
        settings.setValue(QStringLiteral("adjust/gamma"), adjust.gamma);
    }

    void restoreLayout() {
        if (!restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray())) {
            resize(960, 620);
        }
        playlistDock->setVisible(settings.value(QStringLiteral("playlist"), false).toBool());
        applyMinimal();
    }

    QToolButton *makeButton(Glyph glyph, const QString &tip, std::function<void()> handler) {
        auto *button = new QToolButton(controls);
        button->setIcon(glyphIcon(glyph, palette().color(QPalette::ButtonText)));
        button->setIconSize(QSize(18, 18));
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        connect(button, &QToolButton::clicked, this, std::move(handler));
        return button;
    }

    QFrame *makeSeparator() {
        auto *line = new QFrame(controls);
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Sunken);
        return line;
    }

    void buildCentral() {
        centralBox = new QWidget(this);
        centralLayout = new QVBoxLayout(centralBox);
        centralLayout->setContentsMargins(0, 0, 0, 0);
        centralLayout->setSpacing(0);

        video = new VideoWidget(centralBox);
        video->doubleClicked = [this]() { toggleFullscreen(); };
        video->wheelSteps = [this](int steps) { changeVolume(steps * kVolumeStep); };
        video->contextMenu = [this](const QPoint &point) { contextMenuPopup->popup(point); };
        video->resized = [this]() { placeOverlay(); };
        centralLayout->addWidget(video, 1);

        controls = new QWidget(centralBox);
        controls->setAutoFillBackground(true);
        auto *panel = new QVBoxLayout(controls);
        panel->setContentsMargins(6, 2, 6, 4);
        panel->setSpacing(0);

        auto *seekRow = new QHBoxLayout();
        elapsedLabel = new QLabel(QStringLiteral("--:--"), controls);
        totalLabel = new QLabel(QStringLiteral("--:--"), controls);
        totalLabel->setToolTip(QStringLiteral("Щелчок переключает общее и оставшееся время"));
        totalLabel->setCursor(Qt::PointingHandCursor);
        totalLabel->installEventFilter(this);
        seek = new SeekSlider(controls);
        seek->seekRequested = [this](int value) { seekTo(value); };
        connect(seek, &QSlider::sliderMoved, this, [this](int value) {
            if (engine.player()) {
                const qint64 length = libvlc_media_player_get_length(engine.player());
                if (length > 0) {
                    elapsedLabel->setText(timeText(length * value / kSeekRange));
                }
            }
        });
        seekRow->addWidget(elapsedLabel);
        seekRow->addWidget(seek, 1);
        seekRow->addWidget(totalLabel);
        panel->addLayout(seekRow);

        auto *buttons = new QHBoxLayout();
        buttons->setSpacing(1);
        playButton = makeButton(Glyph::Play, QStringLiteral("Воспроизведение / пауза (Пробел)"),
                                [this]() { togglePlayback(); });
        playButton->setIconSize(QSize(24, 24));
        buttons->addWidget(playButton);
        buttons->addSpacing(6);
        buttons->addWidget(makeButton(Glyph::Previous, QStringLiteral("Предыдущий (P)"), [this]() { previous(); }));
        buttons->addWidget(makeButton(Glyph::Stop, QStringLiteral("Стоп (S)"), [this]() { stopPlayback(); }));
        buttons->addWidget(makeButton(Glyph::Next, QStringLiteral("Следующий (N)"), [this]() { advance(false); }));
        buttons->addWidget(makeSeparator());
        buttons->addWidget(makeButton(Glyph::Fullscreen, QStringLiteral("Полный экран (F)"),
                                      [this]() { toggleFullscreen(); }));
        buttons->addWidget(makeButton(Glyph::Settings, QStringLiteral("Эффекты и фильтры (Ctrl+E)"),
                                      [this]() { showEffects(); }));
        buttons->addWidget(makeSeparator());
        playlistButton = makeButton(Glyph::Playlist, QStringLiteral("Плейлист (Ctrl+L)"), [this]() {
            playlistDock->setVisible(!playlistDock->isVisible());
        });
        buttons->addWidget(playlistButton);
        loopButton = makeButton(Glyph::Loop, QString(), [this]() { cycleLoop(); });
        loopButton->setCheckable(true);
        buttons->addWidget(loopButton);
        shuffleButton = makeButton(Glyph::Shuffle, QStringLiteral("Случайный порядок (R)"), [this]() {
            setShuffle(!shuffle);
        });
        shuffleButton->setCheckable(true);
        buttons->addWidget(shuffleButton);
        buttons->addStretch(1);
        muteButton = makeButton(Glyph::Speaker, QStringLiteral("Выключить звук (M)"), [this]() { toggleMute(); });
        buttons->addWidget(muteButton);
        volumeControl = new VolumeTriangle(controls);
        volumeControl->changed = [this](int value) { setVolume(value); };
        buttons->addWidget(volumeControl);
        panel->addLayout(buttons);

        centralLayout->addWidget(controls);
        setCentralWidget(centralBox);
        updateModeButtons();
        updateVolumeWidgets();
    }

    void buildPlaylist() {
        playlistDock = new QDockWidget(QStringLiteral("Плейлист"), this);
        playlistDock->setObjectName(QStringLiteral("playlist"));
        auto *content = new QWidget(playlistDock);
        auto *layout = new QVBoxLayout(content);
        layout->setContentsMargins(4, 4, 4, 4);
        filter = new QLineEdit(content);
        filter->setPlaceholderText(QStringLiteral("Поиск в плейлисте"));
        filter->setClearButtonEnabled(true);
        layout->addWidget(filter);
        playlist = new PlaylistView(content);
        playlist->externalDrop = [this](const QList<QUrl> &urls) { addUrls(urls, false); };
        layout->addWidget(playlist, 1);
        playlistDock->setWidget(content);
        addDockWidget(Qt::RightDockWidgetArea, playlistDock);

        connect(playlist, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
            playRow(playlist->indexOfTopLevelItem(item));
        });
        connect(playlist, &QWidget::customContextMenuRequested, this, [this](const QPoint &point) {
            QMenu menu(this);
            QTreeWidgetItem *item = playlist->itemAt(point);
            if (item) {
                menu.addAction(QStringLiteral("Воспроизвести"), this, [this, item]() {
                    playRow(playlist->indexOfTopLevelItem(item));
                });
                menu.addAction(QStringLiteral("Удалить"), this, [this]() { removeSelected(); });
                menu.addSeparator();
            }
            menu.addAction(QStringLiteral("Добавить файлы…"), this, [this]() { openFiles(false); });
            menu.addAction(QStringLiteral("Добавить папку…"), this, [this]() { openFolder(); });
            menu.addSeparator();
            menu.addAction(QStringLiteral("Сохранить плейлист…"), this, [this]() { savePlaylist(); });
            menu.addAction(QStringLiteral("Очистить плейлист"), this, [this]() { clearPlaylist(); });
            menu.exec(playlist->viewport()->mapToGlobal(point));
        });
        connect(filter, &QLineEdit::textChanged, this, [this](const QString &text) {
            for (int row = 0; row < playlist->topLevelItemCount(); ++row) {
                QTreeWidgetItem *item = playlist->topLevelItem(row);
                item->setHidden(!text.isEmpty() && !item->text(0).contains(text, Qt::CaseInsensitive));
            }
        });
        auto *remove = new QAction(playlist);
        remove->setShortcut(QKeySequence::Delete);
        remove->setShortcutContext(Qt::WidgetShortcut);
        connect(remove, &QAction::triggered, this, [this]() { removeSelected(); });
        playlist->addAction(remove);
    }

    QAction *addCommand(QMenu *menu, const QString &text, const QKeySequence &key, std::function<void()> handler) {
        QAction *action = menu->addAction(text);
        if (!key.isEmpty()) {
            action->setShortcut(key);
            // Сочетания работают и при скрытом меню в полноэкранном режиме
            addAction(action);
        }
        connect(action, &QAction::triggered, this, std::move(handler));
        return action;
    }

    // Невидимые сочетания клавиш VLC, которых нет в меню
    void addHotkey(const QKeySequence &key, std::function<void()> handler) {
        auto *action = new QAction(this);
        action->setShortcut(key);
        connect(action, &QAction::triggered, this, std::move(handler));
        addAction(action);
    }

    void buildMenus() {
        QMenu *media = menuBar()->addMenu(QStringLiteral("&Медиа"));
        addCommand(media, QStringLiteral("Открыть &файл…"), QKeySequence(QStringLiteral("Ctrl+O")),
                   [this]() { openFiles(true); });
        addCommand(media, QStringLiteral("Открыть &несколько файлов…"), QKeySequence(QStringLiteral("Ctrl+Shift+O")),
                   [this]() { openFiles(false); });
        addCommand(media, QStringLiteral("Открыть &папку…"), QKeySequence(QStringLiteral("Ctrl+F")),
                   [this]() { openFolder(); });
        addCommand(media, QStringLiteral("Открыть &URL…"), QKeySequence(QStringLiteral("Ctrl+N")),
                   [this]() { openLocation(); });
        recentMenu = media->addMenu(QStringLiteral("Последние файлы"));
        connect(recentMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillRecent);
        media->addSeparator();
        addCommand(media, QStringLiteral("Сохранить плейлист в файл…"), QKeySequence(QStringLiteral("Ctrl+Y")),
                   [this]() { savePlaylist(); });
        media->addSeparator();
        addCommand(media, QStringLiteral("&Выход"), QKeySequence(QStringLiteral("Ctrl+Q")), [this]() { close(); });

        QMenu *playback = menuBar()->addMenu(QStringLiteral("&Воспроизведение"));
        speedMenu = playback->addMenu(QStringLiteral("&Скорость"));
        addCommand(speedMenu, QStringLiteral("&Быстрее"), QKeySequence(QStringLiteral("]")), [this]() { stepRate(1); });
        addCommand(speedMenu, QStringLiteral("Чуть быстрее"), QKeySequence(), [this]() { setRate(rate + 0.1F); });
        addCommand(speedMenu, QStringLiteral("&Обычная скорость"), QKeySequence(QStringLiteral("=")),
                   [this]() { setRate(1.0F); });
        addCommand(speedMenu, QStringLiteral("Чуть медленнее"), QKeySequence(), [this]() { setRate(rate - 0.1F); });
        addCommand(speedMenu, QStringLiteral("&Медленнее"), QKeySequence(QStringLiteral("[")),
                   [this]() { stepRate(-1); });
        playback->addSeparator();
        addCommand(playback, QStringLiteral("Переход &вперёд"), QKeySequence(QStringLiteral("Right")),
                   [this]() { seekRelative(10000); });
        addCommand(playback, QStringLiteral("Переход &назад"), QKeySequence(QStringLiteral("Left")),
                   [this]() { seekRelative(-10000); });
        addCommand(playback, QStringLiteral("Перейти к &времени…"), QKeySequence(QStringLiteral("Ctrl+T")),
                   [this]() { jumpToTime(); });
        addCommand(playback, QStringLiteral("Следующий &кадр"), QKeySequence(QStringLiteral("E")), [this]() {
            if (engine.player()) {
                libvlc_media_player_next_frame(engine.player());
            }
        });
        chapterMenu = playback->addMenu(QStringLiteral("&Главы"));
        connect(chapterMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillChapters);
        playback->addSeparator();
        addCommand(playback, QStringLiteral("&Воспроизвести / пауза"), QKeySequence(Qt::Key_Space),
                   [this]() { togglePlayback(); });
        addCommand(playback, QStringLiteral("&Стоп"), QKeySequence(QStringLiteral("S")), [this]() { stopPlayback(); });
        addCommand(playback, QStringLiteral("&Предыдущий"), QKeySequence(QStringLiteral("P")),
                   [this]() { previous(); });
        addCommand(playback, QStringLiteral("С&ледующий"), QKeySequence(QStringLiteral("N")),
                   [this]() { advance(false); });

        QMenu *audio = menuBar()->addMenu(QStringLiteral("&Аудио"));
        audioTrackMenu = audio->addMenu(QStringLiteral("Аудио&дорожка"));
        connect(audioTrackMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillAudioTracks);
        audioDeviceMenu = audio->addMenu(QStringLiteral("Аудио&устройство"));
        connect(audioDeviceMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillAudioDevices);
        stereoMenu = audio->addMenu(QStringLiteral("Режим &стерео"));
        connect(stereoMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillStereo);
        audio->addSeparator();
        addCommand(audio, QStringLiteral("&Увеличить громкость"), QKeySequence(QStringLiteral("Ctrl+Up")),
                   [this]() { changeVolume(kVolumeStep); });
        addCommand(audio, QStringLiteral("У&меньшить громкость"), QKeySequence(QStringLiteral("Ctrl+Down")),
                   [this]() { changeVolume(-kVolumeStep); });
        addCommand(audio, QStringLiteral("&Выключить звук"), QKeySequence(QStringLiteral("M")),
                   [this]() { toggleMute(); });

        QMenu *videoMenu = menuBar()->addMenu(QStringLiteral("В&идео"));
        videoTrackMenu = videoMenu->addMenu(QStringLiteral("Видео&дорожка"));
        connect(videoTrackMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillVideoTracks);
        videoMenu->addSeparator();
        fullscreenAction = addCommand(videoMenu, QStringLiteral("&Полный экран"), QKeySequence(QStringLiteral("F")),
                                      [this]() { toggleFullscreen(); });
        fullscreenAction->setCheckable(true);
        addCommand(videoMenu, QStringLiteral("Сделать &снимок"), QKeySequence(QStringLiteral("Shift+S")),
                   [this]() { snapshot(); });
        videoMenu->addSeparator();
        aspectMenu = videoMenu->addMenu(QStringLiteral("Соотношение с&торон"));
        connect(aspectMenu, &QMenu::aboutToShow, this, [this]() {
            fillRatioMenu(aspectMenu, aspectIndex, [this](int index) { setAspect(index); });
        });
        cropMenu = videoMenu->addMenu(QStringLiteral("&Обрезать"));
        connect(cropMenu, &QMenu::aboutToShow, this, [this]() {
            fillRatioMenu(cropMenu, cropIndex, [this](int index) { setCrop(index); });
        });
        deinterlaceMenu = videoMenu->addMenu(QStringLiteral("&Устранение чересстрочности"));
        connect(deinterlaceMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillDeinterlace);

        QMenu *subtitles = menuBar()->addMenu(QStringLiteral("&Субтитры"));
        addCommand(subtitles, QStringLiteral("Добавить &файл субтитров…"), QKeySequence(),
                   [this]() { addSubtitleFile(); });
        subtitleTrackMenu = subtitles->addMenu(QStringLiteral("&Дорожка субтитров"));
        connect(subtitleTrackMenu, &QMenu::aboutToShow, this, &PlayerWindow::fillSubtitleTracks);
        subtitles->addSeparator();
        addCommand(subtitles, QStringLiteral("Увеличить задержку"), QKeySequence(QStringLiteral("H")),
                   [this]() { shiftSubtitleDelay(50); });
        addCommand(subtitles, QStringLiteral("Уменьшить задержку"), QKeySequence(QStringLiteral("G")),
                   [this]() { shiftSubtitleDelay(-50); });

        QMenu *tools = menuBar()->addMenu(QStringLiteral("&Инструменты"));
        addCommand(tools, QStringLiteral("&Эффекты и фильтры"), QKeySequence(QStringLiteral("Ctrl+E")),
                   [this]() { showEffects(); });
        addCommand(tools, QStringLiteral("&Информация о медиа"), QKeySequence(QStringLiteral("Ctrl+I")),
                   [this]() { showMediaInfo(); });

        QMenu *view = menuBar()->addMenu(QStringLiteral("В&ид"));
        QAction *playlistAction = playlistDock->toggleViewAction();
        playlistAction->setText(QStringLiteral("&Плейлист"));
        playlistAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
        addAction(playlistAction);
        view->addAction(playlistAction);
        minimalAction = addCommand(view, QStringLiteral("&Минимальный интерфейс"), QKeySequence(QStringLiteral("Ctrl+H")),
                                   [this]() {
            minimal = !minimal;
            applyMinimal();
        });
        minimalAction->setCheckable(true);
        statusAction = addCommand(view, QStringLiteral("&Строка состояния"), QKeySequence(), [this]() {
            statusBar()->setVisible(statusAction->isChecked());
        });
        statusAction->setCheckable(true);
        statusAction->setChecked(true);
        view->addAction(fullscreenAction);

        QMenu *help = menuBar()->addMenu(QStringLiteral("&Помощь"));
        addCommand(help, QStringLiteral("&Горячие клавиши"), QKeySequence(QStringLiteral("F1")),
                   [this]() { showHotkeys(); });
        addCommand(help, QStringLiteral("&О программе"), QKeySequence(QStringLiteral("Shift+F1")),
                   [this]() { showAbout(); });

        addHotkey(QKeySequence(QStringLiteral("F11")), [this]() { toggleFullscreen(); });
        addHotkey(QKeySequence(Qt::Key_Escape), [this]() {
            if (isFullScreen()) {
                toggleFullscreen();
            }
        });
        addHotkey(QKeySequence(QStringLiteral("Shift+Right")), [this]() { seekRelative(3000); });
        addHotkey(QKeySequence(QStringLiteral("Shift+Left")), [this]() { seekRelative(-3000); });
        addHotkey(QKeySequence(QStringLiteral("Ctrl+Right")), [this]() { seekRelative(60000); });
        addHotkey(QKeySequence(QStringLiteral("Ctrl+Left")), [this]() { seekRelative(-60000); });
        addHotkey(QKeySequence(QStringLiteral("V")), [this]() { cycleTrack(2); });
        addHotkey(QKeySequence(QStringLiteral("B")), [this]() { cycleTrack(0); });
        addHotkey(QKeySequence(QStringLiteral("A")), [this]() {
            setAspect((aspectIndex + 1) % static_cast<int>(std::size(kRatios)));
        });
        addHotkey(QKeySequence(QStringLiteral("C")), [this]() {
            setCrop((cropIndex + 1) % static_cast<int>(std::size(kRatios)));
        });
        addHotkey(QKeySequence(QStringLiteral("K")), [this]() { shiftAudioDelay(50); });
        addHotkey(QKeySequence(QStringLiteral("J")), [this]() { shiftAudioDelay(-50); });
        addHotkey(QKeySequence(QStringLiteral("L")), [this]() { cycleLoop(); });
        addHotkey(QKeySequence(QStringLiteral("R")), [this]() { setShuffle(!shuffle); });

        // Контекстное меню видео повторяет основные разделы
        contextMenuPopup = new QMenu(this);
        contextMenuPopup->addAction(QStringLiteral("Воспроизвести / пауза"), this, [this]() { togglePlayback(); });
        contextMenuPopup->addAction(QStringLiteral("Стоп"), this, [this]() { stopPlayback(); });
        contextMenuPopup->addAction(QStringLiteral("Предыдущий"), this, [this]() { previous(); });
        contextMenuPopup->addAction(QStringLiteral("Следующий"), this, [this]() { advance(false); });
        contextMenuPopup->addSeparator();
        contextMenuPopup->addMenu(audio);
        contextMenuPopup->addMenu(videoMenu);
        contextMenuPopup->addMenu(subtitles);
        contextMenuPopup->addMenu(speedMenu);
        contextMenuPopup->addSeparator();
        contextMenuPopup->addAction(fullscreenAction);
        contextMenuPopup->addAction(QStringLiteral("Открыть файл…"), this, [this]() { openFiles(true); });
        contextMenuPopup->addAction(QStringLiteral("Выход"), this, [this]() { close(); });
    }

    void buildStatus() {
        speedLabel = new QLabel(this);
        speedLabel->setToolTip(QStringLiteral("Скорость воспроизведения"));
        timeStatus = new QLabel(this);
        statusBar()->addPermanentWidget(speedLabel);
        statusBar()->addPermanentWidget(timeStatus);
        updateRateLabel();
    }

    void applyMinimal() {
        minimalAction->setChecked(minimal);
        if (!isFullScreen()) {
            menuBar()->setVisible(!minimal);
        }
    }

    void updateModeButtons() {
        const QColor color = palette().color(QPalette::ButtonText);
        loopButton->setIcon(glyphIcon(loopMode == 2 ? Glyph::LoopOne : Glyph::Loop, color));
        loopButton->setChecked(loopMode != 0);
        const char *tips[] = {"Повтор выключен (L)", "Повторять всё (L)", "Повторять один (L)"};
        loopButton->setToolTip(QString::fromUtf8(tips[loopMode]));
        shuffleButton->setChecked(shuffle);
    }

    void updateVolumeWidgets() {
        volumeControl->setValue(engine.volume());
        volumeControl->setMuted(engine.muted());
        muteButton->setIcon(glyphIcon(engine.muted() ? Glyph::SpeakerMuted : Glyph::Speaker,
                                      palette().color(QPalette::ButtonText)));
    }

    void updateRateLabel() {
        speedLabel->setText(QStringLiteral("%1×").arg(static_cast<double>(rate), 0, 'f', 2));
    }

    // Плейлист

    int appendSource(const QString &source, bool location) {
        QString path = source;
        if (!location) {
            const QFileInfo info(source);
            if (info.isDir()) {
                return appendFolder(info.absoluteFilePath());
            }
            path = info.absoluteFilePath();
        }

        auto *item = new QTreeWidgetItem(playlist);
        item->setText(0, displayName(path, location));
        item->setText(1, QStringLiteral("--:--"));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setToolTip(0, path);
        item->setData(0, kRolePath, path);
        item->setData(0, kRoleLocation, location);
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
        if (!location) {
            rememberRecent(path);
        }
        return playlist->indexOfTopLevelItem(item);
    }

    int appendFolder(const QString &directory) {
        QStringList files;
        QDirIterator iterator(directory, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (iterator.hasNext()) {
            const QString file = iterator.next();
            const QString suffix = QFileInfo(file).suffix().toLower();
            if (mediaSuffixes().contains(suffix) && !isPlaylistSuffix(suffix)) {
                files.append(file);
            }
        }
        files.sort(Qt::CaseInsensitive);

        int first = -1;
        for (const QString &file : files) {
            const int row = appendSource(file, false);
            if (first < 0) {
                first = row;
            }
        }
        return first;
    }

    void addUrls(const QList<QUrl> &urls, bool play) {
        int first = -1;
        for (const QUrl &url : urls) {
            const int row = url.isLocalFile() ? appendSource(url.toLocalFile(), false)
                                              : appendSource(url.toString(QUrl::FullyEncoded), true);
            if (first < 0) {
                first = row;
            }
        }
        if (first >= 0 && (play || !current)) {
            playRow(first);
        }
    }

    void rememberRecent(const QString &path) {
        recent.removeAll(path);
        recent.prepend(path);
        while (recent.size() > kRecentMax) {
            recent.removeLast();
        }
    }

    void fillRecent() {
        recentMenu->clear();
        for (const QString &path : recent) {
            recentMenu->addAction(QFileInfo(path).fileName(), this, [this, path]() {
                playRow(appendSource(path, false));
            })->setToolTip(path);
        }
        if (recent.isEmpty()) {
            recentMenu->addAction(QStringLiteral("Пусто"))->setEnabled(false);
            return;
        }
        recentMenu->addSeparator();
        recentMenu->addAction(QStringLiteral("Очистить"), this, [this]() { recent.clear(); });
    }

    void openFiles(bool single) {
        if (single) {
            const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("Открыть файл"), lastDirectory,
                                                              mediaFilter());
            if (!file.isEmpty()) {
                lastDirectory = QFileInfo(file).absolutePath();
                playRow(appendSource(file, false));
            }
            return;
        }

        const QStringList files =
            QFileDialog::getOpenFileNames(this, QStringLiteral("Открыть файлы"), lastDirectory, mediaFilter());
        int first = -1;
        for (const QString &file : files) {
            const int row = appendSource(file, false);
            if (first < 0) {
                first = row;
            }
        }
        if (!files.isEmpty()) {
            lastDirectory = QFileInfo(files.first()).absolutePath();
        }
        if (first >= 0 && !current) {
            playRow(first);
        }
    }

    void openFolder() {
        const QString directory = QFileDialog::getExistingDirectory(this, QStringLiteral("Открыть папку"), lastDirectory);
        if (directory.isEmpty()) {
            return;
        }
        lastDirectory = directory;
        const int first = appendFolder(directory);
        if (first < 0) {
            statusBar()->showMessage(QStringLiteral("В папке нет медиафайлов"), 5000);
            return;
        }
        playRow(first);
    }

    // Без TLS в сборке доступны только незашифрованные адреса
    void openLocation() {
        QInputDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("Открыть URL"));
        dialog.setLabelText(QStringLiteral("Адрес потока или файла (http://, ftp://, udp://, file://).\n"
                                           "HTTPS в этой сборке не поддерживается"));
        dialog.setTextValue(QStringLiteral("http://"));
        dialog.setOkButtonText(QStringLiteral("Открыть"));
        dialog.setCancelButtonText(QStringLiteral("Отмена"));
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        const QString url = dialog.textValue().trimmed();
        if (url.isEmpty() || url == QLatin1String("http://")) {
            return;
        }
        if (url.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
            QMessageBox::warning(this, appTitle(),
                                 QStringLiteral("HTTPS не поддерживается: в сборке VLC нет модуля TLS. "
                                                "Используйте адрес http:// или скачайте файл"));
            return;
        }
        playRow(appendSource(looksLikeLocation(url) ? url : QStringLiteral("http://") + url, true));
    }

    void savePlaylist() {
        if (!playlist->topLevelItemCount()) {
            statusBar()->showMessage(QStringLiteral("Плейлист пуст"), 4000);
            return;
        }
        QString file = QFileDialog::getSaveFileName(this, QStringLiteral("Сохранить плейлист"),
                                                    lastDirectory + QStringLiteral("/playlist.m3u"),
                                                    QStringLiteral("Плейлист M3U (*.m3u)"));
        if (file.isEmpty()) {
            return;
        }
        if (!file.endsWith(QLatin1String(".m3u"), Qt::CaseInsensitive)) {
            file += QStringLiteral(".m3u");
        }

        QSaveFile out(file);
        if (!out.open(QIODevice::WriteOnly)) {
            QMessageBox::warning(this, appTitle(), QStringLiteral("Не удалось записать %1").arg(file));
            return;
        }
        QByteArray text("#EXTM3U\n");
        for (int row = 0; row < playlist->topLevelItemCount(); ++row) {
            QTreeWidgetItem *item = playlist->topLevelItem(row);
            text += "#EXTINF:-1," + item->text(0).toUtf8() + '\n';
            text += item->data(0, kRolePath).toString().toUtf8() + '\n';
        }
        out.write(text);
        if (!out.commit()) {
            QMessageBox::warning(this, appTitle(), QStringLiteral("Не удалось записать %1").arg(file));
            return;
        }
        statusBar()->showMessage(QStringLiteral("Плейлист сохранён: %1").arg(file), 5000);
    }

    void removeSelected() {
        const QList<QTreeWidgetItem *> items = playlist->selectedItems();
        for (QTreeWidgetItem *item : items) {
            playedRandom.remove(item);
            if (item == current) {
                current = nullptr;
                stopPlayback();
            }
            delete item;
        }
    }

    void clearPlaylist() {
        stopPlayback();
        current = nullptr;
        playedRandom.clear();
        playlist->clear();
    }

    void markCurrent(QTreeWidgetItem *item) {
        if (current) {
            QFont font = current->font(0);
            font.setBold(false);
            current->setFont(0, font);
            current->setFont(1, font);
            current->setIcon(0, QIcon());
        }
        current = item;
        if (current) {
            QFont font = current->font(0);
            font.setBold(true);
            current->setFont(0, font);
            current->setFont(1, font);
            current->setIcon(0, glyphIcon(Glyph::Play, palette().color(QPalette::Text)));
            playlist->scrollToItem(current);
        }
    }

    // Воспроизведение

    void playRow(int row) {
        QTreeWidgetItem *item = playlist->topLevelItem(row);
        if (!item) {
            return;
        }

        markCurrent(item);
        playedRandom.insert(item);
        const QString source = item->data(0, kRolePath).toString();
        const bool location = item->data(0, kRoleLocation).toBool();
        frames[0] = QImage();
        frames[1] = QImage();
        video->clear();
        video->setSourceAspect(0);
        if (!engine.play(source, location)) {
            statusBar()->showMessage(QStringLiteral("Не удалось открыть %1").arg(source), 8000);
            failed();
            return;
        }

        libvlc_media_player_t *player = engine.player();
        libvlc_media_player_set_rate(player, rate);
        applyEqualizer();
        applyAdjust();
        applyDeinterlace();
        setWindowTitle(QStringLiteral("%1 - %2").arg(item->text(0), appTitle()));
        statusBar()->showMessage(QStringLiteral("Открывается %1").arg(item->text(0)), 3000);
        if (!engine.audioOpen()) {
            reportAudioFailure();
        }
    }

    void failed() {
        ++failures;
        if (failures < playlist->topLevelItemCount()) {
            QTimer::singleShot(300, this, [this]() { advance(true); });
        } else {
            failures = 0;
        }
    }

    // drain - остановка по концу плейлиста, хвост звука доигрывается
    void stopPlayback(bool drain = false) {
        engine.release(drain);
        frames[0] = QImage();
        frames[1] = QImage();
        video->clear();
        setWindowTitle(appTitle());
        refresh();
    }

    void togglePlayback() {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            const int row = current ? playlist->indexOfTopLevelItem(current) : qMax(0, playlist->currentIndex().row());
            playRow(row);
            return;
        }

        const libvlc_state_t state = libvlc_media_player_get_state(player);
        if (state == libvlc_Ended || state == libvlc_Stopped || state == libvlc_Error) {
            playRow(playlist->indexOfTopLevelItem(current));
            return;
        }
        libvlc_media_player_set_pause(player, state == libvlc_Playing ? 1 : 0);
    }

    int nextRow() {
        const int count = playlist->topLevelItemCount();
        if (count == 0) {
            return -1;
        }

        const int row = current ? playlist->indexOfTopLevelItem(current) : -1;
        if (shuffle) {
            QList<int> candidates;
            for (int index = 0; index < count; ++index) {
                if (!playedRandom.contains(playlist->topLevelItem(index))) {
                    candidates.append(index);
                }
            }
            if (candidates.isEmpty()) {
                if (loopMode != 1) {
                    return -1;
                }
                playedRandom.clear();
                for (int index = 0; index < count; ++index) {
                    if (index != row || count == 1) {
                        candidates.append(index);
                    }
                }
            }
            return candidates.at(static_cast<int>(QRandomGenerator::global()->bounded(candidates.size())));
        }

        if (row + 1 < count) {
            return row + 1;
        }
        return loopMode == 1 ? 0 : -1;
    }

    // automatic - переход по окончании трека, тогда учитывается повтор одного трека
    void advance(bool automatic) {
        if (automatic && loopMode == 2 && current) {
            playRow(playlist->indexOfTopLevelItem(current));
            return;
        }

        const int row = nextRow();
        if (row < 0) {
            stopPlayback(automatic);
            return;
        }
        playRow(row);
    }

    void previous() {
        libvlc_media_player_t *player = engine.player();
        if (player && libvlc_media_player_get_time(player) > 3000) {
            libvlc_media_player_set_time(player, 0);
            return;
        }

        const int row = current ? playlist->indexOfTopLevelItem(current) : 0;
        if (row > 0) {
            playRow(row - 1);
        } else if (loopMode == 1 && playlist->topLevelItemCount() > 0) {
            playRow(playlist->topLevelItemCount() - 1);
        } else {
            playRow(qMax(0, row));
        }
    }

    // Плейлисты m3u и pls libVLC раскрывает во вложенные элементы, их вставляем после текущего
    bool expandSubitems() {
        libvlc_media_player_t *player = engine.player();
        if (!player || !current) {
            return false;
        }
        libvlc_media_t *media = libvlc_media_player_get_media(player);
        if (!media) {
            return false;
        }

        QStringList sources;
        libvlc_media_list_t *list = libvlc_media_subitems(media);
        if (list) {
            libvlc_media_list_lock(list);
            const int count = libvlc_media_list_count(list);
            for (int index = 0; index < count; ++index) {
                libvlc_media_t *item = libvlc_media_list_item_at_index(list, index);
                if (!item) {
                    continue;
                }
                char *mrl = libvlc_media_get_mrl(item);
                if (mrl) {
                    sources.append(QString::fromUtf8(mrl));
                    libvlc_free(mrl);
                }
                libvlc_media_release(item);
            }
            libvlc_media_list_unlock(list);
            libvlc_media_list_release(list);
        }
        libvlc_media_release(media);
        if (sources.isEmpty()) {
            return false;
        }

        int row = playlist->indexOfTopLevelItem(current);
        QTreeWidgetItem *container = current;
        for (const QString &source : sources) {
            const int added = appendSource(source, true);
            QTreeWidgetItem *item = playlist->takeTopLevelItem(added);
            playlist->insertTopLevelItem(++row, item);
        }
        const int first = playlist->indexOfTopLevelItem(container) + 1;
        markCurrent(nullptr);
        playedRandom.remove(container);
        delete container;
        playRow(first - 1);
        return true;
    }

    void engineEvent(int type, unsigned generation) {
        if (generation != engine.generation()) {
            return;
        }

        switch (type) {
        case kAudioFailedEvent:
            reportAudioFailure();
            break;
        case libvlc_MediaPlayerPlaying:
            failures = 0;
            libvlc_audio_set_channel(engine.player(), stereoMode);
            updateMediaTitle();
            updateSourceAspect();
            break;
        case libvlc_MediaPlayerESAdded:
        case libvlc_MediaPlayerVout:
            updateSourceAspect();
            break;
        case libvlc_MediaPlayerLengthChanged:
            if (current) {
                current->setText(1, timeText(libvlc_media_player_get_length(engine.player())));
            }
            break;
        case libvlc_MediaPlayerEndReached:
            if (!expandSubitems()) {
                advance(true);
            }
            break;
        case libvlc_MediaPlayerEncounteredError:
            statusBar()->showMessage(QStringLiteral("Ошибка открытия или декодирования: %1")
                                         .arg(current ? current->text(0) : QString()),
                                     8000);
            failed();
            break;
        default:
            break;
        }
        refresh();
    }

    void reportAudioFailure() {
        const int error = engine.audioError();
        statusBar()->showMessage(QStringLiteral("Звуковое устройство %1 недоступно: %2")
                                     .arg(engine.output(), QString::fromLocal8Bit(std::strerror(error ? error : ENODEV))),
                                 10000);
    }

    // Новый кадр кладётся в свободный из двух буферов, чтобы не выделять память на каждый кадр
    void presentFrame() {
        const int back = 1 - shownFrame;
        if (!engine.takeFrame(frames[back])) {
            return;
        }
        // Окно отпускает прежний буфер, и он снова принадлежит только плееру
        video->setImage(frames[back]);
        shownFrame = back;
    }

    void updateMediaTitle() {
        libvlc_media_player_t *player = engine.player();
        if (!player || !current) {
            return;
        }
        libvlc_media_t *media = libvlc_media_player_get_media(player);
        if (!media) {
            return;
        }
        char *title = libvlc_media_get_meta(media, libvlc_meta_NowPlaying);
        if (!title) {
            title = libvlc_media_get_meta(media, libvlc_meta_Title);
        }
        if (title) {
            const QString text = QString::fromUtf8(title).trimmed();
            libvlc_free(title);
            if (!text.isEmpty() && current->data(0, kRoleLocation).toBool()) {
                current->setText(0, text);
            }
            setWindowTitle(QStringLiteral("%1 - %2").arg(text.isEmpty() ? current->text(0) : text, appTitle()));
        }
        libvlc_media_release(media);
    }

    // Соотношение сторон источника с учётом неквадратных пикселей
    void updateSourceAspect() {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return;
        }
        libvlc_media_t *media = libvlc_media_player_get_media(player);
        if (!media) {
            return;
        }
        libvlc_media_track_t **tracks = nullptr;
        const unsigned count = libvlc_media_tracks_get(media, &tracks);
        const int selected = libvlc_video_get_track(player);
        double aspect = 0;
        for (unsigned index = 0; index < count; ++index) {
            const libvlc_media_track_t *track = tracks[index];
            if (track->i_type != libvlc_track_video || !track->video || track->video->i_height == 0) {
                continue;
            }
            if (aspect > 0 && track->i_id != selected) {
                continue;
            }
            const double sarNum = track->video->i_sar_num ? track->video->i_sar_num : 1;
            const double sarDen = track->video->i_sar_den ? track->video->i_sar_den : 1;
            aspect = track->video->i_width * sarNum / (track->video->i_height * sarDen);
        }
        if (tracks) {
            libvlc_media_tracks_release(tracks, count);
        }
        libvlc_media_release(media);
        if (aspect > 0) {
            video->setSourceAspect(aspect);
        }
    }

    void refresh() {
        libvlc_media_player_t *player = engine.player();
        const libvlc_state_t state = player ? libvlc_media_player_get_state(player) : libvlc_NothingSpecial;
        const bool playing = state == libvlc_Playing || state == libvlc_Opening || state == libvlc_Buffering;
        if (playing != showingPause) {
            showingPause = playing;
            playButton->setIcon(glyphIcon(playing ? Glyph::Pause : Glyph::Play, palette().color(QPalette::ButtonText)));
        }

        const bool active = player && state != libvlc_Ended && state != libvlc_Stopped && state != libvlc_Error;
        const qint64 length = active ? libvlc_media_player_get_length(player) : -1;
        const qint64 time = active ? libvlc_media_player_get_time(player) : -1;
        seek->setEnabled(active && length > 0 && libvlc_media_player_is_seekable(player));
        if (!seek->isSliderDown()) {
            const QSignalBlocker blocker(seek);
            seek->setValue(length > 0 && time >= 0 ? static_cast<int>(time * kSeekRange / length) : 0);
            elapsedLabel->setText(timeText(active ? time : -1));
        }
        if (showRemaining && length > 0 && time >= 0) {
            totalLabel->setText(QStringLiteral("-") + timeText(length - time));
        } else {
            totalLabel->setText(timeText(length > 0 ? length : -1));
        }
        timeStatus->setText(active ? QStringLiteral("%1 / %2").arg(timeText(time), timeText(length > 0 ? length : -1))
                                   : QString());
    }

    void seekTo(int value) {
        libvlc_media_player_t *player = engine.player();
        if (player && libvlc_media_player_is_seekable(player)) {
            libvlc_media_player_set_position(player, static_cast<float>(value) / kSeekRange);
            refresh();
        }
    }

    void seekRelative(qint64 milliseconds) {
        libvlc_media_player_t *player = engine.player();
        if (!player || !libvlc_media_player_is_seekable(player)) {
            return;
        }
        const qint64 length = libvlc_media_player_get_length(player);
        qint64 target = qMax<qint64>(0, libvlc_media_player_get_time(player) + milliseconds);
        if (length > 0) {
            target = qMin(target, length - 500);
        }
        libvlc_media_player_set_time(player, target);
        refresh();
    }

    void jumpToTime() {
        libvlc_media_player_t *player = engine.player();
        if (!player || !libvlc_media_player_is_seekable(player)) {
            return;
        }

        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("Перейти к времени"));
        auto *layout = new QFormLayout(&dialog);
        auto *edit = new QTimeEdit(&dialog);
        edit->setDisplayFormat(QStringLiteral("HH:mm:ss"));
        edit->setTime(QTime(0, 0).addMSecs(static_cast<int>(qMax<qint64>(0, libvlc_media_player_get_time(player)))));
        layout->addRow(QStringLiteral("Время"), edit);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        // Переводы Qt в систему не входят, подписи кнопок задаются явно
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Перейти"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Отмена"));
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addRow(buttons);
        if (dialog.exec() == QDialog::Accepted && engine.player() == player) {
            libvlc_media_player_set_time(player, QTime(0, 0).msecsTo(edit->time()));
        }
    }

    void setRate(float value) {
        rate = qBound(0.25F, std::round(value * 100.0F) / 100.0F, 4.0F);
        if (engine.player()) {
            libvlc_media_player_set_rate(engine.player(), rate);
        }
        updateRateLabel();
        statusBar()->showMessage(QStringLiteral("Скорость: %1×").arg(static_cast<double>(rate), 0, 'f', 2), 2000);
    }

    void stepRate(int direction) {
        const int count = static_cast<int>(std::size(kRates));
        if (direction > 0) {
            for (int index = 0; index < count; ++index) {
                if (kRates[index] > rate + 0.001F) {
                    setRate(kRates[index]);
                    return;
                }
            }
            return;
        }
        for (int index = count - 1; index >= 0; --index) {
            if (kRates[index] < rate - 0.001F) {
                setRate(kRates[index]);
                return;
            }
        }
    }

    void cycleLoop() {
        loopMode = (loopMode + 1) % 3;
        updateModeButtons();
        const char *names[] = {"Повтор выключен", "Повторять всё", "Повторять один"};
        statusBar()->showMessage(QString::fromUtf8(names[loopMode]), 2000);
    }

    void setShuffle(bool value) {
        shuffle = value;
        playedRandom.clear();
        if (current) {
            playedRandom.insert(current);
        }
        updateModeButtons();
        statusBar()->showMessage(shuffle ? QStringLiteral("Случайный порядок") : QStringLiteral("По порядку"), 2000);
    }

    // Звук

    void setVolume(int value) {
        engine.setVolume(value);
        if (engine.muted() && value > 0) {
            engine.setMuted(false);
        }
        updateVolumeWidgets();
        statusBar()->showMessage(QStringLiteral("Громкость: %1%").arg(engine.volume()), 1500);
    }

    void changeVolume(int delta) {
        setVolume(engine.volume() + delta);
    }

    void toggleMute() {
        engine.setMuted(!engine.muted());
        updateVolumeWidgets();
        statusBar()->showMessage(engine.muted() ? QStringLiteral("Звук выключен") : QStringLiteral("Звук включён"), 1500);
    }

    QList<AudioDevice> audioDevices() {
        QList<AudioDevice> devices;
        HdaOutputList list;
        const bool system = engine.output() == QLatin1String(kSystemDevice);
        if (readHdaOutputs(list)) {
            int hdmi = 0;
            for (unsigned index = 0; index < list.count; ++index) {
                const HdaOutputInfo &output = list.outputs[index];
                AudioDevice device;
                device.label = hdaOutputLabel(output, (output.flags & kHdaFlagHdmi) ? ++hdmi : 0);
                if (!(output.flags & kHdaFlagConnected)) {
                    device.label += QStringLiteral(" (не подключено)");
                }
                device.path = QString::fromLatin1(kSystemDevice);
                device.hdaIndex = static_cast<int>(index);
                device.active = system && (output.flags & kHdaFlagActive);
                devices.append(device);
            }
        } else if (QFileInfo::exists(QString::fromLatin1(kSystemDevice))) {
            devices.append({QStringLiteral("Системный выход"), QString::fromLatin1(kSystemDevice), -1, system});
        }

        const struct {
            const char *path;
            const char *label;
        } nodes[] = {{"/dev/audio-hdmi", "HDMI"}, {"/dev/audio-jack", "Наушники 3,5 мм"}};
        for (const auto &node : nodes) {
            const QString path = QString::fromLatin1(node.path);
            if (QFileInfo::exists(path)) {
                devices.append({QString::fromUtf8(node.label), path, -1, engine.output() == path});
            }
        }
        return devices;
    }

    void selectAudioDevice(const AudioDevice &device) {
        if (engine.output() != device.path && !engine.setOutput(device.path)) {
            reportAudioFailure();
            return;
        }
        if (device.hdaIndex >= 0 && !selectHdaOutput(device.hdaIndex)) {
            statusBar()->showMessage(QStringLiteral("Не удалось переключить выход: %1")
                                         .arg(QString::fromLocal8Bit(std::strerror(errno))),
                                     8000);
            return;
        }
        statusBar()->showMessage(QStringLiteral("Аудиоустройство: %1").arg(device.label), 3000);
    }

    void fillAudioDevices() {
        audioDeviceMenu->clear();
        auto *group = new QActionGroup(audioDeviceMenu);
        const QList<AudioDevice> devices = audioDevices();
        for (const AudioDevice &device : devices) {
            QAction *action = audioDeviceMenu->addAction(device.label);
            action->setCheckable(true);
            action->setChecked(device.active);
            group->addAction(action);
            connect(action, &QAction::triggered, this, [this, device]() { selectAudioDevice(device); });
        }
        if (devices.isEmpty()) {
            audioDeviceMenu->addAction(QStringLiteral("Звуковые устройства не найдены"))->setEnabled(false);
        }
    }

    void fillStereo() {
        stereoMenu->clear();
        auto *group = new QActionGroup(stereoMenu);
        const struct {
            const char *label;
            int mode;
        } modes[] = {{"Стерео", libvlc_AudioChannel_Stereo},
                     {"Обратное стерео", libvlc_AudioChannel_RStereo},
                     {"Левый канал", libvlc_AudioChannel_Left},
                     {"Правый канал", libvlc_AudioChannel_Right},
                     {"Dolby Surround", libvlc_AudioChannel_Dolbys}};
        for (const auto &mode : modes) {
            QAction *action = stereoMenu->addAction(QString::fromUtf8(mode.label));
            action->setCheckable(true);
            action->setChecked(stereoMode == mode.mode);
            group->addAction(action);
            const int value = mode.mode;
            connect(action, &QAction::triggered, this, [this, value]() {
                stereoMode = value;
                if (engine.player()) {
                    libvlc_audio_set_channel(engine.player(), stereoMode);
                }
            });
        }
    }

    // Дорожки: 0 - аудио, 1 - видео, 2 - субтитры

    libvlc_track_description_t *trackList(int kind) {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return nullptr;
        }
        if (kind == 0) {
            return libvlc_audio_get_track_description(player);
        }
        if (kind == 1) {
            return libvlc_video_get_track_description(player);
        }
        return libvlc_video_get_spu_description(player);
    }

    int currentTrack(int kind) {
        libvlc_media_player_t *player = engine.player();
        if (kind == 0) {
            return libvlc_audio_get_track(player);
        }
        if (kind == 1) {
            return libvlc_video_get_track(player);
        }
        return libvlc_video_get_spu(player);
    }

    void selectTrack(int kind, int id) {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return;
        }
        if (kind == 0) {
            libvlc_audio_set_track(player, id);
        } else if (kind == 1) {
            libvlc_video_set_track(player, id);
        } else {
            libvlc_video_set_spu(player, id);
        }
    }

    void fillTracks(QMenu *menu, int kind) {
        menu->clear();
        libvlc_track_description_t *tracks = trackList(kind);
        if (!tracks) {
            menu->addAction(QStringLiteral("Нет дорожек"))->setEnabled(false);
            return;
        }
        auto *group = new QActionGroup(menu);
        const int selected = currentTrack(kind);
        for (libvlc_track_description_t *track = tracks; track; track = track->p_next) {
            QAction *action = menu->addAction(trackName(track->psz_name));
            action->setCheckable(true);
            action->setChecked(track->i_id == selected);
            group->addAction(action);
            const int id = track->i_id;
            connect(action, &QAction::triggered, this, [this, kind, id]() { selectTrack(kind, id); });
        }
        libvlc_track_description_list_release(tracks);
    }

    void fillAudioTracks() {
        fillTracks(audioTrackMenu, 0);
    }

    void fillVideoTracks() {
        fillTracks(videoTrackMenu, 1);
    }

    void fillSubtitleTracks() {
        fillTracks(subtitleTrackMenu, 2);
    }

    void cycleTrack(int kind) {
        libvlc_track_description_t *tracks = trackList(kind);
        if (!tracks) {
            return;
        }
        QList<QPair<int, QString>> items;
        for (libvlc_track_description_t *track = tracks; track; track = track->p_next) {
            items.append({track->i_id, trackName(track->psz_name)});
        }
        libvlc_track_description_list_release(tracks);

        const int selected = currentTrack(kind);
        int index = 0;
        for (int position = 0; position < items.size(); ++position) {
            if (items.at(position).first == selected) {
                index = (position + 1) % static_cast<int>(items.size());
                break;
            }
        }
        selectTrack(kind, items.at(index).first);
        statusBar()->showMessage((kind == 0 ? QStringLiteral("Аудиодорожка: ") : QStringLiteral("Субтитры: ")) +
                                     items.at(index).second,
                                 3000);
    }

    void fillChapters() {
        chapterMenu->clear();
        libvlc_media_player_t *player = engine.player();
        libvlc_chapter_description_t **chapters = nullptr;
        const int count = player ? libvlc_media_player_get_full_chapter_descriptions(player, -1, &chapters) : -1;
        if (count <= 0) {
            chapterMenu->addAction(QStringLiteral("Нет глав"))->setEnabled(false);
            if (chapters) {
                libvlc_chapter_descriptions_release(chapters, 0);
            }
            return;
        }

        auto *group = new QActionGroup(chapterMenu);
        const int selected = libvlc_media_player_get_chapter(player);
        for (int index = 0; index < count; ++index) {
            QString name = chapters[index]->psz_name ? QString::fromUtf8(chapters[index]->psz_name)
                                                     : QStringLiteral("Глава %1").arg(index + 1);
            name += QStringLiteral("  [%1]").arg(timeText(chapters[index]->i_time_offset));
            QAction *action = chapterMenu->addAction(name);
            action->setCheckable(true);
            action->setChecked(index == selected);
            group->addAction(action);
            connect(action, &QAction::triggered, this, [this, index]() {
                if (engine.player()) {
                    libvlc_media_player_set_chapter(engine.player(), index);
                }
            });
        }
        libvlc_chapter_descriptions_release(chapters, static_cast<unsigned>(count));
    }

    // Видео

    void fillRatioMenu(QMenu *menu, int selected, const std::function<void(int)> &apply) {
        menu->clear();
        auto *group = new QActionGroup(menu);
        for (int index = 0; index < static_cast<int>(std::size(kRatios)); ++index) {
            QAction *action = menu->addAction(QString::fromUtf8(kRatios[index].label));
            action->setCheckable(true);
            action->setChecked(index == selected);
            group->addAction(action);
            connect(action, &QAction::triggered, this, [apply, index]() { apply(index); });
        }
    }

    void setAspect(int index) {
        aspectIndex = index;
        video->setForcedAspect(kRatios[index].value);
        statusBar()->showMessage(QStringLiteral("Соотношение сторон: %1").arg(QString::fromUtf8(kRatios[index].label)),
                                 2000);
    }

    void setCrop(int index) {
        cropIndex = index;
        video->setCrop(kRatios[index].value);
        statusBar()->showMessage(QStringLiteral("Обрезка: %1").arg(QString::fromUtf8(kRatios[index].label)), 2000);
    }

    void fillDeinterlace() {
        deinterlaceMenu->clear();
        auto *group = new QActionGroup(deinterlaceMenu);
        for (int index = 0; index < static_cast<int>(std::size(kDeinterlace)); ++index) {
            QAction *action = deinterlaceMenu->addAction(QString::fromUtf8(kDeinterlace[index].label));
            action->setCheckable(true);
            action->setChecked(index == deinterlaceIndex);
            group->addAction(action);
            connect(action, &QAction::triggered, this, [this, index]() {
                deinterlaceIndex = index;
                applyDeinterlace();
            });
        }
    }

    void applyDeinterlace() {
        if (engine.player()) {
            libvlc_video_set_deinterlace(engine.player(), kDeinterlace[deinterlaceIndex].mode);
        }
    }

    QString snapshotDirectory() const {
        const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (!pictures.isEmpty() && QDir().mkpath(pictures)) {
            return pictures;
        }
        return QDir::homePath();
    }

    // Снимок берётся из последнего показанного кадра, кодировщики VLC в сборку не входят
    // Кадр vmem имеет кодированную ширину, поэтому снимок приводится к видимым пропорциям
    void snapshot() {
        QImage image = video->frame();
        if (!image.isNull() && video->aspect() > 0) {
            const int width = static_cast<int>(std::lround(image.height() * video->aspect()));
            if (width > 0 && width != image.width()) {
                image = image.scaled(width, image.height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
        }
        if (image.isNull()) {
            statusBar()->showMessage(QStringLiteral("Нет кадра для снимка"), 3000);
            return;
        }
        const QString file = QStringLiteral("%1/vlcsnap-%2.png")
                                 .arg(snapshotDirectory(),
                                      QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss-zzz")));
        if (!image.save(file, "PNG")) {
            statusBar()->showMessage(QStringLiteral("Не удалось сохранить снимок %1").arg(file), 6000);
            return;
        }
        statusBar()->showMessage(QStringLiteral("Снимок сохранён: %1").arg(file), 6000);
    }

    // Полный экран: меню и плейлист скрыты, панель управления всплывает поверх видео

    void toggleFullscreen() {
        if (isFullScreen()) {
            hideTimer->stop();
            overlay = false;
            controls->hide();
            controls->setParent(centralBox);
            centralLayout->addWidget(controls);
            controls->show();
            video->unsetCursor();
            showNormal();
            menuBar()->setVisible(!minimal);
            statusBar()->setVisible(statusAction->isChecked());
            playlistDock->setVisible(dockBeforeFullscreen);
            fullscreenAction->setChecked(false);
            return;
        }

        dockBeforeFullscreen = playlistDock->isVisible();
        playlistDock->hide();
        menuBar()->hide();
        statusBar()->hide();
        centralLayout->removeWidget(controls);
        controls->setParent(video);
        fullscreenAction->setChecked(true);
        showFullScreen();
        showOverlay();
    }

    void placeOverlay() {
        if (!isFullScreen() || controls->parent() != video) {
            return;
        }
        const int height = controls->sizeHint().height();
        const int width = qMin(video->width(), 960);
        controls->setGeometry((video->width() - width) / 2, video->height() - height, width, height);
    }

    void showOverlay() {
        if (!isFullScreen() || controls->parent() != video) {
            return;
        }
        placeOverlay();
        if (!overlay) {
            overlay = true;
            controls->show();
            controls->raise();
            video->unsetCursor();
        }
        hideTimer->start();
    }

    void hideOverlay() {
        if (!isFullScreen() || controls->parent() != video) {
            return;
        }
        if (controls->underMouse()) {
            hideTimer->start();
            return;
        }
        overlay = false;
        controls->hide();
        video->setCursor(Qt::BlankCursor);
    }

    // Субтитры и синхронизация

    void addSubtitleFile() {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            statusBar()->showMessage(QStringLiteral("Сначала откройте видео"), 3000);
            return;
        }
        const QString file = QFileDialog::getOpenFileName(
            this, QStringLiteral("Открыть субтитры"), lastDirectory,
            QStringLiteral("Субтитры (*.srt *.ass *.ssa *.sub *.txt *.smi);;Все файлы (*)"));
        if (file.isEmpty()) {
            return;
        }
        const QByteArray uri = QUrl::fromLocalFile(file).toEncoded();
        if (libvlc_media_player_add_slave(engine.player(), libvlc_media_slave_type_subtitle, uri.constData(), true) != 0) {
            statusBar()->showMessage(QStringLiteral("Не удалось добавить субтитры"), 5000);
            return;
        }
        statusBar()->showMessage(QStringLiteral("Субтитры: %1").arg(QFileInfo(file).fileName()), 4000);
    }

    void shiftSubtitleDelay(int milliseconds) {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return;
        }
        const int64_t delay = libvlc_video_get_spu_delay(player) + milliseconds * 1000LL;
        libvlc_video_set_spu_delay(player, delay);
        statusBar()->showMessage(QStringLiteral("Задержка субтитров: %1 мс").arg(delay / 1000), 2000);
    }

    void shiftAudioDelay(int milliseconds) {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return;
        }
        const int64_t delay = libvlc_audio_get_delay(player) + milliseconds * 1000LL;
        libvlc_audio_set_delay(player, delay);
        statusBar()->showMessage(QStringLiteral("Задержка звука: %1 мс").arg(delay / 1000), 2000);
    }

    // Эффекты и фильтры

    void applyEqualizer() {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return;
        }
        if (!equalizer.enabled) {
            libvlc_media_player_set_equalizer(player, nullptr);
            return;
        }
        libvlc_equalizer_t *settingsValue = libvlc_audio_equalizer_new();
        if (!settingsValue) {
            return;
        }
        libvlc_audio_equalizer_set_preamp(settingsValue, equalizer.preamp);
        for (unsigned band = 0; band < equalizer.bands.size(); ++band) {
            libvlc_audio_equalizer_set_amp_at_index(settingsValue, equalizer.bands[band], band);
        }
        libvlc_media_player_set_equalizer(player, settingsValue);
        libvlc_audio_equalizer_release(settingsValue);
    }

    void applyAdjust() {
        libvlc_media_player_t *player = engine.player();
        if (!player) {
            return;
        }
        libvlc_video_set_adjust_int(player, libvlc_adjust_Enable, adjust.enabled ? 1 : 0);
        libvlc_video_set_adjust_float(player, libvlc_adjust_Contrast, adjust.contrast);
        libvlc_video_set_adjust_float(player, libvlc_adjust_Brightness, adjust.brightness);
        libvlc_video_set_adjust_float(player, libvlc_adjust_Hue, adjust.hue);
        libvlc_video_set_adjust_float(player, libvlc_adjust_Saturation, adjust.saturation);
        libvlc_video_set_adjust_float(player, libvlc_adjust_Gamma, adjust.gamma);
    }

    QWidget *buildEqualizerTab(QWidget *parent) {
        auto *page = new QWidget(parent);
        auto *layout = new QVBoxLayout(page);
        auto *top = new QHBoxLayout();
        auto *enable = new QCheckBox(QStringLiteral("Включить"), page);
        enable->setChecked(equalizer.enabled);
        auto *preset = new QComboBox(page);
        preset->addItem(QStringLiteral("Свои настройки"), -1);
        for (unsigned index = 0; index < libvlc_audio_equalizer_get_preset_count(); ++index) {
            preset->addItem(QString::fromUtf8(libvlc_audio_equalizer_get_preset_name(index)), static_cast<int>(index));
        }
        preset->setCurrentIndex(qMax(0, preset->findData(equalizer.preset)));
        top->addWidget(enable);
        top->addStretch(1);
        top->addWidget(new QLabel(QStringLiteral("Предустановка"), page));
        top->addWidget(preset);
        layout->addLayout(top);

        // Ползунки хранят десятые доли дБ, диапазон libVLC от -20 до 20 дБ
        auto *grid = new QGridLayout();
        auto makeBand = [page, grid](int column, const QString &caption, float value) {
            auto *slider = new QSlider(Qt::Vertical, page);
            slider->setRange(-200, 200);
            slider->setValue(static_cast<int>(std::lround(value * 10)));
            slider->setMinimumHeight(140);
            auto *label = new QLabel(caption, page);
            label->setAlignment(Qt::AlignCenter);
            auto *level = new QLabel(QStringLiteral("%1 дБ").arg(static_cast<double>(value), 0, 'f', 1), page);
            level->setAlignment(Qt::AlignCenter);
            grid->addWidget(level, 0, column, Qt::AlignHCenter);
            grid->addWidget(slider, 1, column, Qt::AlignHCenter);
            grid->addWidget(label, 2, column, Qt::AlignHCenter);
            QObject::connect(slider, &QSlider::valueChanged, level, [level](int raw) {
                level->setText(QStringLiteral("%1 дБ").arg(raw / 10.0, 0, 'f', 1));
            });
            return slider;
        };
        QSlider *preampSlider = makeBand(0, QStringLiteral("Предусил."), equalizer.preamp);
        std::vector<QSlider *> sliders;
        for (unsigned band = 0; band < equalizer.bands.size(); ++band) {
            const float frequency = libvlc_audio_equalizer_get_band_frequency(band);
            const QString caption = frequency >= 1000 ? QStringLiteral("%1 кГц").arg(static_cast<double>(frequency) / 1000)
                                                      : QStringLiteral("%1 Гц").arg(static_cast<double>(frequency));
            sliders.push_back(makeBand(static_cast<int>(band) + 1, caption, equalizer.bands[band]));
        }
        layout->addLayout(grid);

        auto apply = [this, enable, preampSlider, sliders, preset]() {
            equalizer.enabled = enable->isChecked();
            equalizer.preset = preset->currentData().toInt();
            equalizer.preamp = preampSlider->value() / 10.0F;
            for (unsigned band = 0; band < sliders.size(); ++band) {
                equalizer.bands[band] = sliders[band]->value() / 10.0F;
            }
            applyEqualizer();
        };
        connect(enable, &QCheckBox::toggled, this, apply);
        connect(preampSlider, &QSlider::valueChanged, this, apply);
        for (QSlider *slider : sliders) {
            connect(slider, &QSlider::sliderReleased, this, [preset, apply]() {
                const QSignalBlocker blocker(preset);
                preset->setCurrentIndex(0);
                apply();
            });
            connect(slider, &QSlider::valueChanged, this, [slider, apply]() {
                if (!slider->isSliderDown()) {
                    apply();
                }
            });
        }
        connect(preset, &QComboBox::currentIndexChanged, this, [this, preset, preampSlider, sliders, apply, enable]() {
            const int index = preset->currentData().toInt();
            if (index < 0) {
                return;
            }
            libvlc_equalizer_t *values = libvlc_audio_equalizer_new_from_preset(static_cast<unsigned>(index));
            if (!values) {
                return;
            }
            const QSignalBlocker preampBlock(preampSlider);
            preampSlider->setValue(static_cast<int>(std::lround(libvlc_audio_equalizer_get_preamp(values) * 10)));
            for (unsigned band = 0; band < sliders.size(); ++band) {
                const QSignalBlocker block(sliders[band]);
                sliders[band]->setValue(
                    static_cast<int>(std::lround(libvlc_audio_equalizer_get_amp_at_index(values, band) * 10)));
            }
            libvlc_audio_equalizer_release(values);
            enable->setChecked(true);
            apply();
        });
        return page;
    }

    QWidget *buildAdjustTab(QWidget *parent) {
        auto *page = new QWidget(parent);
        auto *layout = new QFormLayout(page);
        auto *enable = new QCheckBox(QStringLiteral("Настройка изображения"), page);
        enable->setChecked(adjust.enabled);
        layout->addRow(enable);

        struct Control {
            const char *label;
            float *value;
            double minimum;
            double maximum;
            double neutral;
        };
        const Control controlsList[] = {
            {"Яркость", &adjust.brightness, 0, 2, 1},   {"Контраст", &adjust.contrast, 0, 2, 1},
            {"Оттенок", &adjust.hue, -180, 180, 0},     {"Насыщенность", &adjust.saturation, 0, 3, 1},
            {"Гамма", &adjust.gamma, 0.01, 10, 1},
        };
        for (const Control &control : controlsList) {
            auto *row = new QHBoxLayout();
            auto *slider = new QSlider(Qt::Horizontal, page);
            slider->setRange(0, 1000);
            const double span = control.maximum - control.minimum;
            slider->setValue(static_cast<int>(std::lround((*control.value - control.minimum) / span * 1000)));
            auto *reset = new QToolButton(page);
            reset->setText(QStringLiteral("Сброс"));
            row->addWidget(slider, 1);
            row->addWidget(reset);
            layout->addRow(QString::fromUtf8(control.label), row);
            float *target = control.value;
            const double minimum = control.minimum;
            const double neutral = control.neutral;
            connect(slider, &QSlider::valueChanged, this, [this, target, minimum, span](int raw) {
                *target = static_cast<float>(minimum + raw * span / 1000);
                applyAdjust();
            });
            connect(reset, &QToolButton::clicked, slider, [slider, minimum, span, neutral]() {
                slider->setValue(static_cast<int>(std::lround((neutral - minimum) / span * 1000)));
            });
        }
        connect(enable, &QCheckBox::toggled, this, [this](bool checked) {
            adjust.enabled = checked;
            applyAdjust();
        });
        return page;
    }

    QWidget *buildSyncTab(QWidget *parent) {
        auto *page = new QWidget(parent);
        auto *layout = new QFormLayout(page);
        auto *audioDelay = new QDoubleSpinBox(page);
        auto *subtitleDelay = new QDoubleSpinBox(page);
        for (QDoubleSpinBox *box : {audioDelay, subtitleDelay}) {
            box->setRange(-600, 600);
            box->setDecimals(3);
            box->setSingleStep(0.05);
            box->setSuffix(QStringLiteral(" с"));
        }
        libvlc_media_player_t *player = engine.player();
        if (player) {
            audioDelay->setValue(libvlc_audio_get_delay(player) / 1e6);
            subtitleDelay->setValue(libvlc_video_get_spu_delay(player) / 1e6);
        }
        layout->addRow(QStringLiteral("Задержка звука (J / K)"), audioDelay);
        layout->addRow(QStringLiteral("Задержка субтитров (G / H)"), subtitleDelay);
        layout->addRow(new QLabel(QStringLiteral("Положительное значение задерживает дорожку относительно видео. "
                                                 "Задержки сбрасываются при смене медиа"),
                                  page));
        connect(audioDelay, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
            if (engine.player()) {
                libvlc_audio_set_delay(engine.player(), static_cast<int64_t>(std::llround(seconds * 1e6)));
            }
        });
        connect(subtitleDelay, &QDoubleSpinBox::valueChanged, this, [this](double seconds) {
            if (engine.player()) {
                libvlc_video_set_spu_delay(engine.player(), static_cast<int64_t>(std::llround(seconds * 1e6)));
            }
        });
        return page;
    }

    void showEffects() {
        if (effectsDialog) {
            effectsDialog->raise();
            effectsDialog->activateWindow();
            return;
        }
        auto *dialog = new QDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(QStringLiteral("Эффекты и фильтры"));
        auto *layout = new QVBoxLayout(dialog);
        auto *tabs = new QTabWidget(dialog);
        tabs->addTab(buildEqualizerTab(tabs), QStringLiteral("Эквалайзер"));
        tabs->addTab(buildAdjustTab(tabs), QStringLiteral("Видеоэффекты"));
        tabs->addTab(buildSyncTab(tabs), QStringLiteral("Синхронизация"));
        layout->addWidget(tabs);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
        buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Закрыть"));
        connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
        layout->addWidget(buttons);
        effectsDialog = dialog;
        dialog->show();
    }

    // Информация о медиа

    QString metaText(libvlc_media_t *media) {
        const struct {
            const char *label;
            libvlc_meta_t meta;
        } fields[] = {{"Название", libvlc_meta_Title},        {"Исполнитель", libvlc_meta_Artist},
                      {"Альбом", libvlc_meta_Album},          {"Жанр", libvlc_meta_Genre},
                      {"Дата", libvlc_meta_Date},             {"Номер дорожки", libvlc_meta_TrackNumber},
                      {"Сейчас звучит", libvlc_meta_NowPlaying}, {"Описание", libvlc_meta_Description},
                      {"Авторские права", libvlc_meta_Copyright}, {"Кодировщик", libvlc_meta_EncodedBy}};
        QString html = QStringLiteral("<table cellspacing=4>");
        for (const auto &field : fields) {
            char *value = libvlc_media_get_meta(media, field.meta);
            if (value) {
                const QString text = QString::fromUtf8(value).trimmed();
                libvlc_free(value);
                if (!text.isEmpty()) {
                    html += QStringLiteral("<tr><td><b>%1</b></td><td>%2</td></tr>")
                                .arg(QString::fromUtf8(field.label), text.toHtmlEscaped());
                }
            }
        }
        char *mrl = libvlc_media_get_mrl(media);
        if (mrl) {
            html += QStringLiteral("<tr><td><b>Расположение</b></td><td>%1</td></tr>")
                        .arg(QUrl::fromPercentEncoding(mrl).toHtmlEscaped());
            libvlc_free(mrl);
        }
        return html + QStringLiteral("</table>");
    }

    QString codecText(libvlc_media_t *media) {
        libvlc_media_track_t **tracks = nullptr;
        const unsigned count = libvlc_media_tracks_get(media, &tracks);
        QString html;
        for (unsigned index = 0; index < count; ++index) {
            const libvlc_media_track_t *track = tracks[index];
            const char *codec = libvlc_media_get_codec_description(track->i_type, track->i_codec);
            QString kind;
            QString details;
            if (track->i_type == libvlc_track_video && track->video) {
                kind = QStringLiteral("Видео");
                details = QStringLiteral("%1×%2").arg(track->video->i_width).arg(track->video->i_height);
                if (track->video->i_frame_rate_den) {
                    details += QStringLiteral(", %1 кадр/с")
                                   .arg(static_cast<double>(track->video->i_frame_rate_num) / track->video->i_frame_rate_den,
                                        0, 'f', 3);
                }
            } else if (track->i_type == libvlc_track_audio && track->audio) {
                kind = QStringLiteral("Аудио");
                details = QStringLiteral("%1 кан., %2 Гц").arg(track->audio->i_channels).arg(track->audio->i_rate);
            } else if (track->i_type == libvlc_track_text) {
                kind = QStringLiteral("Субтитры");
            } else {
                kind = QStringLiteral("Данные");
            }
            if (track->psz_language && *track->psz_language) {
                details += QStringLiteral(", язык %1").arg(QString::fromUtf8(track->psz_language));
            }
            html += QStringLiteral("<p><b>Поток %1: %2</b><br>Кодек: %3<br>%4</p>")
                        .arg(track->i_id)
                        .arg(kind, QString::fromUtf8(codec ? codec : "?").toHtmlEscaped(), details.toHtmlEscaped());
        }
        if (tracks) {
            libvlc_media_tracks_release(tracks, count);
        }
        return html.isEmpty() ? QStringLiteral("Сведения о потоках появятся после начала воспроизведения") : html;
    }

    QString statsText(libvlc_media_t *media) {
        libvlc_media_stats_t stats;
        std::memset(&stats, 0, sizeof(stats));
        if (!libvlc_media_get_stats(media, &stats)) {
            return QStringLiteral("Статистика недоступна");
        }
        const struct {
            const char *label;
            QString value;
        } rows[] = {
            {"Прочитано", QStringLiteral("%1 КиБ").arg(stats.i_read_bytes / 1024)},
            {"Входной поток", QStringLiteral("%1 кбит/с").arg(static_cast<double>(stats.f_input_bitrate) * 8000, 0, 'f', 0)},
            {"Демультиплексор", QStringLiteral("%1 кбит/с").arg(static_cast<double>(stats.f_demux_bitrate) * 8000, 0, 'f', 0)},
            {"Повреждённых блоков", QString::number(stats.i_demux_corrupted)},
            {"Декодировано видео", QString::number(stats.i_decoded_video)},
            {"Показано кадров", QString::number(stats.i_displayed_pictures)},
            {"Потеряно кадров", QString::number(stats.i_lost_pictures)},
            {"Декодировано аудио", QString::number(stats.i_decoded_audio)},
            {"Воспроизведено буферов", QString::number(stats.i_played_abuffers)},
            {"Потеряно буферов", QString::number(stats.i_lost_abuffers)},
        };
        QString html = QStringLiteral("<table cellspacing=4>");
        for (const auto &row : rows) {
            html += QStringLiteral("<tr><td><b>%1</b></td><td>%2</td></tr>").arg(QString::fromUtf8(row.label), row.value);
        }
        return html + QStringLiteral("</table>");
    }

    void showMediaInfo() {
        if (infoDialog) {
            infoDialog->raise();
            infoDialog->activateWindow();
            return;
        }
        auto *dialog = new QDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(QStringLiteral("Информация о медиа"));
        dialog->resize(560, 420);
        auto *layout = new QVBoxLayout(dialog);
        auto *tabs = new QTabWidget(dialog);
        auto *general = new QTextEdit(tabs);
        auto *codec = new QTextEdit(tabs);
        auto *stats = new QTextEdit(tabs);
        for (QTextEdit *edit : {general, codec, stats}) {
            edit->setReadOnly(true);
        }
        tabs->addTab(general, QStringLiteral("Общие"));
        tabs->addTab(codec, QStringLiteral("Кодек"));
        tabs->addTab(stats, QStringLiteral("Статистика"));
        layout->addWidget(tabs);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
        buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Закрыть"));
        connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
        layout->addWidget(buttons);

        auto update = [this, general, codec, stats]() {
            libvlc_media_player_t *player = engine.player();
            libvlc_media_t *media = player ? libvlc_media_player_get_media(player) : nullptr;
            if (!media) {
                const QString empty = QStringLiteral("Ничего не воспроизводится");
                general->setHtml(empty);
                codec->setHtml(empty);
                stats->setHtml(empty);
                return;
            }
            general->setHtml(metaText(media));
            codec->setHtml(codecText(media));
            stats->setHtml(statsText(media));
            libvlc_media_release(media);
        };
        auto *timer = new QTimer(dialog);
        timer->setInterval(1000);
        connect(timer, &QTimer::timeout, dialog, update);
        timer->start();
        update();
        infoDialog = dialog;
        dialog->show();
    }

    // Справка

    void showHotkeys() {
        const struct {
            const char *key;
            const char *action;
        } keys[] = {
            {"Пробел", "Воспроизведение / пауза"},     {"S", "Стоп"},
            {"N / P", "Следующий / предыдущий"},        {"F, F11, двойной щелчок", "Полный экран"},
            {"Esc", "Выйти из полноэкранного режима"},  {"Влево / вправо", "Переход на 10 с"},
            {"Shift + стрелка", "Переход на 3 с"},      {"Ctrl + стрелка", "Переход на 1 мин"},
            {"Ctrl+T", "Перейти к времени"},            {"E", "Следующий кадр"},
            {"[ / ] / =", "Медленнее / быстрее / обычная скорость"},
            {"Ctrl+вверх / вниз, колесо мыши", "Громкость"},
            {"M", "Выключить звук"},                    {"B / V", "Следующая аудиодорожка / субтитры"},
            {"G / H", "Задержка субтитров -50 / +50 мс"}, {"J / K", "Задержка звука -50 / +50 мс"},
            {"A / C", "Соотношение сторон / обрезка"},  {"Shift+S", "Снимок кадра"},
            {"L / R", "Режим повтора / случайный порядок"}, {"Ctrl+L", "Плейлист"},
            {"Ctrl+H", "Минимальный интерфейс"},        {"Ctrl+E / Ctrl+I", "Эффекты / информация о медиа"},
            {"Ctrl+O, Ctrl+F, Ctrl+N", "Открыть файл, папку, URL"},
            {"Delete", "Удалить выбранное из плейлиста"},
        };
        QString html = QStringLiteral("<table cellspacing=6>");
        for (const auto &key : keys) {
            html += QStringLiteral("<tr><td><b>%1</b></td><td>%2</td></tr>")
                        .arg(QString::fromUtf8(key.key), QString::fromUtf8(key.action));
        }
        html += QStringLiteral("</table>");
        QMessageBox box(this);
        box.setWindowTitle(QStringLiteral("Горячие клавиши"));
        box.setTextFormat(Qt::RichText);
        box.setText(html);
        box.exec();
    }

    void showAbout() {
        QMessageBox::about(this, QStringLiteral("О программе"),
                           QStringLiteral("<h3>Медиапроигрыватель VLC 3.0.24</h3>"
                                          "<p>Воспроизведение: VideoLAN libVLC, FFmpeg 4.4.6, mpg123, FAAD2.<br>"
                                          "Субтитры: FreeType 2.13.3.<br>"
                                          "Интерфейс: Qt 6 для SynapseOS.</p>"
                                          "<p>VLC распространяется по лицензии GNU GPL 2.0 или новее, libVLC по "
                                          "GNU LGPL 2.1 или новее. Тексты лицензий: /usr/share/licenses/vlc</p>"
                                          "<p>Не поддерживаются: HTTPS, RTSP, DVD и Blu-ray, запись и "
                                          "потоковое вещание</p>"));
    }
};

}  // namespace

int main(int argc, char **argv) {
    if (getenv("VLC_PLUGIN_PATH") == nullptr) {
        setenv("VLC_PLUGIN_PATH", "/usr/lib/vlc/plugins", 1);
    }
    if (argc == 3 && !std::strcmp(argv[1], "--check-audio")) {
        execv("/usr/libexec/vlc-audio", argv);
        perror("vlc-audio");
        return 1;
    }

    QApplication application(argc, argv);
    QApplication::setApplicationName(QStringLiteral("vlc"));
    QApplication::setDesktopFileName(QStringLiteral("vlc"));
    QStringList sources;
    for (int index = 1; index < argc; ++index) {
        if (argv[index][0] == '-') {
            continue;
        }
        const QString argument = QString::fromLocal8Bit(argv[index]);
        sources.append(looksLikeLocation(argument) ? argument : QFileInfo(argument).absoluteFilePath());
    }

    PlayerWindow window(sources);
    window.show();
    if (argc == 3 && !std::strcmp(argv[1], "--check-picker")) {
        QTimer::singleShot(500, &application, [&application]() { application.quit(); });
    }
    return application.exec();
}
