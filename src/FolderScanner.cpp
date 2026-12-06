#include "FolderScanner.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

const std::vector< std::string >& SupportedImageExtensions()
{
	static const std::vector< std::string > extensions = { "png", "jpg", "jpeg", "bmp", "tga" };
	return extensions;
}

static char LowerAscii( char c )
{
	return ( c >= 'A' && c <= 'Z' ) ? char( c - 'A' + 'a' ) : c;
}

static bool IsDigit( char c )
{
	return c >= '0' && c <= '9';
}

bool NaturalLess( const std::string& a, const std::string& b )
{
	size_t i = 0, j = 0;
	while( i < a.size() && j < b.size() )
	{
		if( IsDigit( a[ i ] ) && IsDigit( b[ j ] ) )
		{
			// Compare whole numbers: skip leading zeros, then longer number is bigger.
			size_t si = i, sj = j;
			while( si < a.size() && a[ si ] == '0' ) ++si;
			while( sj < b.size() && b[ sj ] == '0' ) ++sj;
			size_t ei = si, ej = sj;
			while( ei < a.size() && IsDigit( a[ ei ] ) ) ++ei;
			while( ej < b.size() && IsDigit( b[ ej ] ) ) ++ej;
			size_t lenA = ei - si, lenB = ej - sj;
			if( lenA != lenB )
				return lenA < lenB;
			int cmp = a.compare( si, lenA, b, sj, lenB );
			if( cmp != 0 )
				return cmp < 0;
			// Same value: fewer leading zeros first, for a stable order ("1" < "01").
			if( ( ei - i ) != ( ej - j ) )
				return ( ei - i ) < ( ej - j );
			i = ei;
			j = ej;
			continue;
		}
		char ca = LowerAscii( a[ i ] ), cb = LowerAscii( b[ j ] );
		if( ca != cb )
			return (unsigned char)ca < (unsigned char)cb;
		++i;
		++j;
	}
	if( ( a.size() - i ) != ( b.size() - j ) )
		return ( a.size() - i ) < ( b.size() - j );
	return a < b;// identical ignoring case: fall back to exact byte order
}

std::string FileNameOf( const std::string& path )
{
	size_t slash = path.find_last_of( "/\\" );
	return slash == std::string::npos ? path : path.substr( slash + 1 );
}

static bool HasSupportedExtension( const std::string& fileName )
{
	size_t dot = fileName.find_last_of( '.' );
	if( dot == std::string::npos )
		return false;
	std::string ext = fileName.substr( dot + 1 );
	std::transform( ext.begin(), ext.end(), ext.begin(), LowerAscii );
	const auto& supported = SupportedImageExtensions();
	return std::find( supported.begin(), supported.end(), ext ) != supported.end();
}

std::vector< ImageFile > ScanImageFolder( const std::string& anyFileInFolder )
{
	std::vector< ImageFile > files;
	if( anyFileInFolder.empty() )
		return files;

	std::error_code ec;
	fs::path selected = fs::u8path( anyFileInFolder );
	fs::path folder   = fs::is_directory( selected, ec ) ? selected : selected.parent_path();

	for( fs::directory_iterator it( folder, ec ), end; !ec && it != end; it.increment( ec ) )
	{
		std::error_code fileEc;
		if( !it->is_regular_file( fileEc ) )
			continue;
		std::string name = it->path().filename().u8string();
		if( name.empty() || name[ 0 ] == '.' || !HasSupportedExtension( name ) )
			continue;
		ImageFile file;
		file.path = it->path().u8string();
		file.size = it->file_size( fileEc );
		if( fileEc )
			file.size = 0;
		auto modified = it->last_write_time( fileEc );
		file.modified = fileEc ? 0 : int64_t( modified.time_since_epoch().count() );
		files.push_back( std::move( file ) );
	}

	std::sort( files.begin(), files.end(), []( const ImageFile& a, const ImageFile& b ) {
		return NaturalLess( FileNameOf( a.path ), FileNameOf( b.path ) );
	} );
	return files;
}
