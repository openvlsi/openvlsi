#include "ui_test_server.hpp"

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QGraphicsView>
#include <QHash>
#include <QHostAddress>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMenu>
#include <QMetaProperty>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSize>
#include <QSocketNotifier>
#include <QStringList>
#include <QTabWidget>
#include <QTest>
#include <QTextEdit>
#include <QTimer>
#include <QUrlQuery>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>

#ifdef Q_OS_UNIX
#include <cerrno>
#include <unistd.h>
#endif

namespace {

constexpr int kMaxText = 8192;
constexpr int kDefaultRecordingFps = 10;
constexpr int kMaxRecordingFps = 30;
constexpr int kDefaultRecordingMs = 30000;
constexpr int kMaxRecordingMs = 300000;
constexpr int kClickOverlayMs = 500;

struct ClickMarker {
    QPoint global;
    qint64 elapsed = 0;
};

QString className(QWidget *widget) {
    return widget ? QString::fromLatin1(widget->metaObject()->className()) : QString{};
}

QString truncated(QString text, int limit = kMaxText) {
    if (text.size() <= limit)
        return text;
    return text.left(limit) + QStringLiteral("...");
}

QString widgetText(QWidget *widget) {
    if (!widget)
        return {};
    if (auto *button = qobject_cast<QAbstractButton *>(widget))
        return button->text();
    if (auto *label = qobject_cast<QLabel *>(widget))
        return label->text();
    if (auto *line = qobject_cast<QLineEdit *>(widget))
        return line->text();
    if (auto *text = qobject_cast<QTextEdit *>(widget))
        return text->toPlainText();
    if (auto *text = qobject_cast<QPlainTextEdit *>(widget))
        return text->toPlainText();
    if (auto *combo = qobject_cast<QComboBox *>(widget))
        return combo->currentText();
    if (auto *spin = qobject_cast<QAbstractSpinBox *>(widget))
        return spin->text();
    if (auto *tabs = qobject_cast<QTabWidget *>(widget))
        return tabs->tabText(tabs->currentIndex());
    return widget->property("text").toString();
}

QJsonObject errorResult(const QString &message, const QString &code = QStringLiteral("ui.error")) {
    return QJsonObject{{"ok", false}, {"error", QJsonObject{{"code", code}, {"message", message}}}};
}

QJsonValue jsonValue(const QVariant &value) {
    if (!value.isValid())
        return {};
    switch (value.typeId()) {
    case QMetaType::QString:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Bool:
        return QJsonValue::fromVariant(value);
    default:
        break;
    }
    if (value.canConvert<QString>())
        return QJsonValue::fromVariant(value.toString());
    return {};
}

QJsonObject describeAction(QAction *action) {
    if (!action)
        return {};
    return QJsonObject{{"text", action->text()},         {"objectName", action->objectName()},
                       {"enabled", action->isEnabled()}, {"checkable", action->isCheckable()},
                       {"checked", action->isChecked()}, {"visible", action->isVisible()}};
}

QJsonObject describeWidget(QWidget *widget, int depth, bool includeInvisible) {
    if (!widget)
        return {};
    QJsonObject result;
    result["objectName"] = widget->objectName();
    result["class"] = className(widget);
    result["accessibleName"] = widget->accessibleName();
    result["text"] = truncated(widgetText(widget));
    result["visible"] = widget->isVisible();
    result["enabled"] = widget->isEnabled();
    result["focused"] = widget->hasFocus();
    result["tooltip"] = widget->toolTip();
    if (widget->isWindow())
        result["windowTitle"] = widget->windowTitle();

    const auto geometry = widget->geometry();
    result["geometry"] = QJsonObject{
        {"x", geometry.x()}, {"y", geometry.y()}, {"width", geometry.width()}, {"height", geometry.height()}};
    const auto global = widget->mapToGlobal(QPoint(0, 0));
    result["global"] = QJsonObject{{"x", global.x()}, {"y", global.y()}};

    if (auto *button = qobject_cast<QAbstractButton *>(widget)) {
        result["checkable"] = button->isCheckable();
        result["checked"] = button->isChecked();
    }
    if (auto *line = qobject_cast<QLineEdit *>(widget)) {
        result["placeholderText"] = line->placeholderText();
        result["readOnly"] = line->isReadOnly();
    }
    if (auto *combo = qobject_cast<QComboBox *>(widget)) {
        result["currentIndex"] = combo->currentIndex();
        result["currentText"] = combo->currentText();
        result["count"] = combo->count();
    }
    if (auto *spin = qobject_cast<QAbstractSpinBox *>(widget)) {
        result["value"] = jsonValue(spin->property("value"));
    }
    if (auto *slider = qobject_cast<QAbstractSlider *>(widget)) {
        result["value"] = slider->value();
        result["minimum"] = slider->minimum();
        result["maximum"] = slider->maximum();
    }
    if (auto *tabs = qobject_cast<QTabWidget *>(widget)) {
        result["currentIndex"] = tabs->currentIndex();
        result["currentText"] = tabs->tabText(tabs->currentIndex());
        result["count"] = tabs->count();
        QJsonArray tabList;
        for (int index = 0; index < tabs->count(); ++index)
            tabList.append(QJsonObject{{"index", index}, {"text", tabs->tabText(index)}});
        result["tabs"] = tabList;
    }
    if (auto *view = qobject_cast<QGraphicsView *>(widget)) {
        const auto sceneRect = view->scene() ? view->scene()->sceneRect() : QRectF{};
        result["sceneRect"] = QJsonObject{
            {"x", sceneRect.x()}, {"y", sceneRect.y()}, {"width", sceneRect.width()}, {"height", sceneRect.height()}};
        result["scale"] = view->transform().m11();
        result["viewportWidth"] = view->viewport()->width();
        result["viewportHeight"] = view->viewport()->height();
    }

    QJsonArray actions;
    for (auto *action : widget->actions())
        actions.append(describeAction(action));
    if (!actions.isEmpty())
        result["actions"] = actions;

    if (depth > 0) {
        QJsonArray children;
        const auto childWidgets = widget->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
        for (auto *child : childWidgets) {
            if (!includeInvisible && !child->isVisible())
                continue;
            children.append(describeWidget(child, depth - 1, includeInvisible));
        }
        if (!children.isEmpty())
            result["children"] = children;
    }
    return result;
}

enum class SelectorKind { root, name, className, accessible, text, path, window };

struct Selector {
    SelectorKind kind = SelectorKind::root;
    QString value;
    QStringList path;
};

Selector parseSelector(QString text) {
    text = text.trimmed();
    if (text.isEmpty() || text == QStringLiteral("root"))
        return {SelectorKind::root, {}, {}};
    if (text.startsWith(QLatin1Char('#')))
        return {SelectorKind::name, text.mid(1), {}};
    if (text.startsWith(QLatin1Char('.')))
        return {SelectorKind::className, text.mid(1), {}};
    if (text.startsWith(QLatin1Char('@'))) {
        const auto rest = text.mid(1);
        if (rest.startsWith(QStringLiteral("accessible:")))
            return {SelectorKind::accessible, rest.mid(11), {}};
        if (rest.startsWith(QStringLiteral("name:")))
            return {SelectorKind::name, rest.mid(5), {}};
        if (rest.startsWith(QStringLiteral("class:")))
            return {SelectorKind::className, rest.mid(6), {}};
        if (rest.startsWith(QStringLiteral("text:")))
            return {SelectorKind::text, rest.mid(5), {}};
        return {SelectorKind::accessible, rest, {}};
    }
    if (text.startsWith(QStringLiteral("text=")))
        return {SelectorKind::text, text.mid(5), {}};
    if (text.startsWith(QStringLiteral("path=")))
        return {SelectorKind::path, {}, text.mid(5).split(QLatin1Char('/'), Qt::SkipEmptyParts)};
    if (text.startsWith(QStringLiteral("window=")))
        return {SelectorKind::window, text.mid(7), {}};
    return {SelectorKind::name, text, {}};
}

bool classMatches(const QString &actual, const QString &wanted) {
    if (actual == wanted)
        return true;
    if (actual.startsWith(QLatin1Char('Q')) && actual.mid(1) == wanted)
        return true;
    if (wanted.startsWith(QLatin1Char('Q')) && wanted.mid(1) == actual)
        return true;
    return false;
}

bool matchesSegment(QWidget *widget, const QString &segment) {
    if (!widget || segment.isEmpty())
        return false;
    if (widget->objectName() == segment || widget->accessibleName() == segment)
        return true;
    if (classMatches(className(widget), segment))
        return true;
    return widgetText(widget) == segment;
}

bool matchesPath(QWidget *widget, const QStringList &segments) {
    if (!widget || segments.isEmpty())
        return false;
    if (!matchesSegment(widget, segments.back()))
        return false;
    int index = segments.size() - 2;
    auto *parent = widget->parentWidget();
    while (index >= 0 && parent) {
        if (matchesSegment(parent, segments[index]))
            --index;
        parent = parent->parentWidget();
    }
    return index < 0;
}

bool matchesWidget(QWidget *widget, const Selector &selector) {
    if (!widget)
        return false;
    switch (selector.kind) {
    case SelectorKind::root:
        return true;
    case SelectorKind::name:
        return widget->objectName() == selector.value;
    case SelectorKind::className:
        return classMatches(className(widget), selector.value);
    case SelectorKind::accessible:
        return widget->accessibleName() == selector.value;
    case SelectorKind::text:
        return widgetText(widget) == selector.value;
    case SelectorKind::path:
        return matchesPath(widget, selector.path);
    case SelectorKind::window:
        return widget->isWindow() &&
               (widget->windowTitle() == selector.value || widget->objectName() == selector.value);
    }
    return false;
}

void collectWidgets(QWidget *widget, const Selector &selector, bool includeInvisible, QList<QWidget *> &result,
                    QSet<QWidget *> &seen) {
    if (!widget || seen.contains(widget))
        return;
    seen.insert(widget);
    if (!includeInvisible && !widget->isVisible())
        return;
    if (matchesWidget(widget, selector))
        result.append(widget);
    const auto children = widget->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    for (auto *child : children)
        collectWidgets(child, selector, includeInvisible, result, seen);
}

QList<QWidget *> findWidgets(QWidget *root, const Selector &selector, bool includeInvisible) {
    QList<QWidget *> result;
    QSet<QWidget *> seen;
    if (selector.kind == SelectorKind::root) {
        if (root)
            result.append(root);
        return result;
    }
    if (selector.kind == SelectorKind::window) {
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (matchesWidget(widget, selector))
                result.append(widget);
        }
        return result;
    }
    if (root)
        collectWidgets(root, selector, includeInvisible, result, seen);
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (seen.contains(widget))
            continue;
        collectWidgets(widget, selector, includeInvisible, result, seen);
    }
    return result;
}

QWidget *findWidget(QWidget *root, const Selector &selector, bool includeInvisible, int index = 0) {
    const auto widgets = findWidgets(root, selector, includeInvisible);
    if (index < 0 || index >= widgets.size())
        return nullptr;
    return widgets[index];
}

QWidget *eventWidgetFor(QWidget *target) {
    if (auto *scroll = qobject_cast<QAbstractScrollArea *>(target))
        return scroll->viewport();
    return target;
}

QPoint targetPosition(QWidget *target, QWidget *eventWidget, const QJsonObject &params) {
    QPoint local(target->width() / 2, target->height() / 2);
    if (params.contains(QStringLiteral("x")))
        local.setX(params.value(QStringLiteral("x")).toInt());
    if (params.contains(QStringLiteral("y")))
        local.setY(params.value(QStringLiteral("y")).toInt());
    if (eventWidget == target)
        return local;
    return eventWidget->mapFrom(target, local);
}

Qt::MouseButton mouseButton(const QString &name) {
    const auto lower = name.toLower();
    if (lower == QStringLiteral("right"))
        return Qt::RightButton;
    if (lower == QStringLiteral("middle"))
        return Qt::MiddleButton;
    return Qt::LeftButton;
}

Qt::KeyboardModifiers keyboardModifiers(const QJsonObject &params) {
    Qt::KeyboardModifiers modifiers;
    const auto value = params.value(QStringLiteral("modifiers"));
    QStringList names;
    if (value.isArray()) {
        for (const auto &entry : value.toArray())
            names.append(entry.toString().toLower());
    } else if (value.isString()) {
        names = value.toString().toLower().split(QLatin1Char('+'), Qt::SkipEmptyParts);
    }
    for (const auto &name : names) {
        if (name == QStringLiteral("ctrl") || name == QStringLiteral("control"))
            modifiers |= Qt::ControlModifier;
        else if (name == QStringLiteral("shift"))
            modifiers |= Qt::ShiftModifier;
        else if (name == QStringLiteral("alt"))
            modifiers |= Qt::AltModifier;
        else if (name == QStringLiteral("meta"))
            modifiers |= Qt::MetaModifier;
    }
    return modifiers;
}

Qt::Key keyFromString(const QString &value) {
    QString text = value.trimmed();
    if (text.isEmpty())
        return Qt::Key_unknown;
    bool ok = false;
    const auto numeric = text.toInt(&ok);
    if (ok)
        return static_cast<Qt::Key>(numeric);
    if (text.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        const auto hex = text.mid(2).toInt(&ok, 16);
        if (ok)
            return static_cast<Qt::Key>(hex);
    }
    static const QHash<QString, Qt::Key> named = {
        {QStringLiteral("enter"), Qt::Key_Return},
        {QStringLiteral("return"), Qt::Key_Return},
        {QStringLiteral("escape"), Qt::Key_Escape},
        {QStringLiteral("esc"), Qt::Key_Escape},
        {QStringLiteral("tab"), Qt::Key_Tab},
        {QStringLiteral("space"), Qt::Key_Space},
        {QStringLiteral("backspace"), Qt::Key_Backspace},
        {QStringLiteral("delete"), Qt::Key_Delete},
        {QStringLiteral("left"), Qt::Key_Left},
        {QStringLiteral("right"), Qt::Key_Right},
        {QStringLiteral("up"), Qt::Key_Up},
        {QStringLiteral("down"), Qt::Key_Down},
        {QStringLiteral("home"), Qt::Key_Home},
        {QStringLiteral("end"), Qt::Key_End},
        {QStringLiteral("pageup"), Qt::Key_PageUp},
        {QStringLiteral("pagedown"), Qt::Key_PageDown},
        {QStringLiteral("f1"), Qt::Key_F1},
        {QStringLiteral("f2"), Qt::Key_F2},
        {QStringLiteral("f3"), Qt::Key_F3},
        {QStringLiteral("f4"), Qt::Key_F4},
        {QStringLiteral("f5"), Qt::Key_F5},
        {QStringLiteral("f6"), Qt::Key_F6},
        {QStringLiteral("f7"), Qt::Key_F7},
        {QStringLiteral("f8"), Qt::Key_F8},
        {QStringLiteral("f9"), Qt::Key_F9},
        {QStringLiteral("f10"), Qt::Key_F10},
        {QStringLiteral("f11"), Qt::Key_F11},
        {QStringLiteral("f12"), Qt::Key_F12},
    };
    if (const auto found = named.find(text.toLower()); found != named.end())
        return found.value();
    const auto sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
    if (!sequence.isEmpty())
        return static_cast<Qt::Key>(sequence[0].key());
    return Qt::Key_unknown;
}

QString conditionText(const QJsonObject &params) {
    return params.value(QStringLiteral("condition")).toString(QStringLiteral("exists")).toLower();
}

bool conditionMet(QWidget *widget, const QString &condition, const QString &property, const QJsonValue &value) {
    if (!widget)
        return false;
    if (condition == QStringLiteral("exists"))
        return true;
    if (condition == QStringLiteral("visible"))
        return widget->isVisible();
    if (condition == QStringLiteral("hidden"))
        return !widget->isVisible();
    if (condition == QStringLiteral("enabled"))
        return widget->isEnabled();
    if (condition == QStringLiteral("disabled"))
        return !widget->isEnabled();
    if (condition == QStringLiteral("text"))
        return widgetText(widget) == value.toString();
    if (condition == QStringLiteral("property"))
        return jsonValue(widget->property(property.toUtf8().constData())) == value;
    return false;
}

} // namespace

struct UiTestServer::RecordingState {
    QPointer<QWidget> target;
    QString directory;
    int fps = kDefaultRecordingFps;
    int frameCount = 0;
    int maxFrames = 0;
    QSize frameSize;
    QElapsedTimer clock;
    QTimer timer;
    QList<ClickMarker> clicks;
    QPoint pointerFrom;
    QPoint pointerTo;
    qint64 pointerMoveStart = 0;
    int pointerMoveDuration = 0;
    bool pointerVisible = false;
    bool overlay = true;
    bool active = false;
    qint64 durationMs = 0;
};

UiTestServer::UiTestServer(QWidget *root, UiCommandHandler uiHandler, QObject *parent)
    : QObject(parent), root_(root), uiHandler_(std::move(uiHandler)) {}

UiTestServer::~UiTestServer() { stop(); }

QPoint UiTestServer::recordingPointerPosition(qint64 now) const {
    if (!recording_)
        return {};
    if (!recording_->pointerVisible || recording_->pointerMoveDuration <= 0)
        return recording_->pointerTo;
    const auto progress =
        std::clamp<qreal>(qreal(now - recording_->pointerMoveStart) / recording_->pointerMoveDuration, 0.0, 1.0);
    const auto eased = 1.0 - std::pow(1.0 - progress, 3.0);
    const QPointF from(recording_->pointerFrom);
    const QPointF to(recording_->pointerTo);
    return (from + (to - from) * eased).toPoint();
}

void UiTestServer::moveRecordingPointer(const QPoint &global, int move_ms) {
    if (!recording_)
        return;
    if (!recording_->pointerVisible) {
        recording_->pointerFrom = global;
        recording_->pointerTo = global;
        recording_->pointerMoveDuration = 0;
        recording_->pointerVisible = true;
        return;
    }
    const auto now = recording_->clock.elapsed();
    recording_->pointerFrom = recordingPointerPosition(now);
    recording_->pointerTo = global;
    recording_->pointerMoveStart = now;
    recording_->pointerMoveDuration = std::clamp(move_ms, 0, 2000);
}

void UiTestServer::recordPointerClick(QWidget *widget, const QPoint &position) {
    if (!recording_ || !widget)
        return;
    moveRecordingPointer(widget->mapToGlobal(position), 0);
    recording_->clicks.append({recording_->pointerTo, recording_->clock.elapsed()});
    while (recording_->clicks.size() > 64)
        recording_->clicks.removeFirst();
}

void UiTestServer::captureRecordingFrame() {
    if (!recording_ || !recording_->active)
        return;
    if (recording_->target.isNull()) {
        finishRecording(false);
        return;
    }

    auto *target = recording_->target.data();
    const auto pixmap = target->grab();
    if (pixmap.isNull())
        return;
    QImage image = pixmap.toImage();
    if (image.isNull())
        return;

    const auto now = recording_->clock.elapsed();
    while (!recording_->clicks.isEmpty() && now - recording_->clicks.first().elapsed > kClickOverlayMs)
        recording_->clicks.removeFirst();

    if (recording_->overlay) {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.scale(pixmap.devicePixelRatio(), pixmap.devicePixelRatio());

        const auto targetRect = target->rect();
        for (const auto &click : recording_->clicks) {
            const auto local = target->mapFromGlobal(click.global);
            if (!targetRect.contains(local))
                continue;
            const auto age = std::clamp<qint64>(now - click.elapsed, 0, kClickOverlayMs);
            const auto progress = qreal(age) / qreal(kClickOverlayMs);
            const auto radius = 10.0 + 14.0 * progress;
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(255, 0, 43, int(230.0 * (1.0 - progress) + 20.0)), 3.0));
            painter.drawEllipse(QPointF(local), radius, radius);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 0, 43, int(180.0 * (1.0 - progress) + 30.0)));
            painter.drawEllipse(QPointF(local), 4.0, 4.0);
        }

        if (recording_->pointerVisible) {
            const auto local = target->mapFromGlobal(recordingPointerPosition(now));
            if (targetRect.contains(local)) {
                const QPointF point(local);
                QPainterPath cursor;
                cursor.moveTo(point);
                cursor.lineTo(point + QPointF(0, 19));
                cursor.lineTo(point + QPointF(5, 14));
                cursor.lineTo(point + QPointF(11, 21));
                cursor.lineTo(point + QPointF(14, 19));
                cursor.lineTo(point + QPointF(8, 12));
                cursor.lineTo(point + QPointF(17, 12));
                cursor.closeSubpath();
                painter.setBrush(QColor(255, 255, 255, 235));
                painter.setPen(QPen(QColor(0, 0, 0, 220), 1.5));
                painter.drawPath(cursor);
            }
        }
        painter.end();
    }

    const auto path =
        QDir(recording_->directory)
            .filePath(QStringLiteral("frame-%1.png").arg(recording_->frameCount, 5, 10, QLatin1Char('0')));
    if (!image.save(path, "PNG"))
        return;

    if (recording_->frameCount == 0)
        recording_->frameSize = image.size();
    ++recording_->frameCount;
    if (recording_->maxFrames > 0 && recording_->frameCount >= recording_->maxFrames)
        finishRecording(false);
}

void UiTestServer::finishRecording(bool capture_final_frame) {
    if (!recording_ || !recording_->active)
        return;
    if (capture_final_frame)
        captureRecordingFrame();
    recording_->timer.stop();
    recording_->durationMs = recording_->clock.elapsed();
    recording_->active = false;
}

QJsonObject UiTestServer::recordingResult() const {
    if (!recording_)
        return {};
    QJsonArray framePaths;
    const auto entries =
        QDir(recording_->directory).entryInfoList({QStringLiteral("frame-*.png")}, QDir::Files, QDir::Name);
    for (const auto &entry : entries)
        framePaths.append(entry.absoluteFilePath());
    return QJsonObject{{"directory", recording_->directory},
                       {"frames", int(framePaths.size())},
                       {"frame_paths", framePaths},
                       {"pattern", QStringLiteral("frame-*.png")},
                       {"fps", recording_->fps},
                       {"duration_ms", recording_->durationMs},
                       {"width", recording_->frameSize.width()},
                       {"height", recording_->frameSize.height()},
                       {"overlay", recording_->overlay}};
}

bool UiTestServer::start(quint16 port, const QString &token) {
    stop();
    token_ = token;
    error_.clear();
    server_ = std::make_unique<QWebSocketServer>(QStringLiteral("OpenVLSI UI Test"), QWebSocketServer::NonSecureMode);
    connect(server_.get(), &QWebSocketServer::newConnection, this, [this] { acceptConnection(); });
    if (!server_->listen(QHostAddress::LocalHost, port)) {
        error_ = server_->errorString();
        server_.reset();
        return false;
    }
    return true;
}

bool UiTestServer::startStdio() {
    stop();
    token_.clear();
    error_.clear();
#ifdef Q_OS_UNIX
    stdioBuffer_.clear();
    stdinNotifier_ = std::make_unique<QSocketNotifier>(STDIN_FILENO, QSocketNotifier::Read);
    connect(stdinNotifier_.get(), &QSocketNotifier::activated, this,
            [this](qintptr, QSocketNotifier::Type) { handleStdioInput(); });
    return true;
#else
    error_ = QStringLiteral("stdio transport is available only on Unix-like platforms");
    return false;
#endif
}

void UiTestServer::stop() {
    if (stdinNotifier_) {
        stdinNotifier_->setEnabled(false);
        stdinNotifier_.reset();
    }
    stdioBuffer_.clear();
    if (recording_) {
        recording_->timer.stop();
        recording_.reset();
    }
    // close() can emit disconnected synchronously, which mutates clients_.
    const auto clients = clients_;
    clients_.clear();
    for (auto *socket : clients) {
        QObject::disconnect(socket, nullptr, this, nullptr);
        socket->close();
        socket->deleteLater();
    }
    if (server_) {
        server_->close();
        server_.reset();
    }
}

quint16 UiTestServer::port() const { return server_ ? server_->serverPort() : 0; }

QString UiTestServer::errorString() const { return error_; }

void UiTestServer::acceptConnection() {
    while (server_ && server_->hasPendingConnections()) {
        auto *socket = server_->nextPendingConnection();
        if (!socket)
            continue;
        if (!token_.isEmpty()) {
            const auto query = QUrlQuery(socket->requestUrl());
            if (query.queryItemValue(QStringLiteral("token")) != token_) {
                socket->close(QWebSocketProtocol::CloseCodePolicyViolated, QStringLiteral("invalid token"));
                socket->deleteLater();
                continue;
            }
        }
        clients_.insert(socket);
        connect(socket, &QWebSocket::textMessageReceived, this,
                [this, socket](const QString &message) { handleMessage(socket, message); });
        connect(socket, &QWebSocket::disconnected, this, [this, socket] {
            clients_.remove(socket);
            socket->deleteLater();
        });
    }
}

void UiTestServer::handleMessage(QWebSocket *socket, const QString &message) {
    const auto envelope = processMessage(message);
    if (socket)
        socket->sendTextMessage(QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
}

void UiTestServer::handleStdioInput() {
#ifdef Q_OS_UNIX
    char buffer[65536];
    const auto bytesRead = ::read(STDIN_FILENO, buffer, sizeof(buffer));
    if (bytesRead <= 0) {
        if (bytesRead == 0 && stdinNotifier_)
            stdinNotifier_->setEnabled(false);
        return;
    }
    stdioBuffer_.append(buffer, static_cast<qsizetype>(bytesRead));
    qsizetype newline = -1;
    while ((newline = stdioBuffer_.indexOf('\n')) >= 0) {
        const auto request = QString::fromUtf8(stdioBuffer_.constData(), newline);
        stdioBuffer_.remove(0, newline + 1);
        const auto envelope = processMessage(request);
        auto response = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
        response.append('\n');
        qsizetype offset = 0;
        while (offset < response.size()) {
            const auto written =
                ::write(STDOUT_FILENO, response.constData() + offset, static_cast<size_t>(response.size() - offset));
            if (written < 0 && errno == EINTR)
                continue;
            if (written <= 0)
                return;
            offset += static_cast<qsizetype>(written);
        }
    }
#endif
}

QJsonObject UiTestServer::processMessage(const QString &message) {
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(message.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return sendResponse(nullptr, {},
                            errorResult(QStringLiteral("Invalid JSON message"), QStringLiteral("ui.protocol")));
    }
    const auto request = document.object();
    const auto id = request.value(QStringLiteral("id"));
    const auto command = request.value(QStringLiteral("command")).toString();
    const auto params = request.value(QStringLiteral("params")).toObject();
    if (command.isEmpty()) {
        return sendResponse(nullptr, id, errorResult(QStringLiteral("Missing command"), QStringLiteral("ui.protocol")));
    }
    return sendResponse(nullptr, id, dispatch(command, params));
}

QJsonObject UiTestServer::sendResponse(QWebSocket *socket, const QJsonValue &id, const QJsonObject &response) {
    QJsonObject envelope;
    if (!id.isNull() && !id.isUndefined())
        envelope.insert(QStringLiteral("id"), id);
    const auto ok = response.value(QStringLiteral("ok")).toBool();
    envelope.insert(QStringLiteral("ok"), ok);
    if (ok)
        envelope.insert(QStringLiteral("result"), response.value(QStringLiteral("result")));
    else
        envelope.insert(QStringLiteral("error"), response.value(QStringLiteral("error")));
    if (socket)
        socket->sendTextMessage(QString::fromUtf8(QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
    return envelope;
}

QJsonObject UiTestServer::dispatch(const QString &command, const QJsonObject &params) {
    const auto targetSelector =
        params.value(QStringLiteral("selector")).toString(params.value(QStringLiteral("target")).toString());
    const auto selector = parseSelector(targetSelector);
    const auto includeInvisible = params.value(QStringLiteral("include_invisible")).toBool(true);
    const auto targetIndex = params.value(QStringLiteral("index")).toInt(0);

    if (command == QStringLiteral("ping")) {
        return QJsonObject{{"ok", true},
                           {"result", QJsonObject{{"name", QStringLiteral("openvlsi-ui-test")},
                                                  {"version", QCoreApplication::applicationVersion()}}}};
    }

    if (command == QStringLiteral("quit")) {
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"quitting", true}}}};
    }

    if (command == QStringLiteral("tree")) {
        auto *widget = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!widget)
            return errorResult(QStringLiteral("Target not found"));
        const auto depth = params.value(QStringLiteral("depth")).toInt(3);
        return QJsonObject{{"ok", true},
                           {"result", QJsonObject{{"widget", describeWidget(widget, depth, includeInvisible)}}}};
    }

    if (command == QStringLiteral("find")) {
        if (targetSelector.isEmpty())
            return errorResult(QStringLiteral("find requires a selector"));
        const auto widgets = findWidgets(root_, selector, includeInvisible);
        const auto limit = std::max(1, params.value(QStringLiteral("limit")).toInt(50));
        const auto depth = params.value(QStringLiteral("depth")).toInt(0);
        QJsonArray matches;
        for (int index = 0; index < widgets.size() && index < limit; ++index)
            matches.append(describeWidget(widgets[index], depth, includeInvisible));
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"count", widgets.size()}, {"widgets", matches}}}};
    }

    if (command == QStringLiteral("describe")) {
        auto *widget = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!widget)
            return errorResult(QStringLiteral("Target not found"));
        const auto depth = params.value(QStringLiteral("depth")).toInt(0);
        return QJsonObject{{"ok", true}, {"result", describeWidget(widget, depth, includeInvisible)}};
    }

    if (command == QStringLiteral("screenshot")) {
        auto *widget = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!widget)
            return errorResult(QStringLiteral("Target not found"));
        const auto pixmap = widget->grab();
        if (pixmap.isNull())
            return errorResult(QStringLiteral("Failed to capture widget"));
        const auto format = params.value(QStringLiteral("format")).toString(QStringLiteral("PNG")).toUpper();
        const auto path = params.value(QStringLiteral("path")).toString();
        if (!path.isEmpty()) {
            if (!pixmap.save(path, format.toUtf8().constData()))
                return errorResult(QStringLiteral("Failed to save screenshot to %1").arg(path));
            return QJsonObject{{"ok", true},
                               {"result", QJsonObject{{"path", path},
                                                      {"width", pixmap.width()},
                                                      {"height", pixmap.height()},
                                                      {"format", format}}}};
        }
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        pixmap.save(&buffer, format.toUtf8().constData());
        return QJsonObject{{"ok", true},
                           {"result", QJsonObject{{"width", pixmap.width()},
                                                  {"height", pixmap.height()},
                                                  {"format", format},
                                                  {"screenshot", QString::fromLatin1(bytes.toBase64())}}}};
    }

    if (command == QStringLiteral("record.start")) {
        if (recording_)
            return errorResult(QStringLiteral("A recording is already active or finished; call record.stop first"),
                               QStringLiteral("ui.recording"));
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        const auto fps =
            std::clamp(params.value(QStringLiteral("fps")).toInt(kDefaultRecordingFps), 1, kMaxRecordingFps);
        const auto maxDuration = std::clamp(params.value(QStringLiteral("max_duration_ms")).toInt(kDefaultRecordingMs),
                                            200, kMaxRecordingMs);
        auto directory = params.value(QStringLiteral("path")).toString();
        if (directory.isEmpty()) {
            directory = QDir::tempPath() + QStringLiteral("/openvlsi-record-") +
                        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
        }
        QDir output(directory);
        if (!output.exists() && !QDir().mkpath(output.absolutePath()))
            return errorResult(QStringLiteral("Cannot create recording directory %1").arg(directory),
                               QStringLiteral("ui.recording"));
        for (const auto &entry : output.entryList({QStringLiteral("frame-*.png")}, QDir::Files))
            output.remove(entry);

        auto state = std::make_unique<RecordingState>();
        state->target = target;
        state->directory = output.absolutePath();
        state->fps = fps;
        state->maxFrames = std::max(2, fps * maxDuration / 1000);
        state->overlay = params.value(QStringLiteral("overlay")).toBool(true);
        state->active = true;
        state->timer.setTimerType(Qt::PreciseTimer);
        state->timer.setInterval(std::max(20, 1000 / fps));
        state->clock.start();
        recording_ = std::move(state);
        connect(&recording_->timer, &QTimer::timeout, this, [this] { captureRecordingFrame(); });
        captureRecordingFrame();
        if (recording_ && recording_->active)
            recording_->timer.start();
        return QJsonObject{
            {"ok", true},
            {"result", QJsonObject{{"directory", recording_ ? recording_->directory : output.absolutePath()},
                                   {"fps", fps},
                                   {"max_frames", recording_ ? recording_->maxFrames : 0},
                                   {"width", target->width()},
                                   {"height", target->height()},
                                   {"overlay", recording_ ? recording_->overlay : true}}}};
    }

    if (command == QStringLiteral("record.stop")) {
        if (!recording_)
            return errorResult(QStringLiteral("No recording is active or finished"), QStringLiteral("ui.recording"));
        if (recording_->active)
            finishRecording(true);
        auto result = recordingResult();
        recording_.reset();
        result.insert(QStringLiteral("active"), false);
        return QJsonObject{{"ok", true}, {"result", result}};
    }

    if (command == QStringLiteral("record.status")) {
        if (!recording_)
            return QJsonObject{{"ok", true},
                               {"result", QJsonObject{{"active", false}, {"frames", 0}, {"elapsed_ms", 0}}}};
        auto result = recordingResult();
        result.insert(QStringLiteral("active"), recording_->active);
        result.insert(QStringLiteral("elapsed_ms"), recording_->clock.elapsed());
        return QJsonObject{{"ok", true}, {"result", result}};
    }

    if (command == QStringLiteral("pointer")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        auto *eventWidget = eventWidgetFor(target);
        const auto position = targetPosition(target, eventWidget, params);
        const auto global = eventWidget->mapToGlobal(position);
        const auto visible = params.value(QStringLiteral("visible")).toBool(true);
        if (recording_) {
            if (!visible) {
                recording_->pointerVisible = false;
            } else {
                const auto wasVisible = recording_->pointerVisible;
                const auto moveMs = params.value(QStringLiteral("move_ms")).toInt(recording_->active ? 250 : 0);
                moveRecordingPointer(global, moveMs);
                if (recording_->active && wasVisible && moveMs > 0)
                    QTest::qWait(moveMs);
            }
        }
        return QJsonObject{{"ok", true},
                           {"result", QJsonObject{{"x", position.x()}, {"y", position.y()}, {"visible", visible}}}};
    }

    if (command == QStringLiteral("click") || command == QStringLiteral("double_click") ||
        command == QStringLiteral("right_click")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        if (!target->isVisible())
            return errorResult(QStringLiteral("Target is not visible"));
        auto *eventWidget = eventWidgetFor(target);
        const auto position = targetPosition(target, eventWidget, params);
        const auto modifiers = keyboardModifiers(params);
        if (recording_ && recording_->active) {
            const auto wasVisible = recording_->pointerVisible;
            const auto moveMs = params.value(QStringLiteral("move_ms")).toInt(250);
            moveRecordingPointer(eventWidget->mapToGlobal(position), moveMs);
            if (wasVisible && moveMs > 0)
                QTest::qWait(moveMs);
        }
        if (command == QStringLiteral("double_click")) {
            QTest::mouseDClick(eventWidget, Qt::LeftButton, modifiers, position);
        } else if (command == QStringLiteral("right_click")) {
            QTest::mouseClick(eventWidget, Qt::RightButton, modifiers, position);
        } else {
            const auto button = mouseButton(params.value(QStringLiteral("button")).toString(QStringLiteral("left")));
            const bool center = !params.contains(QStringLiteral("x")) && !params.contains(QStringLiteral("y"));
            if (button == Qt::LeftButton && center) {
                if (auto *abstractButton = qobject_cast<QAbstractButton *>(target)) {
                    recordPointerClick(eventWidget, position);
                    abstractButton->click();
                    return QJsonObject{{"ok", true}, {"result", QJsonObject{{"clicked", true}, {"native", true}}}};
                }
            }
            QTest::mouseClick(eventWidget, button, modifiers, position);
        }
        recordPointerClick(eventWidget, position);
        return QJsonObject{{"ok", true},
                           {"result", QJsonObject{{"clicked", true}, {"x", position.x()}, {"y", position.y()}}}};
    }

    if (command == QStringLiteral("wheel")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        if (!target->isVisible())
            return errorResult(QStringLiteral("Target is not visible"));
        auto *eventWidget = eventWidgetFor(target);
        const auto position = targetPosition(target, eventWidget, params);
        const auto delta = params.value(QStringLiteral("delta")).toInt(120);
        const auto modifiers = keyboardModifiers(params);
        if (recording_ && recording_->active) {
            const auto wasVisible = recording_->pointerVisible;
            const auto moveMs = params.value(QStringLiteral("move_ms")).toInt(250);
            moveRecordingPointer(eventWidget->mapToGlobal(position), moveMs);
            if (wasVisible && moveMs > 0)
                QTest::qWait(moveMs);
        }
        QWheelEvent event(QPointF(position), QPointF(eventWidget->mapToGlobal(position)), QPoint(), QPoint(0, delta),
                          Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
        QApplication::sendEvent(eventWidget, &event);
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"delta", delta}}}};
    }

    if (command == QStringLiteral("type")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        if (!target->isVisible())
            return errorResult(QStringLiteral("Target is not visible"));
        target->setFocus(Qt::OtherFocusReason);
        auto *eventWidget = eventWidgetFor(target);
        if (params.value(QStringLiteral("clear")).toBool(false)) {
            if (auto *line = qobject_cast<QLineEdit *>(target))
                line->clear();
            else if (auto *text = qobject_cast<QTextEdit *>(target))
                text->clear();
            else if (auto *text = qobject_cast<QPlainTextEdit *>(target))
                text->clear();
        }
        QTest::keyClicks(eventWidget, params.value(QStringLiteral("text")).toString(), keyboardModifiers(params));
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"typed", true}}}};
    }

    if (command == QStringLiteral("key")) {
        auto *target = targetSelector.isEmpty() ? QApplication::focusWidget()
                                                : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        auto *eventWidget = eventWidgetFor(target);
        const auto key = keyFromString(params.value(QStringLiteral("key")).toString());
        if (key == Qt::Key_unknown)
            return errorResult(QStringLiteral("Unknown key"));
        QTest::keyClick(eventWidget, key, keyboardModifiers(params));
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"key", static_cast<int>(key)}}}};
    }

    if (command == QStringLiteral("property")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        const auto name = params.value(QStringLiteral("name")).toString();
        if (name == QStringLiteral("text"))
            return QJsonObject{{"ok", true},
                               {"result", QJsonObject{{"name", name}, {"value", truncated(widgetText(target))}}}};
        return QJsonObject{
            {"ok", true},
            {"result", QJsonObject{{"name", name}, {"value", jsonValue(target->property(name.toUtf8().constData()))}}}};
    }

    if (command == QStringLiteral("set_property")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        const auto name = params.value(QStringLiteral("name")).toString();
        const auto value = params.value(QStringLiteral("value"));
        bool applied = false;
        const auto index = target->metaObject()->indexOfProperty(name.toUtf8().constData());
        if (index >= 0) {
            const auto property = target->metaObject()->property(index);
            if (property.isWritable())
                applied = property.write(target, value.toVariant());
        }
        if (!applied) {
            if (name == QStringLiteral("text")) {
                if (auto *line = qobject_cast<QLineEdit *>(target)) {
                    line->setText(value.toString());
                    applied = true;
                } else if (auto *text = qobject_cast<QTextEdit *>(target)) {
                    text->setPlainText(value.toString());
                    applied = true;
                } else if (auto *text = qobject_cast<QPlainTextEdit *>(target)) {
                    text->setPlainText(value.toString());
                    applied = true;
                } else if (auto *button = qobject_cast<QAbstractButton *>(target)) {
                    button->setText(value.toString());
                    applied = true;
                } else if (auto *label = qobject_cast<QLabel *>(target)) {
                    label->setText(value.toString());
                    applied = true;
                }
            } else if (name == QStringLiteral("checked")) {
                if (auto *button = qobject_cast<QAbstractButton *>(target)) {
                    button->setChecked(value.toBool());
                    applied = true;
                }
            } else if (name == QStringLiteral("currentIndex")) {
                if (auto *tabs = qobject_cast<QTabWidget *>(target)) {
                    tabs->setCurrentIndex(value.toInt());
                    applied = true;
                } else if (auto *combo = qobject_cast<QComboBox *>(target)) {
                    combo->setCurrentIndex(value.toInt());
                    applied = true;
                }
            }
        }
        if (!applied)
            return errorResult(QStringLiteral("Property '%1' is not writable").arg(name));
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"name", name}, {"value", value}}}};
    }

    if (command == QStringLiteral("wait")) {
        const auto timeout = std::max(0, params.value(QStringLiteral("timeout_ms")).toInt(5000));
        const auto condition = conditionText(params);
        const auto property = params.value(QStringLiteral("property")).toString();
        const auto value = params.value(QStringLiteral("value"));
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() <= timeout) {
            auto *widget =
                targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
            if (conditionMet(widget, condition, property, value)) {
                return QJsonObject{{"ok", true},
                                   {"result", QJsonObject{{"matched", true}, {"elapsed_ms", timer.elapsed()}}}};
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QTest::qWait(20);
        }
        return errorResult(QStringLiteral("Timed out waiting for %1").arg(condition), QStringLiteral("ui.timeout"));
    }

    if (command == QStringLiteral("wait_idle")) {
        const auto settle = std::clamp(params.value(QStringLiteral("settle_ms")).toInt(50), 0, 5000);
        QElapsedTimer timer;
        timer.start();
        QTest::qWait(settle);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        return QJsonObject{{"ok", true}, {"result", QJsonObject{{"idle", true}, {"elapsed_ms", timer.elapsed()}}}};
    }

    if (command == QStringLiteral("actions") || command == QStringLiteral("trigger")) {
        auto *target = targetSelector.isEmpty() ? root_ : findWidget(root_, selector, includeInvisible, targetIndex);
        if (!target)
            return errorResult(QStringLiteral("Target not found"));
        QList<QAction *> actions = target->actions();
        for (auto *action : target->findChildren<QAction *>()) {
            if (!actions.contains(action))
                actions.append(action);
        }
        if (command == QStringLiteral("actions")) {
            QJsonArray result;
            for (auto *action : actions)
                result.append(describeAction(action));
            return QJsonObject{{"ok", true}, {"result", QJsonObject{{"actions", result}}}};
        }
        const auto name = params.value(QStringLiteral("action")).toString();
        for (auto *action : actions) {
            const auto text = QString(action->text()).remove(QLatin1Char('&'));
            if (text == name || action->objectName() == name) {
                QTimer::singleShot(0, action, [action] {
                    if (action->isEnabled())
                        action->trigger();
                });
                return QJsonObject{{"ok", true}, {"result", QJsonObject{{"scheduled", true}, {"action", name}}}};
            }
        }
        return errorResult(QStringLiteral("Action not found"));
    }

    if (command == QStringLiteral("ui")) {
        if (!uiHandler_)
            return errorResult(QStringLiteral("No application UI handler registered"));
        const auto subcommand = params.value(QStringLiteral("command")).toString();
        if (subcommand.isEmpty())
            return errorResult(QStringLiteral("Missing ui command"));
        const auto result = uiHandler_(subcommand, params);
        if (result.contains(QStringLiteral("error")))
            return QJsonObject{{"ok", false}, {"error", result.value(QStringLiteral("error"))}};
        return QJsonObject{{"ok", true}, {"result", result}};
    }

    return errorResult(QStringLiteral("Unknown command '%1'").arg(command), QStringLiteral("ui.unknown_command"));
}
