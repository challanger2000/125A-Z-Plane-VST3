#pragma once
#include "MetalPanel.hpp"
#include <juce_gui_basics/juce_gui_basics.h>
namespace zpMetal {
inline juce::Image makeTile(juce::Colour base) {
    // Editor-owned CPU pixels only: do not retain native graphics resources in a tile.
    juce::Image tile(juce::Image::RGB, tileSize, tileSize, false, juce::SoftwareImageType{});
    for (int y=0; y<tileSize; ++y) for (int x=0; x<tileSize; ++x) {
        const int d=shade(x,y);
        auto channel=[d](int c){return static_cast<juce::uint8>(juce::jlimit(0,255,c+d));};
        tile.setPixelAt(x,y,juce::Colour(channel(base.getRed()),channel(base.getGreen()),channel(base.getBlue())));
    }
    return tile;
}
inline void paint(juce::Graphics& g, const juce::Image& tile) {
    juce::Graphics::ScopedSaveState save(g);
    g.setTiledImageFill(tile,0,0,1.0f);
    g.fillAll();
}
class Panel final : public juce::Component {
    const juce::Image tile = makeTile(juce::Colour(0xff242629));
public:
    void paint(juce::Graphics& g) override { zpMetal::paint(g,tile); }
};
}
