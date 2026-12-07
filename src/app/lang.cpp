#include "lang.h"

#include "lang_text.h"

#include <string_view>
#include <unordered_map>

namespace ae {

// Same order as Swarm Attack's language list.
const Language kLanguages[kLanguageCount] = {
    {"en", "English"},   {"fr", "Français"}, {"es", "Español"}, {"pt", "Português"}, {"de", "Deutsch"},
    {"it", "Italiano"},  {"da", "Dansk"},    {"nl", "Nederlands"}, {"no", "Norsk"}, {"pl", "Polski"},
    {"ru", "Русский"},   {"sv", "Svenska"},  {"tr", "Türkçe"},
};

int language_index(const std::string& id) {
    for (int i = 0; i < kLanguageCount; ++i)
        if (id == kLanguages[i].id) return i;
    return kFrench;
}

namespace {

// The same French word can have two English meanings ("Retour": Back, or the
// Backspace key), so a line is found by both texts.
std::string key_of(std::string_view fr, std::string_view en) {
    std::string k(fr);
    k += '\x1f';
    k += en;
    return k;
}

const std::unordered_map<std::string, const lang_detail::Row*>& table() {
    static const auto map = [] {
        std::unordered_map<std::string, const lang_detail::Row*> m;
        for (size_t i = 0; i < lang_detail::kRowCount; ++i)
            m.emplace(key_of(lang_detail::kRows[i].fr, lang_detail::kRows[i].en), &lang_detail::kRows[i]);
        return m;
    }();
    return map;
}

} // namespace

const char* translate(int lang, const char* fr, const char* en) {
    if (lang == kFrench) return fr;
    if (lang <= kEnglish || lang >= kLanguageCount) return en;
    const auto& t = table();
    auto it = t.find(key_of(fr, en));
    if (it == t.end()) return en;
    const char* s = it->second->other[lang - 2];
    return s && *s ? s : en;
}

bool has_translation(const char* fr) {
    for (size_t i = 0; i < lang_detail::kRowCount; ++i)
        if (std::string_view(lang_detail::kRows[i].fr) == fr) return true;
    return false;
}

int translation_count() { return int(lang_detail::kRowCount); }

int translation_gaps() {
    int gaps = 0;
    for (size_t i = 0; i < lang_detail::kRowCount; ++i)
        for (const char* s : lang_detail::kRows[i].other)
            if (!s || !*s) ++gaps;
    return gaps;
}

std::string place_text(int lang, int rank) {
    const int n = rank + 1;
    const std::string k = std::to_string(n);
    switch (lang) {
    case kEnglish: {
        const int t = n % 100;
        const char* suffix = t >= 11 && t <= 13 ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
        return k + suffix + " place";
    }
    case kFrench: return (n == 1 ? std::string("1re") : k + "e") + " place";
    case 2: return k + ".º puesto";                 // es
    case 3: return k + ".º lugar";                  // pt
    case 4: return k + ". Platz";                   // de
    case 5: return k + "° posto";                   // it
    case 6: return k + ". plads";                   // da
    case 7: return k + "e plaats";                  // nl
    case 8: return k + ". plass";                   // no
    case 9: return k + ". miejsce";                 // pl
    case 10: return k + "-е место";                 // ru
    case 11: return k + (n % 10 == 1 || n % 10 == 2 ? ":a" : ":e") + " plats"; // sv
    case kTurkish: return k + ". sıra";
    default: return k;
    }
}

} // namespace ae
