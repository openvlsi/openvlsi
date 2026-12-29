#include "app_window.hpp"

#include "appearance.hpp"
#include "openvlsilib/core.hpp"
#include "tracy.hpp"
#ifdef OPENVLSI_HAVE_UI_TEST_SERVER
#include "ui_test_server.hpp"
#endif

#include <QApplication>
#include <QJsonObject>
#include <QString>

#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <thread>

int main(int argc, char **argv) {
    OPENVLSI_TRACY_ZONE("openvlsi/main");
#ifdef OPENVLSI_ENABLE_TRACY
    if (qEnvironmentVariableIsSet("OPENVLSI_TRACY_WAIT_CONNECT")) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (!TracyIsConnected && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
#endif
    std::unique_ptr<QApplication> appPtr;
    {
        OPENVLSI_TRACY_ZONE("startup/QApplication");
        appPtr = std::make_unique<QApplication>(argc, argv);
    }
    auto &app = *appPtr;
    openvlsi::AppearanceMode appearance = openvlsi::AppearanceMode::System;
    {
        OPENVLSI_TRACY_ZONE("startup/appearance");
        app.setOrganizationName(QStringLiteral("OpenVLSI"));
        app.setApplicationName(QStringLiteral("OpenVLSI"));
        app.setApplicationVersion(QString::fromStdString(openvlsi::version()));
        QApplication::setStyle(openvlsi::createAppStyle());
        appearance = openvlsi::loadAppearanceMode();
        openvlsi::applyAppearance(appearance);
    }

    QString projectPath;
    bool uiTestRequested = false;
    bool uiTestStdio = false;
    quint16 uiTestPort = 0;
    {
        OPENVLSI_TRACY_ZONE("startup/args");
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
    }

    std::unique_ptr<AppWindow> window;
    if (!projectPath.isEmpty()) {
        std::optional<openvlsi::Project> project;
        {
            OPENVLSI_TRACY_ZONE("startup/loadProject");
            try {
                project.emplace(openvlsi::Project::load(projectPath.toStdString()));
            } catch (const openvlsi::ProjectError &error) {
                std::fprintf(stderr, "Unable to load project: %s\n", error.what());
            }
        }
        if (project) {
            {
                OPENVLSI_TRACY_ZONE("startup/createWindow");
                window = createAppWindow(appearance, true);
            }
            {
                OPENVLSI_TRACY_ZONE("startup/setProject");
                if (!window->setProject(std::move(*project)))
                    return 0;
                window->setProjectPath(projectPath);
            }
        }
    }
    if (!window) {
        {
            OPENVLSI_TRACY_ZONE("startup/createWindow");
            window = createAppWindow(appearance);
        }
        if (!projectPath.isEmpty())
            window->showMessage(QStringLiteral("Unable to load project"));
    }
    {
        OPENVLSI_TRACY_ZONE("startup/showWindow");
        window->resize(1440, 900);
        window->show();
    }

#ifdef OPENVLSI_HAVE_UI_TEST_SERVER
    std::unique_ptr<UiTestServer> uiTestServer;
    if (uiTestRequested) {
        OPENVLSI_TRACY_ZONE("startup/uiTestServer");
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
        OPENVLSI_TRACY_FRAME();
    }
#else
    if (uiTestRequested)
        std::fprintf(stderr, "UI test server is not available in this build\n");
#endif

    return app.exec();
}
