#pragma once
#include <algorithm>

namespace game {
// The result books (Drill, Arcade report, Arcade ranking) open and close the same way: five staggered leaves riffle from the
// right pile onto the left one and STAY there once landed (so the cover under them is never exposed). `page(model,angle)`
// draws one mesh; `right`/`left` are the right- and left-page meshes of the spread.

// One turning leaf, progress 0..1: the right-page mesh until 36 %, then the left-page mesh (the mesh switch also flips facing).
template<class Page> void BookLeaf(Page&& page,float progress,int right,int left) {
    if (progress<0 || progress>1) return;
    const bool first=progress<=.36f;
    page(first?right:left,first?int((1-progress)*32768):int(progress*-32768));
}
// Opening, fraction 0..1 of the first turn.
template<class Page> void BookOpeningLeaves(Page&& page,float fraction,int right,int left) {
    for (int i=1;i<=5;++i) {
        const float progress=(fraction-float(i)*.1f-.02f)*2;
        if (progress>=0) BookLeaf(page,std::min(progress,1.f),right,left);
    }
}
// Closing, fraction 0..1 of the last turn (the same leaves, started without the opening's .02 delay).
template<class Page> void BookClosingLeaves(Page&& page,float fraction,int right,int left) {
    for (int i=0;i<5;++i) {
        const float progress=(fraction-float(i)*.1f)*2;
        if (progress>=0) BookLeaf(page,std::min(progress,1.f),right,left);
    }
}
}
