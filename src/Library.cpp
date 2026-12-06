#include "Library.h"
#include "FolderScanner.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <system_error>

#ifdef _WIN32
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	include <windows.h>
#	include <shlobj.h>
#endif

namespace fs = std::filesystem;

static std::string DocumentsPath()
{
#ifdef _WIN32
	PWSTR widePath = nullptr;
	std::string result;
	if( SUCCEEDED( SHGetKnownFolderPath( FOLDERID_Documents, 0, nullptr, &widePath ) ) )
		result = fs::path( widePath ).u8string();
	CoTaskMemFree( widePath );
	if( !result.empty() )
		return result;
	if( const char* profile = std::getenv( "USERPROFILE" ) )
		return ( fs::u8path( profile ) / "Documents" ).u8string();
	return std::string();
#else
	const char* home = std::getenv( "HOME" );
	return home ? ( fs::u8path( home ) / "Documents" ).u8string() : std::string();
#endif
}

std::string DefaultLibraryPath()
{
	std::string documents = DocumentsPath();
	if( documents.empty() )
		return std::string();
	return ( fs::u8path( documents ) / "Slideshow" ).u8string();
}

bool EnsureFolderExists( const std::string& path )
{
	if( path.empty() )
		return false;
	std::error_code ec;
	fs::path folder = fs::u8path( path );
	if( fs::is_directory( folder, ec ) )
		return true;
	fs::create_directories( folder, ec );
	return fs::is_directory( folder, ec );
}

std::vector< LibraryFolder > ListLibrary( const std::string& libraryPath )
{
	std::vector< LibraryFolder > folders;
	if( libraryPath.empty() )
		return folders;

	std::error_code ec;
	for( fs::directory_iterator it( fs::u8path( libraryPath ), ec ), end; !ec && it != end; it.increment( ec ) )
	{
		std::error_code entryEc;
		if( !it->is_directory( entryEc ) )
			continue;
		LibraryFolder folder;
		folder.name = it->path().filename().u8string();
		if( folder.name.empty() || folder.name[ 0 ] == '.' )
			continue;
		folder.path       = it->path().u8string();
		folder.imageCount = int( ScanImageFolder( folder.path ).size() );
		folder.value      = FolderOptionValue( folder.name );
		folders.push_back( std::move( folder ) );
	}

	std::sort( folders.begin(), folders.end(), []( const LibraryFolder& a, const LibraryFolder& b ) {
		return NaturalLess( a.name, b.name );
	} );
	return folders;
}

float FolderOptionValue( const std::string& folderName )
{
	// FNV-1a, folded to 24 bits so the value is exactly representable as a float.
	uint32_t hash = 2166136261u;
	for( unsigned char c : folderName )
	{
		hash ^= c;
		hash *= 16777619u;
	}
	uint32_t value = ( hash ^ ( hash >> 24 ) ) & 0xFFFFFFu;
	return float( value == 0 ? 1u : value );
}
