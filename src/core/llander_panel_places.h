// Made by tools/lem_bezel/living.py from layout.py: where the instruments are, in the
// bezel's units, and their pictures in artwork/llander_hd.
#pragma once

namespace ae::llander_places {

struct Spot { float x, y, w, h; };
struct Bar { float x, top, foot, side; }; // a white column, 14 wide; the needle on its outer side
struct Dial { float x, y, r; };

// The bare panel: a part of the bezel, and where it starts in tableau-nu.png and tableau-allume.png.
struct Part { float x, y, w, h, u, v; };
inline constexpr Part kParts[] = {{30.0f, 24.0f, 1100.0f, 1846.0f, 0.0f, 0.0f}, {4420.0f, 50.0f, 670.0f, 1800.0f, 1104.0f, 0.0f}};
inline constexpr Bar kBars[] = {{729.0f, 948.0f, 1108.0f, -1.0f},
    {801.0f, 948.0f, 1108.0f, 1.0f},
    {871.0f, 948.0f, 1108.0f, -1.0f},
    {943.0f, 948.0f, 1108.0f, 1.0f},
    {1013.0f, 948.0f, 1108.0f, -1.0f},
    {1085.0f, 948.0f, 1108.0f, 1.0f},
    {4472.0f, 612.0f, 788.0f, -1.0f},
    {4544.0f, 612.0f, 788.0f, 1.0f},
    {4620.0f, 612.0f, 788.0f, -1.0f},
    {4692.0f, 612.0f, 788.0f, 1.0f},
    {4812.0f, 612.0f, 788.0f, -1.0f},
    {4884.0f, 612.0f, 788.0f, 1.0f},
    {4960.0f, 612.0f, 788.0f, -1.0f},
    {5032.0f, 612.0f, 788.0f, 1.0f}};
inline constexpr Bar kWeight = {862.0f, 1246.0f, 1600.0f, 1.0f}; // its white column, 26 wide, starts 2 to the left
inline constexpr Spot kTapes = {560.0f, 1246.0f, 212.0f, 354.0f}; // the two tapes, 84 wide: around x + 62 and x + w - 58
inline constexpr Dial kBalls[] = {{292.0f, 1408.0f, 146.5f}, {4656.0f, 1060.0f, 136.0f}};
inline constexpr Dial kPointer = {170.0f, 1010.0f, 96.0f};
inline constexpr Spot kTimers[] = {{462.0f, 930.0f, 214.0f, 70.0f}, {462.0f, 1050.0f, 214.0f, 70.0f}};
inline constexpr Dial kContact = {390.0f, 906.0f, 34.0f};
inline constexpr Spot kAbort[] = {{742.0f, 1725.0f, 100.0f, 100.0f}, {882.0f, 1726.0f, 158.0f, 98.0f}};
inline constexpr Spot kTiles[] = {{4444.0f, 89.5f, 147.0f, 43.0f},
    {4599.0f, 89.5f, 147.0f, 43.0f},
    {4754.0f, 89.5f, 147.0f, 43.0f},
    {4909.0f, 89.5f, 147.0f, 43.0f},
    {4444.0f, 139.5f, 147.0f, 43.0f},
    {4599.0f, 139.5f, 147.0f, 43.0f},
    {4754.0f, 139.5f, 147.0f, 43.0f},
    {4909.0f, 139.5f, 147.0f, 43.0f},
    {4444.0f, 189.5f, 147.0f, 43.0f},
    {4599.0f, 189.5f, 147.0f, 43.0f},
    {4754.0f, 189.5f, 147.0f, 43.0f},
    {4909.0f, 189.5f, 147.0f, 43.0f},
    {4444.0f, 239.5f, 147.0f, 43.0f},
    {4599.0f, 239.5f, 147.0f, 43.0f},
    {4754.0f, 239.5f, 147.0f, 43.0f},
    {4909.0f, 239.5f, 147.0f, 43.0f},
    {4444.0f, 289.5f, 147.0f, 43.0f},
    {4599.0f, 289.5f, 147.0f, 43.0f},
    {4754.0f, 289.5f, 147.0f, 43.0f},
    {4909.0f, 289.5f, 147.0f, 43.0f},
    {4444.0f, 339.5f, 147.0f, 43.0f},
    {4599.0f, 339.5f, 147.0f, 43.0f},
    {4754.0f, 339.5f, 147.0f, 43.0f},
    {4909.0f, 339.5f, 147.0f, 43.0f}};
inline constexpr Spot kLegends[] = {{4476.0f, 1396.0f, 110.0f, 52.0f},
    {4476.0f, 1454.0f, 110.0f, 52.0f},
    {4476.0f, 1512.0f, 110.0f, 52.0f},
    {4476.0f, 1570.0f, 110.0f, 52.0f},
    {4476.0f, 1628.0f, 110.0f, 52.0f},
    {4476.0f, 1686.0f, 110.0f, 52.0f},
    {4476.0f, 1744.0f, 110.0f, 52.0f},
    {4592.0f, 1396.0f, 110.0f, 52.0f},
    {4592.0f, 1454.0f, 110.0f, 52.0f},
    {4592.0f, 1512.0f, 110.0f, 52.0f},
    {4592.0f, 1570.0f, 110.0f, 52.0f},
    {4592.0f, 1628.0f, 110.0f, 52.0f},
    {4592.0f, 1686.0f, 110.0f, 52.0f},
    {4592.0f, 1744.0f, 110.0f, 52.0f}};
inline constexpr Spot kDisplay = {4730.0f, 1396.0f, 300.0f, 400.0f};
inline constexpr float kWindow[][2] = {{240.2f, 193.6f},
    {234.9f, 189.0f},
    {230.4f, 183.5f},
    {227.0f, 177.3f},
    {224.7f, 170.6f},
    {223.7f, 163.6f},
    {223.9f, 156.6f},
    {225.3f, 149.7f},
    {227.9f, 143.1f},
    {231.7f, 137.1f},
    {236.4f, 131.9f},
    {242.0f, 127.5f},
    {248.2f, 124.2f},
    {255.0f, 122.1f},
    {262.0f, 121.2f},
    {994.1f, 91.3f},
    {999.0f, 91.4f},
    {1003.8f, 92.1f},
    {1008.5f, 93.4f},
    {1013.0f, 95.2f},
    {1017.3f, 97.6f},
    {1021.2f, 100.5f},
    {1024.8f, 103.8f},
    {1027.9f, 107.5f},
    {1030.6f, 111.6f},
    {1032.7f, 116.0f},
    {1034.3f, 120.6f},
    {1035.3f, 125.4f},
    {1035.7f, 130.3f},
    {1035.5f, 135.2f},
    {984.4f, 656.3f},
    {983.3f, 662.2f},
    {981.4f, 667.9f},
    {978.7f, 673.2f},
    {975.2f, 678.1f},
    {971.0f, 682.4f},
    {966.3f, 686.0f},
    {961.0f, 688.9f},
    {955.4f, 690.9f},
    {949.5f, 692.1f},
    {943.5f, 692.4f},
    {937.6f, 691.8f},
    {931.8f, 690.3f},
    {926.3f, 688.0f},
    {921.2f, 684.8f}};
inline constexpr float kWindowMiddle[2] = {718.0f, 313.0f};

} // namespace ae::llander_places
