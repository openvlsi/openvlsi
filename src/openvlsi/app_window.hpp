#pragma once

#include "appearance.hpp"
#include "openvlsilib/core.hpp"

#include <QJsonObject>

#include <memory>

class QString;
class QWidget;

class AppWindow {
  public:
    virtual ~AppWindow() = default;
    virtual bool setProject(openvlsi::Project project) = 0;
    virtual void setProjectPath(const QString &path) = 0;
    virtual void show() = 0;
    virtual void resize(int width, int height) = 0;
    virtual void showMessage(const QString &message) = 0;

    // Test hooks used by the optional in-process UI test server. The server is
    // only started with --ui-test-port and is not part of the normal UI.
    virtual QWidget *widget() = 0;
    virtual QJsonObject handleUiCommand(const QString &command, const QJsonObject &params) = 0;
};

std::unique_ptr<AppWindow> createAppWindow(openvlsi::AppearanceMode appearance, bool startInWorkspace = false);
