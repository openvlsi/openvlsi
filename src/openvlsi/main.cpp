#include "app_window.hpp"

#include "appearance.hpp"
#include "openvlsilib/core.hpp"
#ifdef OPENVLSI_HAVE_UI_TEST_SERVER
#include "ui_test_server.hpp"
#endif

#include <QApplication>
#include <QJsonObject>
#include <QString>

#include <cstdio>
#include <memory>
#include <string>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("OpenVLSI"));
    app.setApplicationName(QStringLiteral("OpenVLSI"));
    app.setApplicationVersion(QString::fromStdString(openvlsi::version()));
    QApplication::setStyle(openvlsi::createAppStyle());
    const auto appearance = openvlsi::loadAppearanceMode();
    openvlsi::applyAppearance(appearance);

    QString projectPath;
    bool uiTestRequested = false;
    bool uiTestStdio = false;
    quint16 uiTestPort = 0;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--project" && index + 1 < argc) {
            projectPath = QString::fromLocal8Bit(argv[++index]);
        } else if (argument == "--ui-test-port" && index + 1 < argc) {
            uiTestRequested = true;
            bool ok = false;
            const auto port = QString::fromLatin1(argv[++index]).toUShort(&ok);
            if (ok)
                uiTestPort = port;
        } else if (argument == "--ui-test-stdio") {
            uiTestRequested = true;
            uiTestStdio = true;
        }
    }
    if (!uiTestRequested) {
        bool ok = false;
        const auto port = qEnvironmentVariableIntValue("OPENVLSI_UI_TEST_PORT", &ok);
        if (ok) {
            uiTestRequested = true;
            if (port > 0 && port <= 65535)
                uiTestPort = static_cast<quint16>(port);
        }
    }

    auto window = createAppWindow(appearance);
    if (!projectPath.isEmpty()) {
        try {
            if (!window->setProject(openvlsi::Project::load(projectPath.toStdString())))
                return 0;
            window->setProjectPath(projectPath);
        } catch (const openvlsi::ProjectError &error) {
            std::fprintf(stderr, "Unable to load project: %s\n", error.what());
            window->showMessage(QStringLiteral("Unable to load project"));
        }
    }
    window->resize(1440, 900);
    window->show();

#ifdef OPENVLSI_HAVE_UI_TEST_SERVER
    std::unique_ptr<UiTestServer> uiTestServer;
    if (uiTestRequested) {
        uiTestServer = std::make_unique<UiTestServer>(window->widget(),
                                                      [&window](const QString &command, const QJsonObject &params) {
                                                          return window->handleUiCommand(command, params);
                                                      });
        const auto started = uiTestStdio
                                 ? uiTestServer->startStdio()
                                 : uiTestServer->start(uiTestPort, qEnvironmentVariable("OPENVLSI_UI_TEST_TOKEN"));
        if (!started) {
            std::fprintf(stderr, "UI test server failed: %s\n", qPrintable(uiTestServer->errorString()));
            return 1;
        }
        if (uiTestStdio)
            std::printf("OPENVLSI_UI_TEST_READY stdio\n");
        else
            std::printf("OPENVLSI_UI_TEST_READY %u\n", uiTestServer->port());
        std::fflush(stdout);
    }
#else
    if (uiTestRequested)
        std::fprintf(stderr, "UI test server is not available in this build\n");
#endif

    return app.exec();
}
