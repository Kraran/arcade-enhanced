#include "core/layout.h"

#include "core/path_utf8.h"
#include "core/zip_reader.h"

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace ae {

namespace fs = std::filesystem;

// ------------------------------------------------------------------ xml

namespace xml {

const std::string* Node::attr(const char* k) const {
    auto it = attrs.find(k);
    return it == attrs.end() ? nullptr : &it->second;
}

float Node::num(const char* k, float def) const {
    const std::string* v = attr(k);
    if (!v || v->empty()) return def;
    const char* s = v->c_str();
    char* end = nullptr;
    float f = (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? float(std::strtoul(s, &end, 16))
                                                             : std::strtof(s, &end);
    return end == s ? def : f;
}

namespace {

struct Parser {
    const std::string& t;
    size_t p = 0;
    std::string err;

    bool eof() const { return p >= t.size(); }
    bool starts(const char* s) const { return t.compare(p, std::strlen(s), s) == 0; }
    void skip_ws() {
        while (!eof() && std::isspace(static_cast<unsigned char>(t[p]))) ++p;
    }
    bool skip_past(const char* s) {
        size_t q = t.find(s, p);
        if (q == std::string::npos) return false;
        p = q + std::strlen(s);
        return true;
    }
    static std::string unescape(const std::string& s) {
        std::string o;
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] != '&') {
                o += s[i];
                continue;
            }
            size_t e = s.find(';', i);
            if (e == std::string::npos) {
                o += s[i];
                continue;
            }
            std::string ent = s.substr(i + 1, e - i - 1);
            if (ent == "amp") o += '&';
            else if (ent == "lt") o += '<';
            else if (ent == "gt") o += '>';
            else if (ent == "quot") o += '"';
            else if (ent == "apos") o += '\'';
            else if (!ent.empty() && ent[0] == '#') o += char(std::strtol(ent.c_str() + 1 + (ent[1] == 'x'), nullptr, ent[1] == 'x' ? 16 : 10));
            else o += "&" + ent + ";";
            i = e;
        }
        return o;
    }
    std::string name() {
        size_t s = p;
        while (!eof() && (std::isalnum(static_cast<unsigned char>(t[p])) || t[p] == '_' || t[p] == '-' ||
                          t[p] == ':' || t[p] == '.'))
            ++p;
        return t.substr(s, p - s);
    }
    // Skips text, comments, declarations; stops at '<' of a tag or close.
    bool skip_misc() {
        for (;;) {
            while (!eof() && t[p] != '<') ++p;
            if (eof()) return true;
            if (starts("<!--")) {
                if (!skip_past("-->")) return fail("unterminated comment");
            } else if (starts("<?")) {
                if (!skip_past("?>")) return fail("unterminated declaration");
            } else if (starts("<![CDATA[")) {
                if (!skip_past("]]>")) return fail("unterminated CDATA");
            } else if (starts("<!")) {
                if (!skip_past(">")) return fail("unterminated declaration");
            } else {
                return true;
            }
        }
    }
    bool fail(const std::string& m) {
        if (err.empty()) {
            size_t line = size_t(std::count(t.begin(), t.begin() + long(std::min(p, t.size())), '\n')) + 1;
            err = m + " (line " + std::to_string(line) + ")";
        }
        return false;
    }
    bool element(Node& n, int depth) {
        if (depth > 64) return fail("nesting too deep");
        ++p; // '<'
        n.name = name();
        if (n.name.empty()) return fail("missing tag name");
        for (;;) {
            skip_ws();
            if (eof()) return fail("unterminated tag <" + n.name + ">");
            if (starts("/>")) {
                p += 2;
                return true;
            }
            if (t[p] == '>') {
                ++p;
                break;
            }
            std::string k = name();
            if (k.empty()) return fail("bad attribute in <" + n.name + ">");
            skip_ws();
            if (eof() || t[p] != '=') return fail("missing '=' after " + k);
            ++p;
            skip_ws();
            if (eof() || (t[p] != '"' && t[p] != '\'')) return fail("unquoted value for " + k);
            char q = t[p++];
            size_t e = t.find(q, p);
            if (e == std::string::npos) return fail("unterminated value for " + k);
            n.attrs[k] = unescape(t.substr(p, e - p));
            p = e + 1;
        }
        for (;;) {
            if (!skip_misc()) return false;
            if (eof()) return fail("missing </" + n.name + ">");
            if (starts("</")) {
                p += 2;
                std::string c = name();
                if (c != n.name) return fail("</" + c + "> closes <" + n.name + ">");
                skip_ws();
                if (eof() || t[p] != '>') return fail("bad closing tag");
                ++p;
                return true;
            }
            n.children.emplace_back();
            if (!element(n.children.back(), depth + 1)) return false;
        }
    }
};

} // namespace

bool parse(const std::string& text, Node& root, std::string& error) {
    Parser ps{text, 0, {}};
    if (!ps.skip_misc() || ps.eof()) {
        error = ps.err.empty() ? "no root element" : ps.err;
        return false;
    }
    root = Node{};
    if (!ps.element(root, 0)) {
        error = ps.err;
        return false;
    }
    return true;
}

} // namespace xml

// ------------------------------------------------------------------ layout

namespace layout {

namespace {

Rect read_bounds(const xml::Node& n, bool* found = nullptr) {
    for (const auto& c : n.children) {
        if (c.name != "bounds") continue;
        if (found) *found = true;
        Rect r;
        if (c.attr("left") || c.attr("right") || c.attr("top") || c.attr("bottom")) {
            float l = c.num("left", 0), tp = c.num("top", 0);
            r = {l, tp, c.num("right", 1) - l, c.num("bottom", 1) - tp};
        } else {
            r = {c.num("x", 0), c.num("y", 0), c.num("width", 1), c.num("height", 1)};
        }
        r.w = std::max(r.w, 0.0f);
        r.h = std::max(r.h, 0.0f);
        return r;
    }
    if (found) *found = false;
    return {0, 0, 1, 1};
}

Rgba read_color(const xml::Node& n) {
    for (const auto& c : n.children)
        if (c.name == "color")
            return {std::clamp(c.num("red", 1), 0.0f, 1.0f), std::clamp(c.num("green", 1), 0.0f, 1.0f),
                    std::clamp(c.num("blue", 1), 0.0f, 1.0f), std::clamp(c.num("alpha", 1), 0.0f, 1.0f)};
    return {};
}

// An item's orientation as clockwise degrees (0, 90, 180, 270): MAME's
// rotate attribute, flipx and flipy together being a half turn.
int read_rotate(const xml::Node& n) {
    for (const auto& c : n.children)
        if (c.name == "orientation") {
            int rot = ((int(c.num("rotate", 0)) / 90) % 4 + 4) % 4 * 90;
            bool fx = c.attr("flipx") && *c.attr("flipx") == "yes";
            bool fy = c.attr("flipy") && *c.attr("flipy") == "yes";
            if (fx && fy) rot = (rot + 180) % 360;
            return rot;
        }
    return 0;
}

Rect unite(const Rect& a, const Rect& b) {
    float l = std::min(a.x, b.x), t = std::min(a.y, b.y);
    return {l, t, std::max(a.right(), b.right()) - l, std::max(a.bottom(), b.bottom()) - t};
}

Rgba mul(const Rgba& a, const Rgba& b) { return {a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a}; }

bool legacy_item(const std::string& name) {
    return name == "backdrop" || name == "overlay" || name == "bezel" || name == "cpanel" || name == "marquee";
}

bool parse_blend(const std::string* s, Blend& out) {
    if (!s) return false;
    if (*s == "add") out = Blend::Add;
    else if (*s == "multiply") out = Blend::Multiply;
    else out = Blend::Alpha;
    return true;
}

struct Builder {
    const std::map<std::string, const xml::Node*>& groups;
    Layout& lay;
    View& view;
    std::string err;

    // Reads the items under `n` into `out`, in the group's own units.
    bool items(const xml::Node& n, std::vector<Item>& out, const std::string& collection, int depth) {
        if (depth > 16) {
            err = "groups nested too deep";
            return false;
        }
        for (const auto& c : n.children) {
            if (c.name == "collection") {
                std::string name = c.attr("name") ? *c.attr("name") : "";
                if (!name.empty() && std::find(view.collections.begin(), view.collections.end(), name) ==
                                         view.collections.end()) {
                    view.collections.push_back(name);
                    if (c.attr("visible") && *c.attr("visible") == "no") view.hidden_by_default.push_back(name);
                }
                if (!items(c, out, name.empty() ? collection : name, depth)) return false;
            } else if (c.name == "screen") {
                Item it;
                it.screen = true;
                it.bounds = read_bounds(c);
                it.color = read_color(c);
                parse_blend(c.attr("blend"), it.blend);
                it.collection = collection;
                out.push_back(it);
            } else if (c.name == "element" || legacy_item(c.name)) {
                // The older item names (backdrop, overlay, bezel, cpanel,
                // marquee) still found in many artwork files are elements
                // named by `element`, with their own default blending: MAME
                // adds backdrops and multiplies overlays.
                const bool legacy = c.name != "element";
                Item it;
                const char* key = legacy ? "element" : "ref";
                it.element = c.attr(key) ? *c.attr(key) : "";
                if (!lay.element(it.element)) continue; // unknown element: skipped like MAME warns
                it.bounds = read_bounds(c);
                it.color = read_color(c);
                if (c.name == "backdrop") it.blend = Blend::Add;
                if (c.name == "overlay") it.blend = Blend::Multiply;
                parse_blend(c.attr("blend"), it.blend);
                it.rotate = read_rotate(c);
                it.collection = collection;
                if (c.attr("name")) it.name = *c.attr("name");
                if (c.attr("inputtag")) it.inputtag = *c.attr("inputtag");
                it.inputmask = uint32_t(c.num("inputmask", 0));
                it.inputraw = c.attr("inputraw") && *c.attr("inputraw") == "1";
                out.push_back(it);
            } else if (c.name == "group") {
                std::string ref = c.attr("ref") ? *c.attr("ref") : "";
                auto g = groups.find(ref);
                if (g == groups.end()) continue;
                std::vector<Item> sub;
                if (!items(*g->second, sub, collection, depth + 1)) return false;
                if (sub.empty()) continue;
                bool own = false;
                Rect gb = read_bounds(*g->second, &own);
                if (!own) {
                    gb = sub[0].bounds;
                    for (const auto& s : sub) gb = unite(gb, s.bounds);
                }
                Rect dst = read_bounds(c);
                Rgba col = read_color(c);
                Blend bl{};
                bool force_blend = parse_blend(c.attr("blend"), bl);
                const float sx = gb.w > 0 ? dst.w / gb.w : 1, sy = gb.h > 0 ? dst.h / gb.h : 1;
                for (auto s : sub) {
                    s.bounds = {dst.x + (s.bounds.x - gb.x) * sx, dst.y + (s.bounds.y - gb.y) * sy, s.bounds.w * sx,
                                s.bounds.h * sy};
                    s.color = mul(s.color, col);
                    if (force_blend) s.blend = bl;
                    out.push_back(s);
                }
            }
        }
        return true;
    }
};

} // namespace

const Element* Layout::element(const std::string& name) const {
    auto it = elements.find(name);
    return it == elements.end() ? nullptr : &it->second;
}

const View* Layout::view(const std::string& name) const {
    for (const auto& v : views)
        if (v.name == name) return &v;
    return nullptr;
}

bool parse(const std::string& text, Layout& out, std::string& error) {
    xml::Node root;
    if (!xml::parse(text, root, error)) return false;
    if (root.name != "mamelayout") {
        error = "not a MAME layout";
        return false;
    }
    out = Layout{};
    std::map<std::string, const xml::Node*> groups;
    for (const auto& n : root.children) {
        if (n.name == "group" && n.attr("name")) groups[*n.attr("name")] = &n;
        if (n.name != "element" || !n.attr("name")) continue;
        Element e;
        e.name = *n.attr("name");
        e.defstate = int(n.num("defstate", 0));
        bool any = false;
        for (const auto& c : n.children) {
            Component part;
            if (c.name == "image") {
                part.kind = Component::Image;
                part.file = c.attr("file") ? *c.attr("file") : "";
                if (c.attr("alphafile")) part.alphafile = *c.attr("alphafile");
                if (part.file.empty()) continue;
            } else if (c.name == "rect") {
                part.kind = Component::Box;
            } else {
                continue; // disk, text, led...: not drawn
            }
            part.bounds = read_bounds(c, &part.has_bounds);
            part.color = read_color(c);
            if (c.attr("state")) part.state = int(c.num("state", -1));
            if (part.has_bounds) {
                e.extent = any ? unite(e.extent, part.bounds) : part.bounds;
                any = true;
            }
            e.parts.push_back(part);
        }
        out.elements[e.name] = e;
    }
    for (const auto& n : root.children) {
        if (n.name != "view") continue;
        View v;
        v.name = n.attr("name") ? *n.attr("name") : "View " + std::to_string(out.views.size() + 1);
        Builder b{groups, out, v, {}};
        if (!b.items(n, v.items, "", 0)) {
            error = b.err;
            return false;
        }
        for (const auto& it : v.items)
            if (it.screen) {
                v.has_screen = true;
                v.screen = it.bounds;
                break;
            }
        if (v.has_screen) out.views.push_back(std::move(v));
    }
    if (out.views.empty()) {
        error = "no view with a screen";
        return false;
    }
    return true;
}

Rect extent(const View& v, const std::vector<std::string>& hidden) {
    Rect r = v.screen;
    for (const auto& it : v.items) {
        if (!it.collection.empty() && std::find(hidden.begin(), hidden.end(), it.collection) != hidden.end())
            continue;
        r = unite(r, it.bounds);
    }
    return r;
}

int item_state(const Item& it, const Element& e, uint32_t port, const std::function<int(const std::string&)>& output) {
    if (!it.name.empty() && output) {
        const int v = output(it.name);
        if (v >= 0) return v;
    }
    if (it.inputtag.empty() || it.inputmask == 0) return e.defstate;
    uint32_t v = port & it.inputmask;
    if (!it.inputraw) return v ? 1 : 0;
    uint32_t m = it.inputmask;
    while ((m & 1) == 0) {
        m >>= 1;
        v >>= 1;
    }
    return int(v);
}

} // namespace layout

// ------------------------------------------------------------------ files

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool ends_with(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    return s.size() >= n && lower(s.substr(s.size() - n)) == suffix;
}

} // namespace

bool ArtworkFiles::open(const std::string& path) {
    path_.clear();
    names_.clear();
    std::error_code ec;
    const fs::path dir = path_from_utf8(path);
    if (fs::is_directory(dir, ec)) {
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file(ec)) names_.push_back(path_to_utf8(e.path().filename()));
        zip_ = false;
    } else {
        ZipReader reader;
        if (!reader.open(dir)) return false;
        mz_zip_archive& z = *reader.get();
        for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); ++i) {
            char name[512];
            if (mz_zip_reader_is_file_a_directory(&z, i)) continue;
            mz_zip_reader_get_filename(&z, i, name, sizeof name);
            names_.push_back(name);
        }
        zip_ = true;
    }
    bool has_lay = std::any_of(names_.begin(), names_.end(), [](const std::string& n) { return ends_with(n, ".lay"); });
    if (!has_lay) {
        names_.clear();
        return false;
    }
    path_ = path;
    return true;
}

bool ArtworkFiles::read(const std::string& name, std::vector<uint8_t>& out) const {
    out.clear();
    if (path_.empty()) return false;
    // Names are matched without case, like MAME on Windows.
    std::string want = lower(name), real;
    for (const auto& n : names_)
        if (lower(n) == want) real = n;
    if (real.empty()) return false;
    if (!zip_) {
        std::ifstream f(path_from_utf8(path_) / path_from_utf8(real), std::ios::binary);
        if (!f) return false;
        out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        return true;
    }
    ZipReader reader;
    if (!reader.open(path_from_utf8(path_))) return false;
    size_t size = 0;
    void* p = mz_zip_reader_extract_file_to_heap(reader.get(), real.c_str(), &size, 0);
    if (!p) return false;
    out.assign(static_cast<uint8_t*>(p), static_cast<uint8_t*>(p) + size);
    mz_free(p);
    return true;
}

bool ArtworkFiles::layout_text(std::string& out) const {
    std::string pick;
    for (const auto& n : names_)
        if (ends_with(n, ".lay") && (pick.empty() || lower(n) == "default.lay")) pick = n;
    std::vector<uint8_t> data;
    if (pick.empty() || !read(pick, data)) return false;
    out.assign(data.begin(), data.end());
    return true;
}

} // namespace ae
