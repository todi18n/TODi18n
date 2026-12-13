#include "aim_map.h"

#include <algorithm>
#include <cmath>

namespace input {

ImageRect FitIntegerImage(int windowW, int windowH) {
    const int scale = std::min(windowW / 640, windowH / 480);
    if (scale < 1) return FitImage(windowW, windowH, Aspect::Pillarbox43);
    return {(windowW - 640 * scale) / 2, (windowH - 480 * scale) / 2, 640 * scale, 480 * scale};
}

ImageRect FitImage(int windowW, int windowH, Aspect aspect) {
    ImageRect r;
    r.w = std::max(windowW, 1);
    r.h = std::max(windowH, 1);
    if (aspect == Aspect::Stretch) return r;
    // 4:3 in integer pixels: the limiting side keeps the window's size, the other is derived from it
    if (r.w * 3 > r.h * 4) {  // wider than 4:3: bars left / right
        r.w = r.h * 4 / 3;
    } else if (r.w * 3 < r.h * 4) {  // taller: bars top / bottom
        r.h = r.w * 3 / 4;
    }
    r.w = std::max(r.w, 1);
    r.h = std::max(r.h, 1);
    r.x = (std::max(windowW, 1) - r.w) / 2;
    r.y = (std::max(windowH, 1) - r.h) / 2;
    return r;
}

ImageRect FitImageAspect(int windowW, int windowH, float aspect) {
    const int ww = std::max(windowW, 1), wh = std::max(windowH, 1);
    if (!std::isfinite(aspect) || aspect <= 0) return FitImage(ww, wh, Aspect::Pillarbox43);
    ImageRect r{0, 0, ww, wh};
    if (static_cast<double>(ww) / wh > aspect) r.w = std::clamp(static_cast<int>(wh * aspect), 1, ww);
    else r.h = std::clamp(static_cast<int>(ww / aspect), 1, wh);
    r.x = (ww - r.w) / 2; r.y = (wh - r.h) / 2;
    return r;
}

}  // namespace input
