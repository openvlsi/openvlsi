#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QPoint>
#include <QSet>
#include <QSocketNotifier>
#include <QString>

#include <functional>
#include <memory>

class QWebSocket;
class QWebSocketServer;
class QWidget;

// In-process JSON/WebSocket automation server used by the headless UI tests.
//
// The server is intentionally self-contained: it exposes a generic widget
// tree, selector-based input/property commands and an application hook for
// canvas/project-specific commands. It is disabled unless the application is
// started with --ui-test-port, --ui-test-stdio, or OPENVLSI_UI_TEST_PORT.
class UiTestServer : public QObject {
  public:
    using UiCommandHandler = std::function<QJsonObject(const QString &, const QJsonObject &)>;

    UiTestServer(QWidget *root, UiCommandHandler uiHandler, QObject *parent = nullptr);
    ~UiTestServer() override;

    bool start(quint16 port, const QString &token = {});
    bool startStdio();
    void stop();
    quint16 port() const;
    QString errorString() const;

  private:
    struct RecordingState;

    void acceptConnection();
    void handleMessage(QWebSocket *socket, const QString &message);
    void handleStdioInput();
    QJsonObject processMessage(const QString &message);
    QJsonObject dispatch(const QString &command, const QJsonObject &params);
    QJsonObject sendResponse(QWebSocket *socket, const QJsonValue &id, const QJsonObject &response);

    void moveRecordingPointer(const QPoint &global, int move_ms);
    QPoint recordingPointerPosition(qint64 now) const;
    void recordPointerClick(QWidget *widget, const QPoint &position);
    void captureRecordingFrame();
    void finishRecording(bool capture_final_frame = true);
    QJsonObject recordingResult() const;

    QWidget *root_ = nullptr;
    UiCommandHandler uiHandler_;
    std::unique_ptr<QWebSocketServer> server_;
    std::unique_ptr<QSocketNotifier> stdinNotifier_;
    QSet<QWebSocket *> clients_;
    QByteArray stdioBuffer_;
    QString token_;
    QString error_;
    std::unique_ptr<RecordingState> recording_;
};
