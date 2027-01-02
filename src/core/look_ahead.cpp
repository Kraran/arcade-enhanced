#include "core/look_ahead.h"

namespace ae {

int frames_ahead(std::string_view id) {
    if (id == "mouncrst" || id == "gorf" || id == "shollow" || id == "llander") return 0;
    if (id == "galaga") return 2; // its fighter moves at the third picture, its shots come at the fourth
    return 1;
}

} // namespace ae
