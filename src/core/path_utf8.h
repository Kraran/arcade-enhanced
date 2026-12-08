// File names and UTF-8.
//
// Inside the program every path held in a std::string is UTF-8: what SDL gives
// (SDL_GetBasePath, SDL_GetPrefPath, dropped files, the file dialog, the
// environment, argv through SDL_main) and what it takes (SDL_SavePNG, ...).
// On Windows the narrow file functions (fopen, ifstream(std::string), the
// std::filesystem::path(std::string) constructor, miniz's file functions...)
// read a std::string in the ANSI code page instead: "C:\Users\François\..."
// is fine with a French code page but breaks as soon as a name holds a
// character the code page lacks (日本), and path::string() can even throw.
// These helpers are the only crossing points: use them for every conversion
// between a UTF-8 std::string and a std::filesystem::path or a FILE*.
#pragma once

#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ae {

// UTF-8 text -> path. An invalid sequence gives an empty path, never an
// exception.
std::filesystem::path path_from_utf8(std::string_view s);

// Path -> UTF-8 text (never the ANSI code page). Empty if it cannot be
// converted.
std::string path_to_utf8(const std::filesystem::path& p);

// fopen() for a path of any alphabet (_wfopen_s on Windows). Null on failure.
// The mode is plain ASCII: "rb", "wb"...
std::FILE* open_file(const std::filesystem::path& p, const char* mode);

// main()'s arguments as UTF-8. On Windows the argv of a console program is
// in the ANSI code page: they are rebuilt from the command line in UTF-16.
// Elsewhere they are copied as they are. (With SDL_main, argv is already
// UTF-8: no need for this in the application.)
std::vector<std::string> command_line_utf8(int argc, char** argv);

} // namespace ae
