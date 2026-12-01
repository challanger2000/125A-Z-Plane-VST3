#pragma once
// P028 GUI material prototype. No DSP or parameter dependencies.
#include <array>
namespace zpMetal {
inline constexpr int tileSize = 16;
// Fine diagonal relief: five code values of peak-to-peak contrast, no shine.
inline constexpr std::array<int, tileSize> relief{
    -2,-1,0,3,1,0,-1,-1, -2,-1,0,2,1,0,-1,-1
};
constexpr int shade(int x, int y) noexcept {
    return relief[(static_cast<unsigned>(x)+static_cast<unsigned>(y)) & (tileSize-1)];
}
}
