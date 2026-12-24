// Interface languages: the same list as Swarm Attack, each with its flag.
// The French text is the key; English is written next to it in the code
// (T(fr, en)) and the other languages come from the table in lang_text.cpp.
#pragma once

#include <string>

namespace ae {

struct Language {
    const char* id;   // saved in settings.ini
    const char* name; // in the language itself
};

inline constexpr int kLanguageCount = 13;
inline constexpr int kEnglish = 0;
inline constexpr int kFrench = 1;
inline constexpr int kTurkish = 12;
extern const Language kLanguages[kLanguageCount];

// Index in kLanguages, French when the id is unknown.
int language_index(const std::string& id);

// The text in language lang. English when a line has no translation yet.
const char* translate(int lang, const char* fr, const char* en);

// "1re place", "2nd place", "3. Platz"...: a rank (0 = first) in the top 10.
std::string place_text(int lang, int rank);

// "avril 1978", "April 1978", "abril de 1978"...: month is 1 to 12.
std::string month_text(int lang, int year, int month);

// Lines of the table with an empty or missing translation (for the tests).
int translation_gaps();
// Number of lines in the table.
int translation_count();
// Whether the table has a line for this French text.
bool has_translation(const char* fr);

} // namespace ae
