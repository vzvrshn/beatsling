#pragma once
#include <array>

namespace beatsling::studio {
struct Box {
    int x, y, w, h;
    constexpr bool contains(Box b) const noexcept {
        return b.w > 0 && b.h > 0 && b.x >= x && b.y >= y && b.x+b.w <= x+w && b.y+b.h <= y+h;
    }
    constexpr bool intersects(Box b) const noexcept {
        return x < b.x+b.w && x+w > b.x && y < b.y+b.h && y+h > b.y;
    }
};
inline constexpr Box frame{0, 0, 624, 346};
inline constexpr int footerTop=290;
inline constexpr Box logo{24, 16, 220, 34}, status{272, 19, 328, 26};
inline constexpr Box sourceLabel{24, 69, 576, 20};
inline constexpr Box url{24, 91, 365, 36}, paste{397, 91, 57, 36}, download{462, 91, 138, 36};
inline constexpr Box progress{24, 144, 576, 3};
inline constexpr Box title{24, 161, 414, 36}, detail{24, 199, 576, 23}, drag{448, 161, 152, 36};
inline constexpr Box preview{24, 228, 82, 32}, stop{112, 228, 53, 32}, folder{171, 228, 99, 32};
inline constexpr Box bpmLabel{24, 305, 28, 25}, bpm{55, 305, 47, 25}, half{107, 305, 25, 25}, twice{137, 305, 25, 25};
inline constexpr Box keyLabel{182, 305, 24, 25}, key{211, 305, 100, 25};
inline constexpr Box destination{327, 305, 168, 25}, saveTo{502, 301, 98, 33};
constexpr bool allInsideAndDisjoint() noexcept {
    constexpr std::array boxes{logo,status,sourceLabel,url,paste,download,progress,title,detail,drag,
                                preview,stop,folder,bpmLabel,bpm,half,twice,keyLabel,key,destination,saveTo};
    for (std::size_t i=0;i<boxes.size();++i) {
        if (!frame.contains(boxes[i])) return false;
        for (std::size_t j=i+1;j<boxes.size();++j) if (boxes[i].intersects(boxes[j])) return false;
    }
    return true;
}
}
