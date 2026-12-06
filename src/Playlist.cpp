#include "Playlist.h"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

int FindFile( const std::vector< ImageFile >& files, const std::string& path )
{
	for( size_t i = 0; i < files.size(); ++i )
		if( files[ i ].path == path )
			return int( i );
	return -1;
}

static int RandomInt( int min, int max, std::mt19937& rng )
{
	return std::uniform_int_distribution< int >( min, max )( rng );
}

std::vector< ImageFile > NewRound( std::vector< ImageFile > files, const std::string& notFirst, std::mt19937& rng )
{
	std::shuffle( files.begin(), files.end(), rng );
	if( files.size() > 1 && files[ 0 ].path == notFirst )
		std::swap( files[ 0 ], files[ size_t( RandomInt( 1, int( files.size() ) - 1, rng ) ) ] );
	return files;
}

std::vector< ImageFile > ShuffledAfter( std::vector< ImageFile > files, const std::string& first, std::mt19937& rng )
{
	int at = FindFile( files, first );
	if( at > 0 )
		std::swap( files[ 0 ], files[ size_t( at ) ] );
	std::shuffle( files.begin() + ( at >= 0 ? 1 : 0 ), files.end(), rng );
	return files;
}

std::vector< ImageFile > MergeShuffled( const std::vector< ImageFile >& playlist, const std::vector< ImageFile >& scanned,
                                        const std::string& onAir, std::mt19937& rng )
{
	std::unordered_map< std::string, const ImageFile* > byPath;
	for( const ImageFile& file : scanned )
		byPath[ file.path ] = &file;

	std::vector< ImageFile > merged;
	std::unordered_set< std::string > kept;
	for( const ImageFile& old : playlist )
	{
		auto found = byPath.find( old.path );
		if( found == byPath.end() || !kept.insert( old.path ).second )
			continue;
		merged.push_back( *found->second );
	}

	// New files go somewhere after the image on screen (anywhere if it is gone).
	int onAirAt = FindFile( merged, onAir );
	for( const ImageFile& file : scanned )
	{
		if( kept.count( file.path ) )
			continue;
		int at = RandomInt( onAirAt + 1, int( merged.size() ), rng );
		merged.insert( merged.begin() + at, file );
	}
	return merged;
}
