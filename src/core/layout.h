// MAME-style artwork: reads a layout file (.lay, MAME layout version 2) and
// the files beside it, from a zip archive or a folder supplied by the user.
// Nothing here draws: the application renders the flattened views.
//
// Supported: elements made of images (with alphafile and states) and rects,
// groups (nested, rescaled), views with screen, element and group items,
// collections, blend modes (alpha, add, multiply), item colour and alpha,
// item orientation (rotations by quarter turns, flipx+flipy) and element
// states driven by an input port.
// Not supported: params and repeats, disks, text, LEDs, single-axis flips.
#pragma once

#include <functional>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ae {

namespace xml {

struct Node {
    std::string name;
    std::map<std::string, std::string> attrs;
    std::vector<Node> children;
    const std::string* attr(const char* k) const;
    float num(const char* k, float def) const;
};

// Parses a small XML document. Returns false and an error on malformed input.
bool parse(const std::string& text, Node& root, std::string& error);

} // namespace xml

namespace layout {

struct Rgba {
    float r = 1, g = 1, b = 1, a = 1;
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

enum class Blend { Alpha, Add, Multiply };

struct Component {
    enum Kind { Image, Box } kind = Box;
    std::string file, alphafile;
    bool has_bounds = false;
    Rect bounds;  // in element units
    Rgba color;
    int state = -1; // -1: every state
};

struct Element {
    std::string name;
    int defstate = 0;
    std::vector<Component> parts;
    Rect extent{0, 0, 1, 1}; // union of the part bounds
};

struct Item {
    bool screen = false;
    std::string element; // when not a screen
    Rect bounds;         // in view units
    Rgba color;
    Blend blend = Blend::Alpha;
    int rotate = 0;      // clockwise quarter turns: 0, 90, 180 or 270 degrees (bounds: the turned footprint)
    std::string collection;
    std::string name; // an output's name (MAME's lamps: "lamp0"...), its state
    std::string inputtag;
    uint32_t inputmask = 0;
    bool inputraw = false;
};

struct View {
    std::string name;
    std::vector<Item> items;     // drawing order
    bool has_screen = false;
    Rect screen;                 // first screen
    std::vector<std::string> collections;
    std::vector<std::string> hidden_by_default;
};

struct Layout {
    std::map<std::string, Element> elements;
    std::vector<View> views;
    const Element* element(const std::string& name) const;
    const View* view(const std::string& name) const;
};

bool parse(const std::string& text, Layout& out, std::string& error);

// Bounds of the items of `v` whose collection is not in `hidden`.
Rect extent(const View& v, const std::vector<std::string>& hidden);

// State of an element item for the given port value (MAME inputmask/inputraw).
// The state an item's element shows: its input bits (inputtag / inputmask
// over `port`), or its output (`output` gives -1 for none), else its
// default.
int item_state(const Item& it, const Element& e, uint32_t port,
               const std::function<int(const std::string&)>& output = {});

} // namespace layout

// Files of an artwork set: a .zip archive or a folder.
class ArtworkFiles {
public:
    bool open(const std::string& path);
    const std::string& path() const { return path_; }
    std::vector<std::string> names() const { return names_; }
    bool read(const std::string& name, std::vector<uint8_t>& out) const;
    // The text of the first .lay file (default.lay first).
    bool layout_text(std::string& out) const;

private:
    std::string path_;
    bool zip_ = false;
    std::vector<std::string> names_;
};

} // namespace ae
