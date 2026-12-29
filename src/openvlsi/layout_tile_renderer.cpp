#include "layout_tile_renderer.hpp"

#include <QHash>
#include <QImage>
#include <QPainter>
#include <QPolygonF>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace {

// One cache tile covers 512 device pixels. A 4K viewport needs roughly 40
// visible tiles, so the cache holds a bit more than two screens.
constexpr int kTilePixels = 512;
constexpr int kMaxCachedTiles = 96;
constexpr int kGridResolution = 512;
// A primitive spanning more grid cells than this is queried for every tile.
constexpr int kMaxCellsPerPrimitive = 64;

struct TileKey {
    int level = 0;
    qint64 x = 0;
    qint64 y = 0;

    bool operator==(const TileKey &other) const { return level == other.level && x == other.x && y == other.y; }
};

inline size_t qHash(const TileKey &key, size_t seed = 0) noexcept { return qHashMulti(seed, key.level, key.x, key.y); }

// Converts a preview-model rectangle (Y up) into scene coordinates (Y down).
QRectF sceneRectFromModel(const QRectF &rectangle) {
    return QRectF(rectangle.x(), -(rectangle.y() + rectangle.height()), rectangle.width(), rectangle.height());
}

QRectF modelPolygonBounds(const QPolygonF &polygon) {
    if (polygon.isEmpty())
        return {};
    qreal minX = std::numeric_limits<qreal>::max();
    qreal minY = std::numeric_limits<qreal>::max();
    qreal maxX = std::numeric_limits<qreal>::lowest();
    qreal maxY = std::numeric_limits<qreal>::lowest();
    for (const auto &point : polygon) {
        minX = std::min(minX, point.x());
        minY = std::min(minY, point.y());
        maxX = std::max(maxX, point.x());
        maxY = std::max(maxY, point.y());
    }
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

QRectF modelPathBounds(const openvlsi::LayoutPreviewShape &shape) {
    if (shape.centerline.empty())
        return {};
    qreal minX = std::numeric_limits<qreal>::max();
    qreal minY = std::numeric_limits<qreal>::max();
    qreal maxX = std::numeric_limits<qreal>::lowest();
    qreal maxY = std::numeric_limits<qreal>::lowest();
    for (const auto &point : shape.centerline) {
        minX = std::min(minX, point.x());
        minY = std::min(minY, point.y());
        maxX = std::max(maxX, point.x());
        maxY = std::max(maxY, point.y());
    }
    qreal width = shape.width;
    for (const auto value : shape.segmentWidths)
        width = std::max(width, value);
    const auto half = std::max<qreal>(0.0, width * 0.5);
    return QRectF(QPointF(minX - half, minY - half), QPointF(maxX + half, maxY + half));
}

class LambdaRunnable : public QRunnable {
  public:
    explicit LambdaRunnable(std::function<void()> function) : function_(std::move(function)) {}

    void run() override {
        if (function_)
            function_();
    }

  private:
    std::function<void()> function_;
};

} // namespace

struct LayoutTileRenderer::Impl {
    const openvlsi::LayoutPreviewModel *model = nullptr;
    openvlsi::LayoutRenderer::LayerStyleMap styles;
    openvlsi::LayoutRenderer::DeviceStyleMap deviceStyles;
    openvlsi::LayoutRenderer::PaintOptions options;

    QRectF sceneBounds;
    std::vector<QRectF> shapeBounds;
    QHash<qint64, std::vector<int>> grid;
    std::vector<int> largeShapes;
    qreal gridLeft = 0.0;
    qreal gridTop = 0.0;
    qreal gridCell = 1.0;

    QHash<TileKey, QImage> tiles;
    QHash<TileKey, quint64> tileStamp;
    quint64 stamp = 0;
    int maxTiles = kMaxCachedTiles;

    void clearCache() {
        tiles.clear();
        tileStamp.clear();
    }

    qint64 gridKey(int x, int y) const { return (static_cast<qint64>(y) << 32) | static_cast<quint32>(x); }

    int gridX(qreal x) const {
        const auto value = (x - gridLeft) / gridCell;
        if (!std::isfinite(value))
            return 0;
        return std::clamp(static_cast<int>(std::floor(value)), 0, kGridResolution - 1);
    }

    int gridY(qreal y) const {
        const auto value = (y - gridTop) / gridCell;
        if (!std::isfinite(value))
            return 0;
        return std::clamp(static_cast<int>(std::floor(value)), 0, kGridResolution - 1);
    }

    void buildIndex() {
        grid.clear();
        largeShapes.clear();
        shapeBounds.clear();
        const auto shapeCount = model ? model->shapes.size() : std::size_t{0};
        shapeBounds.resize(shapeCount);
        if (!model || shapeCount == 0)
            return;

        gridLeft = sceneBounds.left();
        gridTop = sceneBounds.top();
        gridCell = std::max({sceneBounds.width(), sceneBounds.height(), qreal(1.0)}) / kGridResolution;
        if (!(gridCell > 0.0) || !std::isfinite(gridCell))
            gridCell = 1.0;

        for (std::size_t index = 0; index < shapeCount; ++index) {
            const auto &shape = model->shapes[index];
            QRectF bounds;
            switch (shape.kind) {
            case openvlsi::LayoutPreviewShape::Kind::text:
                bounds = sceneRectFromModel(shape.textRectangle);
                break;
            case openvlsi::LayoutPreviewShape::Kind::path:
                bounds = sceneRectFromModel(modelPathBounds(shape));
                break;
            case openvlsi::LayoutPreviewShape::Kind::polygon:
                bounds = sceneRectFromModel(modelPolygonBounds(shape.polygon));
                break;
            }
            shapeBounds[index] = bounds;
            if (!bounds.isValid())
                continue;
            const auto x0 = gridX(bounds.left());
            const auto y0 = gridY(bounds.top());
            const auto x1 = gridX(bounds.right());
            const auto y1 = gridY(bounds.bottom());
            const auto cells = static_cast<qint64>(x1 - x0 + 1) * static_cast<qint64>(y1 - y0 + 1);
            if (cells > kMaxCellsPerPrimitive) {
                largeShapes.push_back(static_cast<int>(index));
                continue;
            }
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x)
                    grid[gridKey(x, y)].push_back(static_cast<int>(index));
            }
        }

        // Insertion order inside a cell follows the model order; sort once so
        // tiles rasterize in a deterministic order regardless of thread timing.
        for (auto &cell : grid)
            std::sort(cell.begin(), cell.end());
    }

    std::vector<int> candidatesFor(const QRectF &tileRect) const {
        std::vector<int> result;
        if (!model)
            return result;
        if (grid.isEmpty()) {
            result.resize(model->shapes.size());
            std::iota(result.begin(), result.end(), 0);
            return result;
        }
        if (tileRect.isValid() && sceneBounds.isValid()) {
            const auto x0 = gridX(tileRect.left());
            const auto y0 = gridY(tileRect.top());
            const auto x1 = gridX(tileRect.right());
            const auto y1 = gridY(tileRect.bottom());
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    if (const auto found = grid.constFind(gridKey(x, y)); found != grid.constEnd())
                        result.insert(result.end(), found->begin(), found->end());
                }
            }
        }
        result.insert(result.end(), largeShapes.begin(), largeShapes.end());
        std::sort(result.begin(), result.end());
        result.erase(std::unique(result.begin(), result.end()), result.end());
        return result;
    }

    QImage renderTile(const QRectF &tileScene, qreal canonicalScale, const std::vector<int> &shapeIndices) const {
        QImage image(kTilePixels, kTilePixels, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        if (!model)
            return image;

        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        QTransform transform;
        transform.scale(canonicalScale, canonicalScale);
        transform.translate(-tileScene.left(), -tileScene.top());
        painter.setTransform(transform);
        painter.setClipRect(tileScene);
        openvlsi::LayoutRenderer::paintClipped(painter, *model, styles, deviceStyles, QPointF(0.0, 0.0), tileScene,
                                               shapeIndices, options);
        return image;
    }

    void evictIfNeeded() {
        if (tiles.size() <= maxTiles)
            return;
        std::vector<TileKey> keys;
        keys.reserve(tiles.size());
        for (auto iterator = tiles.keyBegin(); iterator != tiles.keyEnd(); ++iterator)
            keys.push_back(*iterator);
        std::sort(keys.begin(), keys.end(), [&](const TileKey &left, const TileKey &right) {
            return tileStamp.value(left) < tileStamp.value(right);
        });
        const auto removeCount = static_cast<int>(tiles.size()) - maxTiles;
        for (int index = 0; index < removeCount; ++index) {
            tiles.remove(keys[static_cast<std::size_t>(index)]);
            tileStamp.remove(keys[static_cast<std::size_t>(index)]);
        }
    }
};

LayoutTileRenderer::LayoutTileRenderer() : impl_(std::make_unique<Impl>()) {}
LayoutTileRenderer::~LayoutTileRenderer() = default;

void LayoutTileRenderer::setModel(const openvlsi::LayoutPreviewModel *model,
                                  const openvlsi::LayoutRenderer::LayerStyleMap &styles,
                                  const openvlsi::LayoutRenderer::DeviceStyleMap &deviceStyles,
                                  const openvlsi::LayoutRenderer::PaintOptions &options) {
    impl_->model = model;
    impl_->styles = styles;
    impl_->deviceStyles = deviceStyles;
    impl_->options = options;
    impl_->sceneBounds = {};
    impl_->clearCache();

    if (!model || model->empty()) {
        impl_->shapeBounds.clear();
        impl_->grid.clear();
        impl_->largeShapes.clear();
        return;
    }

    QRectF bounds;
    bool valid = false;
    const auto include = [&](const QRectF &rectangle) {
        if (!rectangle.isValid())
            return;
        bounds = valid ? bounds.united(rectangle) : rectangle;
        valid = true;
    };

    for (const auto &shape : model->shapes) {
        switch (shape.kind) {
        case openvlsi::LayoutPreviewShape::Kind::text:
            include(sceneRectFromModel(shape.textRectangle));
            break;
        case openvlsi::LayoutPreviewShape::Kind::path:
            include(sceneRectFromModel(modelPathBounds(shape)));
            break;
        case openvlsi::LayoutPreviewShape::Kind::polygon:
            include(sceneRectFromModel(modelPolygonBounds(shape.polygon)));
            break;
        }
    }
    for (const auto &port : model->ports)
        include(sceneRectFromModel(port.rectangle));
    for (const auto &device : model->plannedDevices)
        include(sceneRectFromModel(device.rectangle));
    for (const auto &connection : model->plannedConnections) {
        const QPointF first(connection.line.x1(), -connection.line.y1());
        const QPointF second(connection.line.x2(), -connection.line.y2());
        include(QRectF(first, second).normalized());
    }
    for (const auto &row : model->rows)
        include(sceneRectFromModel(row.rectangle));
    for (const auto &blockage : model->blockages)
        include(sceneRectFromModel(blockage.rectangle));
    for (const auto &guide : model->guides)
        include(sceneRectFromModel(guide.rectangle));

    impl_->sceneBounds = valid ? bounds : QRectF{};
    impl_->buildIndex();
}

void LayoutTileRenderer::clear() {
    impl_->model = nullptr;
    impl_->sceneBounds = {};
    impl_->shapeBounds.clear();
    impl_->grid.clear();
    impl_->largeShapes.clear();
    impl_->clearCache();
}

bool LayoutTileRenderer::empty() const { return !impl_->model || impl_->model->empty(); }

QRectF LayoutTileRenderer::bounds() const { return impl_->sceneBounds; }

void LayoutTileRenderer::invalidate() { impl_->clearCache(); }

void LayoutTileRenderer::invalidate(const QRectF &sceneRect) {
    if (!sceneRect.isValid())
        return;
    std::vector<TileKey> stale;
    for (auto iterator = impl_->tiles.keyBegin(); iterator != impl_->tiles.keyEnd(); ++iterator) {
        const auto level = iterator->level;
        const auto scale = std::pow(2.0, level / 2.0);
        const auto tileSize = kTilePixels / scale;
        const QRectF tileRect(static_cast<qreal>(iterator->x) * tileSize, static_cast<qreal>(iterator->y) * tileSize,
                              tileSize, tileSize);
        if (tileRect.intersects(sceneRect))
            stale.push_back(*iterator);
    }
    for (const auto &key : stale) {
        impl_->tiles.remove(key);
        impl_->tileStamp.remove(key);
    }
}

void LayoutTileRenderer::paint(QPainter &painter, const QTransform &sceneToDevice, const QRectF &sceneExposed) {
    if (!impl_->model || impl_->model->empty() || !sceneExposed.isValid())
        return;

    const auto scale = std::sqrt(sceneToDevice.m11() * sceneToDevice.m11() + sceneToDevice.m12() * sceneToDevice.m12());
    if (!(scale > 0.0) || !std::isfinite(scale))
        return;

    // Half-octave resolution buckets: zooming re-rasterizes only when the
    // scale moves far enough away from the cached resolution.
    const auto levelValue = std::log2(scale) * 2.0;
    const auto level = std::clamp(static_cast<int>(std::lround(levelValue)), -40, 40);
    const auto canonicalScale = std::pow(2.0, level / 2.0);
    if (!(canonicalScale > 0.0) || !std::isfinite(canonicalScale))
        return;
    const auto tileSceneSize = kTilePixels / canonicalScale;
    if (!(tileSceneSize > 0.0) || !std::isfinite(tileSceneSize))
        return;

    // Small cells only need a handful of tiles; do not let every instance hold
    // a full-screen cache. Large models still get the full budget.
    if (impl_->sceneBounds.isValid()) {
        const auto columns =
            std::max<qint64>(1, static_cast<qint64>(std::ceil(impl_->sceneBounds.width() / tileSceneSize)));
        const auto rows =
            std::max<qint64>(1, static_cast<qint64>(std::ceil(impl_->sceneBounds.height() / tileSceneSize)));
        impl_->maxTiles = static_cast<int>(std::clamp<qint64>(columns * rows * 2, 4, kMaxCachedTiles));
    } else {
        impl_->maxTiles = kMaxCachedTiles;
    }

    const auto tileIndex = [](qreal value, qreal size) { return static_cast<qint64>(std::floor(value / size)); };
    const auto firstX = tileIndex(sceneExposed.left(), tileSceneSize);
    const auto firstY = tileIndex(sceneExposed.top(), tileSceneSize);
    const auto lastX = tileIndex(std::nextafter(sceneExposed.right(), sceneExposed.left()), tileSceneSize);
    const auto lastY = tileIndex(std::nextafter(sceneExposed.bottom(), sceneExposed.top()), tileSceneSize);

    struct VisibleTile {
        TileKey key;
        QRectF rectangle;
    };
    struct PendingTile {
        TileKey key;
        QRectF rectangle;
        std::vector<int> shapes;
    };

    std::vector<VisibleTile> visible;
    std::vector<PendingTile> pending;
    for (qint64 y = firstY; y <= lastY; ++y) {
        for (qint64 x = firstX; x <= lastX; ++x) {
            const TileKey key{level, x, y};
            const QRectF rectangle(static_cast<qreal>(x) * tileSceneSize, static_cast<qreal>(y) * tileSceneSize,
                                   tileSceneSize, tileSceneSize);
            visible.push_back({key, rectangle});
            if (!impl_->tiles.contains(key))
                pending.push_back({key, rectangle, impl_->candidatesFor(rectangle)});
        }
    }

    std::vector<QImage> rendered(pending.size());
    const auto renderOne = [&](std::size_t index) {
        rendered[index] = impl_->renderTile(pending[index].rectangle, canonicalScale, pending[index].shapes);
    };

    if (pending.size() <= 1 || QThread::idealThreadCount() <= 1) {
        for (std::size_t index = 0; index < pending.size(); ++index)
            renderOne(index);
    } else {
        QSemaphore finished;
        for (std::size_t index = 0; index < pending.size(); ++index) {
            QThreadPool::globalInstance()->start(new LambdaRunnable([&, index] {
                renderOne(index);
                finished.release();
            }));
        }
        finished.acquire(static_cast<int>(pending.size()));
    }

    for (std::size_t index = 0; index < pending.size(); ++index) {
        impl_->tiles.insert(pending[index].key, rendered[index]);
        impl_->tileStamp.insert(pending[index].key, ++impl_->stamp);
    }

    painter.save();
    painter.setClipRect(sceneExposed);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    for (const auto &tile : visible) {
        const auto found = impl_->tiles.constFind(tile.key);
        if (found == impl_->tiles.constEnd())
            continue;
        impl_->tileStamp[tile.key] = ++impl_->stamp;
        painter.drawImage(tile.rectangle, found.value());
    }
    painter.restore();
    impl_->evictIfNeeded();
}
