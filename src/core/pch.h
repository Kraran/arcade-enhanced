// Standard headers precompiled for ae_core (AE_PCH in CMakeLists.txt). Only
// headers that never change: one of ours here would rebuild everything each
// time it is edited. Each file still includes what it uses: GCC builds
// without this one, and the CI would catch a missing include.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
