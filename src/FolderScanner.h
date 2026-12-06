#pragma once
#include <cstdint>
#include <string>
#include <vector>

// One image of the folder. Size and modification time tell when a file was replaced or is still
// being copied.
struct ImageFile
{
	std::string path;// UTF-8
	uintmax_t size   = 0;
	int64_t modified = 0;// file system clock ticks, only compared for equality

	bool operator==( const ImageFile& other ) const
	{
		return path == other.path && size == other.size && modified == other.modified;
	}
	bool operator!=( const ImageFile& other ) const { return !( *this == other ); }
};

// Lists the images that live in the same folder as `anyFileInFolder` (UTF-8 path).
// Result: sorted in natural order ("2_x.png" before "10_x.png"), case-insensitive.
// Hidden files (".*", including macOS "._" metadata files) are ignored.
std::vector< ImageFile > ScanImageFolder( const std::string& anyFileInFolder );

// Natural, case-insensitive "a < b" for file names.
bool NaturalLess( const std::string& a, const std::string& b );

// File name without folder, for log messages.
std::string FileNameOf( const std::string& path );

// Extensions accepted by the plugin (lowercase, without dot).
const std::vector< std::string >& SupportedImageExtensions();
