#include "play/menu_logo.h"
#include <algorithm>

namespace play {
std::vector<game::SpriteDef> MenuGameLogos(const game::WorldHud& hud) {
    std::vector<game::SpriteDef> out;
    if(!hud.typingHome || hud.menuPage!=3)return out;
    const float left=22,top=5,width=110,height=69;
    const float scale=std::min(width/512.f,height/320.f);
    game::SpriteDef logo;
    logo.id=0x4FD4; logo.x=left+(width-512*scale)*.5f; logo.y=top+(height-320*scale)*.5f;
    logo.sx=logo.sy=scale; logo.depth=.0001f; logo.flags=0x700;
    out.push_back(logo);
    return out;
}
}
