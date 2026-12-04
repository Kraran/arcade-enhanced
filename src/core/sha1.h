#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace ae {

// Returns the SHA-1 digest of `data` as 40 lowercase hex characters.
std::string sha1_hex(const uint8_t* data, size_t size);

} // namespace ae
