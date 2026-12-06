#pragma once
#include <string>
#include <vector>

// Lists the images that live in the same folder as `anyFileInFolder` (UTF-8 path).
// Result: UTF-8 paths, sorted in natural order ("2_x.png" before "10_x.png"), case-insensitive.
// Hidden files (".*", including macOS "._" metadata files) are ignored.
std::vector< std::string > ScanImageFolder( const std::string& anyFileInFolder );

// Natural, case-insensitive "a < b" for file names.
bool NaturalLess( const std::string& a, const std::string& b );

// File name without folder, for log messages.
std::string FileNameOf( const std::string& path );

// Extensions accepted by the plugin (lowercase, without dot).
const std::vector< std::string >& SupportedImageExtensions();
