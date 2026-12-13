#include "game/world_typing_drill_scene.h"
#include "game/world_internal.h"

namespace game {

// While a drill runs, the front end shows the camera of the drill's own World.
void RestoreTypingDrillCamera(World::Impl& w) {
    if(w.gameMode!=4||w.front.menuPage!=12||!w.typingDrill.game)return;
    w.cam=w.typingDrill.game->Camera();w.view0=w.cam.view;w.inverse0=w.cam.inverse;
}

}
