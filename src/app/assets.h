// Files embedded in the executable at build time (tools/embed.cpp).
#pragma once

#include <cstddef>

namespace ae::assets {

struct Blob {
    const char* name; // file name without extension, e.g. "Orbitron-ExtraBold"
    const unsigned char* data;
    size_t size;
};

extern const Blob kFiles[];
extern const size_t kFileCount;

const Blob* find(const char* name);

} // namespace ae::assets
