#include "play/menu_panels.h"
#include "render/viewport.h"

#include <algorithm>

namespace play {
void AppendMenuPanels(const game::WorldHud& hud,std::vector<port::ModelRenderer::SpriteDraw>& out,float aspect,int opacity) {
    if(hud.menuPage<0)return;
    size_t index=0;
    for(const auto& p:hud.menuPanels) {
        port::ModelRenderer::SpriteDraw s{};
        s.depth=.1f-float(index++)*.0001f;
        s.key=0x8000000F; s.isp=0xE4000000; s.tsp=0x94918000;
        const float x[]={p.left,p.left,p.right,p.right};
        const float y[]={p.top,p.bottom,p.top,p.bottom};
        const uint32_t alpha=((p.color>>24)*std::clamp(opacity,25,100)+50)/100;
        const uint32_t color=(p.color&0x00ffffff)|(alpha<<24);
        for(int i=0;i<4;++i)s.v[i]={x[i],y[i],0,1,color,0,float(i>=2),float(i&1)};
        if(!(p.left<=0&&p.right>=640))for(auto& v:s.v)v.x=port::CenteredViewportX(v.x,aspect);
        out.push_back(s);
    }
}
} // namespace play
