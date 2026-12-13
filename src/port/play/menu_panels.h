#pragma once

#include <vector>
#include "game/world.h"
#include "render/model_renderer.h"

namespace play {
// Add BEFORE the menu's text/logo SpriteDraws. The helper assigns unique depths so the
// original unstable sprite qsort cannot reverse overlapping panel layers.
void AppendMenuPanels(const game::WorldHud& hud,std::vector<port::ModelRenderer::SpriteDraw>& out,float aspect=4.f/3.f,int opacity=100);
} // namespace play
