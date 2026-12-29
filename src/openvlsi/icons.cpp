#include "icons.hpp"

#include "ui_colors.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QRectF>
#include <QSvgRenderer>

#include <filesystem>
#include <vector>

namespace openvlsi {
namespace {
std::filesystem::path iconDirectory() {
    const auto appDir = QCoreApplication::applicationDirPath().toStdString();
    const std::vector<std::filesystem::path> candidates = {
        std::filesystem::path(appDir) / "icons" / "lucide",
        std::filesystem::path(appDir) / "assets" / "icons" / "lucide",
        std::filesystem::path(appDir) / ".." / "share" / "openvlsi" / "assets" / "icons" / "lucide",
        std::filesystem::path(appDir) / ".." / "Resources" / "assets" / "icons" / "lucide",
        std::filesystem::path(appDir) / ".." / ".." / ".." / ".." / "assets" / "icons" / "lucide",
#ifdef OPENVLSI_SOURCE_DIR
        std::filesystem::path(OPENVLSI_SOURCE_DIR) / "assets" / "icons" / "lucide",
#endif
        std::filesystem::path("assets") / "icons" / "lucide",
        std::filesystem::path("/usr/share/openvlsi/icons/lucide"),
    };
    for (const auto &candidate : candidates) {
        std::error_code status;
        if (std::filesystem::is_directory(candidate, status) && !status)
            return candidate;
    }
    return {};
}

QByteArray iconSource(const QString &name) {
    static QHash<QString, QByteArray> cache;
    if (const auto cached = cache.find(name); cached != cache.end())
        return cached.value();

    QByteArray source;
    const auto directory = iconDirectory();
    if (!directory.empty()) {
        const auto path = directory / (name.toStdString() + ".svg");
        QFile file(QString::fromStdString(path.string()));
        if (file.open(QIODevice::ReadOnly))
            source = file.readAll();
    }
    cache.insert(name, source);
    return source;
}

std::filesystem::path tabIconDirectory() {
    const auto appDir = QCoreApplication::applicationDirPath().toStdString();
    const std::vector<std::filesystem::path> candidates = {
        std::filesystem::path(appDir) / "icons" / "tabs",
        std::filesystem::path(appDir) / "assets" / "icons" / "tabs",
        std::filesystem::path(appDir) / ".." / "share" / "openvlsi" / "assets" / "icons" / "tabs",
        std::filesystem::path(appDir) / ".." / "Resources" / "assets" / "icons" / "tabs",
        std::filesystem::path(appDir) / ".." / ".." / ".." / ".." / "assets" / "icons" / "tabs",
#ifdef OPENVLSI_SOURCE_DIR
        std::filesystem::path(OPENVLSI_SOURCE_DIR) / "assets" / "icons" / "tabs",
#endif
        std::filesystem::path("assets") / "icons" / "tabs",
        std::filesystem::path("/usr/share/openvlsi/icons/tabs"),
    };
    for (const auto &candidate : candidates) {
        std::error_code status;
        if (std::filesystem::is_directory(candidate, status) && !status)
            return candidate;
    }
    return {};
}

QByteArray tabIconSource(const QString &name) {
    static QHash<QString, QByteArray> cache;
    if (const auto cached = cache.find(name); cached != cache.end())
        return cached.value();

    QByteArray source;
    const auto directory = tabIconDirectory();
    if (!directory.empty()) {
        const auto path = directory / (name.toStdString() + ".svg");
        QFile file(QString::fromStdString(path.string()));
        if (file.open(QIODevice::ReadOnly))
            source = file.readAll();
    }
    cache.insert(name, source);
    return source;
}

QByteArray logoArtwork(const char *fileName) {
    const auto appDir = QCoreApplication::applicationDirPath().toStdString();
    const std::vector<std::filesystem::path> candidates = {
        std::filesystem::path(appDir) / fileName,
        std::filesystem::path(appDir) / "assets" / fileName,
        std::filesystem::path(appDir) / ".." / "share" / "openvlsi" / "assets" / fileName,
        std::filesystem::path(appDir) / ".." / "Resources" / "assets" / fileName,
        std::filesystem::path(appDir) / ".." / ".." / ".." / ".." / "assets" / fileName,
#ifdef OPENVLSI_SOURCE_DIR
        std::filesystem::path(OPENVLSI_SOURCE_DIR) / "assets" / fileName,
#endif
        std::filesystem::path("assets") / fileName,
        std::filesystem::path("/usr/share/openvlsi") / fileName,
    };
    for (const auto &candidate : candidates) {
        std::error_code status;
        if (!std::filesystem::is_regular_file(candidate, status) || status)
            continue;
        QFile file(QString::fromStdString(candidate.string()));
        if (file.open(QIODevice::ReadOnly))
            return file.readAll();
    }
    return {};
}

QPixmap renderIcon(const QByteArray &source, const QColor &color, int size) {
    auto colored = source;
    colored.replace("currentColor", color.name(QColor::HexRgb).toUtf8());

    const int pixelSize = size * 2;
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.fill(Qt::transparent);
    QSvgRenderer renderer(colored);
    if (renderer.isValid()) {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        renderer.render(&painter, QRectF(0.0, 0.0, pixelSize, pixelSize));
    }
    pixmap.setDevicePixelRatio(2.0);
    return pixmap;
}

QIcon buildIcon(const QByteArray &source, int size) {
    QIcon icon;
    icon.addPixmap(renderIcon(source, uiColor(UiColor::Text1), size), QIcon::Normal, QIcon::Off);
    icon.addPixmap(renderIcon(source, uiColor(UiColor::TextOnAccent), size), QIcon::Normal, QIcon::On);
    icon.addPixmap(renderIcon(source, uiColor(UiColor::Text2), size), QIcon::Disabled, QIcon::Off);
    icon.addPixmap(renderIcon(source, uiColor(UiColor::Text2), size), QIcon::Disabled, QIcon::On);
    return icon;
}
} // namespace

namespace {
QPixmap renderArtworkIcon(const QByteArray &source, const QColor &color, int size) {
    const int pixelSize = size * 2;
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.fill(Qt::transparent);
    QSvgRenderer renderer(source);
    if (renderer.isValid()) {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        QRectF target(0.0, 0.0, pixelSize, pixelSize);
        const auto bounds = renderer.defaultSize();
        if (bounds.isValid() && !bounds.isEmpty()) {
            const auto scaled = bounds.scaled(QSize(pixelSize, pixelSize), Qt::KeepAspectRatio);
            target = QRectF((pixelSize - scaled.width()) / 2.0, (pixelSize - scaled.height()) / 2.0, scaled.width(),
                            scaled.height());
        }
        renderer.render(&painter, target);
        // Symbol artwork is authored in black; tint it with the palette colour so
        // the icon stays visible in dark and light themes.
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(QRectF(0.0, 0.0, pixelSize, pixelSize), color);
    }
    pixmap.setDevicePixelRatio(2.0);
    return pixmap;
}
} // namespace

QIcon symbolArtworkIcon(const QByteArray &svg, int size) {
    QIcon icon;
    icon.addPixmap(renderArtworkIcon(svg, uiColor(UiColor::Text1), size), QIcon::Normal, QIcon::Off);
    icon.addPixmap(renderArtworkIcon(svg, uiColor(UiColor::TextOnAccent), size), QIcon::Selected, QIcon::Off);
    icon.addPixmap(renderArtworkIcon(svg, uiColor(UiColor::Text2), size), QIcon::Disabled, QIcon::Off);
    return icon;
}

QString iconColorKey() {
    const auto normal = uiColor(UiColor::Text1).rgba();
    const auto accent = uiColor(UiColor::TextOnAccent).rgba();
    const auto disabled = uiColor(UiColor::Text2).rgba();
    return QStringLiteral("%1:%2:%3")
        .arg(normal, 8, 16, QLatin1Char('0'))
        .arg(accent, 8, 16, QLatin1Char('0'))
        .arg(disabled, 8, 16, QLatin1Char('0'));
}

QIcon lucideIcon(const QString &name, int size) {
    static QHash<QString, QIcon> cache;
    const auto key = QStringLiteral("lucide:%1:%2:%3").arg(name).arg(size).arg(iconColorKey());
    if (const auto cached = cache.find(key); cached != cache.end())
        return cached.value();
    const auto source = iconSource(name);
    if (source.isEmpty())
        return {};
    const auto icon = buildIcon(source, size);
    cache.insert(key, icon);
    return icon;
}

QIcon tabIcon(const QString &name, int size) {
    static QHash<QString, QIcon> cache;
    const auto key = QStringLiteral("tab:%1:%2:%3").arg(name).arg(size).arg(iconColorKey());
    if (const auto cached = cache.find(key); cached != cache.end())
        return cached.value();
    const auto source = tabIconSource(name);
    if (source.isEmpty())
        return {};
    const auto icon = buildIcon(source, size);
    cache.insert(key, icon);
    return icon;
}

QPixmap appLogo(int size) {
    static const QByteArray lightArtwork = logoArtwork("logo.svg");
    static const QByteArray darkArtwork = logoArtwork("logo_dark.svg");
    static QHash<QString, QPixmap> cache;

    const bool dark = QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
    const int renderSize = size > 0 ? size : 256;
    const auto key = QStringLiteral("%1:%2").arg(renderSize).arg(dark ? 1 : 0);
    if (const auto cached = cache.find(key); cached != cache.end())
        return cached.value();
    const QByteArray &artwork = dark && !darkArtwork.isEmpty() ? darkArtwork : lightArtwork;
    if (artwork.isEmpty())
        return {};

    QSvgRenderer renderer(artwork);
    if (!renderer.isValid())
        return {};

    renderer.setAspectRatioMode(Qt::KeepAspectRatio);
    QPixmap logo(renderSize, renderSize);
    logo.fill(Qt::transparent);
    QPainter painter(&logo);
    renderer.render(&painter, QRectF(0, 0, renderSize, renderSize));
    cache.insert(key, logo);
    return logo;
}

} // namespace openvlsi
