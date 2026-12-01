#pragma once
// Shared presentation metrics for the Z-Plane editor. All values in logical pixels.
// Wider filter selector is intentional: it must fit full filter names.
namespace zpGui {
inline constexpr int labelHeight=18, fieldWidth=64, fieldHeight=20, inset=2, gap=4;
inline constexpr unsigned fieldBackground=0xff111315, fieldOutline=0xff454b50, fieldText=0xffe6e9eb;
inline constexpr unsigned labelText=0xffc7d1dc;
}
