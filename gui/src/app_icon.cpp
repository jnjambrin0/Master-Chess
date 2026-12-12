#include "app_icon.hpp"

#include <QImage>
#include <QString>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

// 1024x1024 raster master (macOS icon grid: 824 px tile, 100 px transparent margin). It is also the
// source of AppIcon.icns and icon-512.png (tools/generate_app_icon.sh).
constexpr auto kIconResourcePath = ":/app/icon.png";

[[nodiscard]] const QImage& icon_master() {
    static const QImage master{QString::fromLatin1(kIconResourcePath)};
    return master;
}

} // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QPixmap render_app_icon_pixmap(int logical_size, qreal device_pixel_ratio) {
    const QImage& master = icon_master();
    if (master.isNull() || logical_size <= 0) {
        return {};
    }
    const qreal dpr = device_pixel_ratio > 0.0 ? device_pixel_ratio : 1.0;
    const int pixel_size =
        std::max(1, static_cast<int>(std::ceil(static_cast<qreal>(logical_size) * dpr)));
    QPixmap pixmap = QPixmap::fromImage(master.scaled(pixel_size, pixel_size, Qt::KeepAspectRatio,
                                                      Qt::SmoothTransformation));
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}

QIcon make_app_icon() {
    constexpr std::array<int, 7> kLogicalSizes = {16, 24, 32, 64, 128, 256, 512};
    QIcon icon;
    for (const int size : kLogicalSizes) {
        QPixmap pixmap = render_app_icon_pixmap(size, 1.0);
        if (!pixmap.isNull()) {
            icon.addPixmap(pixmap);
        }
    }
    return icon;
}
