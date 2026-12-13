// game::World - the how-to-play screen's camera and floor (game mode 9; the rest of the screen is TodTutorialFrame,
// world_tod_front.cpp): camera path 0x2E (Tod_e 0x4ABE61 pushes 0x2E for the camera evaluator 0x40E650) over a floor model.

#include <cmath>
#include <cstring>

#include "game/world_internal.h"

namespace game {

// 0x0049AE90: camera path 0x2E (cp_tuto) at the tick, look angles, views; the tick advances unless held (0x007DD154); past
// tick 0xE6 the mode ends (0x007DD164)
void World::Impl::TaskTutCamera(Task&) {
    CameraDirector& c = runner->camera;
    CameraContext& x = c.ctx[0];
    float pos[3], tg[3];
    int roll = 0;
    if (cameraBank.Evaluate(0x2E, static_cast<float>(c.tick), pos, tg, &roll, c.rollEnable != 0)) {
        memcpy(x.pos, pos, 12);
        memcpy(x.target, tg, 12);
    }
    ContextLookAngles(x, x.target, roll);
    BuildViews();
    if (front.tutHold == 0) {
        c.tick = static_cast<int>(static_cast<float>(c.tick) + 1.0f);  // __ftol(fild + 1.0f)
        if (0xE6 < c.tick) front.tutEnd = 1;
    }
}

void World::Impl::TaskTutFloor(Task&) { Draw(0x18AE, Mat4::Identity()); }  // Tod model 0x18AE (= HOD2 0x17FA, skeleton-skin_idmaps.json 6138 -> 6318)

}  // namespace game
