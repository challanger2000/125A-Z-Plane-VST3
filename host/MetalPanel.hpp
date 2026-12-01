#pragma once
#include <array>
namespace zpMetal {
// Match the approved RetroRack material at 04ddbd12e2dff49ff41270ad431c95ab2a6e0f53.
inline constexpr int tileSize=12;
inline constexpr std::array<int,tileSize> relief{-5,-3,-2,-1,0,1,2,3,5,7,0,-6};
constexpr int shade(int x,int y) noexcept {
    const auto mod=[](int v){const int r=v%tileSize;return r<0?r+tileSize:r;};
    return relief[(mod(x)+mod(y))%tileSize];
}
}
