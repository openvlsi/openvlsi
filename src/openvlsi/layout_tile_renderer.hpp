#pragma once

#include "layout_render.hpp"

#include <QRectF>
#include <QTransform>

#include <memory>

class QPainter;

// Renders a LayoutPreviewModel into screen-space, cached tiles. The renderer is
// independent of any item/view framework: the caller provides the scene-to-
// device transform and the exposed scene rectangle. Tiles are rasterized in
// parallel and reused while panning; zoom changes pick a new resolution bucket
// and re-rasterize.
class LayoutTileRenderer {
  public:
    LayoutTileRenderer();
    ~LayoutTileRenderer();

    LayoutTileRenderer(const LayoutTileRenderer &) = delete;
    LayoutTileRenderer &operator=(const LayoutTileRenderer &) = delete;

    // The model must outlive the renderer. Styles and options are copied so the
    // caller keeps ownership of its own copies.
    void setModel(const openvlsi::LayoutPreviewModel *model, const openvlsi::LayoutRenderer::LayerStyleMap &styles,
                  const openvlsi::LayoutRenderer::DeviceStyleMap &deviceStyles,
                  const openvlsi::LayoutRenderer::PaintOptions &options);
    void clear();
    bool empty() const;

    // Scene bounds with the Y axis pointing down, matching Qt item coordinates.
    QRectF bounds() const;

    // Drops every cached tile (model, style or visibility change).
    void invalidate();
    // Drops only the tiles intersecting a scene-space rectangle (local edit).
    void invalidate(const QRectF &sceneRect);

    // Paints the visible tiles. sceneToDevice is the full scene-to-device
    // transform, including the device pixel ratio; sceneExposed is in scene
    // coordinates.
    void paint(QPainter &painter, const QTransform &sceneToDevice, const QRectF &sceneExposed);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
