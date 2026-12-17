#include "StudioLayout.h"
#include <iostream>
using namespace beatsling::studio;
int main(){
    const auto require=[](bool pass, const char* reason) {
        if(!pass) { std::cerr<<reason<<'\n'; return 1; }
        return 0;
    };
    return require(allInsideAndDisjoint(),
        "Every Studio layout element must be fully inside the 624×346 editor without overlap")
        || require(url.w >= 326 && paste.y == url.y && download.y == url.y,
        "Studio must put the long link field, Paste, and Download on one row")
        || require(drag.y == title.y && drag.x>title.x+title.w && preview.y>drag.y,
        "Studio must put Drag next to the beat and Preview on the next row")
        || require(saveTo.y>footerTop && destination.y>footerTop && bpm.y>footerTop && key.y>footerTop,
        "Studio must keep destination, BPM and key in the one-line footer");
}
