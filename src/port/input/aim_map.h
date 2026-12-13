#pragma once

// Where the game image sits inside the window (play.exe's display settings). Pure, no platform calls.

namespace input {

enum class Aspect {
    Stretch,     // game image fills the whole area
    Pillarbox43  // game image is a centered 4:3 region (black bars), e.g. GPU "preserve aspect ratio"
};

// The game image inside a window (play.exe's display settings): Stretch fills the client area; Pillarbox43 is the
// largest centred 4:3 rectangle (bars left / right on a wide window, top / bottom on a tall one). Pixels; the
// presentation pass draws into this rectangle and the aim is mapped over it.
struct ImageRect {
    int x = 0, y = 0, w = 0, h = 0;
};
ImageRect FitImage(int windowW, int windowH, Aspect aspect);
ImageRect FitIntegerImage(int windowW, int windowH);
ImageRect FitImageAspect(int windowW, int windowH, float imageAspect);

}  // namespace input
