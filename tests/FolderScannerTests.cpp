// Minimal test runner (no framework): returns non-zero if any check fails.
#include "FolderScanner.h"
#include "FolderWatcher.h"
#include "Playlist.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK( cond )                                                    \
	do                                                                   \
	{                                                                    \
		if( !( cond ) )                                                  \
		{                                                                \
			std::printf( "FALHOU %s:%d  %s\n", __FILE__, __LINE__, #cond ); \
			++failures;                                                  \
		}                                                                \
	} while( 0 )

static void TestNaturalOrder()
{
	CHECK( NaturalLess( "2_agenda.png", "10_aviso.png" ) );
	CHECK( !NaturalLess( "10_aviso.png", "2_agenda.png" ) );
	CHECK( NaturalLess( "01_a.png", "02_a.png" ) );
	CHECK( NaturalLess( "Aviso.png", "batismo.png" ) );// case-insensitive
	CHECK( NaturalLess( "aviso 2.png", "aviso 10.png" ) );
	CHECK( NaturalLess( "a.png", "a1.png" ) );
	CHECK( !NaturalLess( "x.png", "x.png" ) );
}

static void Touch( const fs::path& path )
{
	std::ofstream( path ) << "x";
}

static void TestScanFolder()
{
	fs::path dir = fs::temp_directory_path() / "slideshow_tests_folder";
	fs::remove_all( dir );
	fs::create_directories( dir / "subpasta.png" );// directory with image-like name: ignored
	Touch( dir / "10_fim.PNG" );
	Touch( dir / "2_meio.jpg" );
	Touch( dir / "1_início.jpeg" );// accented name (UTF-8)
	Touch( dir / "._2_meio.jpg" ); // macOS metadata file: ignored
	Touch( dir / ".oculto.png" );
	Touch( dir / "notas.txt" );
	Touch( dir / "sem_extensao" );

	// Any file in the folder selects the whole folder.
	std::vector< ImageFile > files = ScanImageFolder( ( dir / "2_meio.jpg" ).u8string() );
	CHECK( files.size() == 3 );
	if( files.size() == 3 )
	{
		CHECK( FileNameOf( files[ 0 ].path ) == "1_início.jpeg" );
		CHECK( FileNameOf( files[ 1 ].path ) == "2_meio.jpg" );
		CHECK( FileNameOf( files[ 2 ].path ) == "10_fim.PNG" );
	}

	// Selecting the folder itself also works.
	CHECK( ScanImageFolder( dir.u8string() ).size() == 3 );
	if( files.size() == 3 )
		CHECK( files[ 2 ].size == 1 && files[ 2 ].modified != 0 );
	// Missing folder / empty path: no crash, no files.
	CHECK( ScanImageFolder( ( dir / "nao_existe" / "x.png" ).u8string() ).empty() );
	CHECK( ScanImageFolder( "" ).empty() );

	fs::remove_all( dir );
}

static std::vector< ImageFile > Names( std::initializer_list< const char* > names )
{
	std::vector< ImageFile > files;
	for( const char* name : names )
		files.push_back( { name, 1, 1 } );
	return files;
}

static std::string Joined( const std::vector< ImageFile >& files )
{
	std::string all;
	for( const ImageFile& f : files )
		all += f.path;
	return all;
}

static bool SameSet( std::vector< ImageFile > a, std::vector< ImageFile > b )
{
	auto byPath = []( const ImageFile& x, const ImageFile& y ) { return x.path < y.path; };
	std::sort( a.begin(), a.end(), byPath );
	std::sort( b.begin(), b.end(), byPath );
	return a == b;
}

static void TestPlaylist()
{
	std::mt19937 rng( 1234 );
	std::vector< ImageFile > folder = Names( { "a", "b", "c", "d", "e" } );

	CHECK( FindFile( folder, "c" ) == 2 );
	CHECK( FindFile( folder, "x" ) == -1 );

	// A new round has every image once and never opens with the one that just played.
	for( int i = 0; i < 200; ++i )
	{
		std::vector< ImageFile > round = NewRound( folder, "c", rng );
		CHECK( SameSet( round, folder ) );
		CHECK( round[ 0 ].path != "c" );
	}
	CHECK( Joined( NewRound( Names( { "a" } ), "a", rng ) ) == "a" );// nothing else to pick
	CHECK( NewRound( {}, "a", rng ).empty() );

	// Switching to random keeps the image on air first.
	for( int i = 0; i < 50; ++i )
	{
		std::vector< ImageFile > shuffled = ShuffledAfter( folder, "d", rng );
		CHECK( shuffled[ 0 ].path == "d" );
		CHECK( SameSet( shuffled, folder ) );
	}
	CHECK( SameSet( ShuffledAfter( folder, "", rng ), folder ) );

	// Folder change in random order: old order kept, removed files gone, new ones after "on air".
	std::vector< ImageFile > playlist = Names( { "d", "b", "e", "a", "c" } );
	std::vector< ImageFile > scanned  = Names( { "a", "b", "c", "e", "f", "g" } );// "d" removed
	scanned[ 0 ].size                 = 99;// "a" replaced
	for( int i = 0; i < 50; ++i )
	{
		std::vector< ImageFile > merged = MergeShuffled( playlist, scanned, "e", rng );
		CHECK( SameSet( merged, scanned ) );
		std::string order;
		for( const ImageFile& f : merged )
			if( f.path != "f" && f.path != "g" )
				order += f.path;
		CHECK( order == "beac" );
		CHECK( FindFile( merged, "f" ) > FindFile( merged, "e" ) );
		CHECK( FindFile( merged, "g" ) > FindFile( merged, "e" ) );
		CHECK( merged[ size_t( FindFile( merged, "a" ) ) ].size == 99 );// new size/date taken
	}
	CHECK( MergeShuffled( playlist, {}, "e", rng ).empty() );
}

// Waits up to `seconds` for the watcher to report a change.
static bool WaitChange( FolderWatcher& watcher, std::vector< ImageFile >& files, double seconds )
{
	auto end = std::chrono::steady_clock::now() + std::chrono::duration< double >( seconds );
	while( std::chrono::steady_clock::now() < end )
	{
		if( watcher.TakeChange( files ) )
			return true;
		std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
	}
	return false;
}

static void TestWatcher()
{
	fs::path dir = fs::temp_directory_path() / "slideshow_tests_watcher";
	fs::remove_all( dir );
	fs::create_directories( dir );
	Touch( dir / "1.png" );

	FolderWatcher watcher( std::chrono::milliseconds( 50 ) );
	std::vector< ImageFile > files = ScanImageFolder( dir.u8string() );
	watcher.Watch( dir.u8string(), files );

	// Nothing changed: nothing reported.
	CHECK( !WaitChange( watcher, files, 0.3 ) );

	// A new image is reported (after two equal scans).
	Touch( dir / "2.png" );
	CHECK( WaitChange( watcher, files, 2.0 ) && files.size() == 2 );

	// A removed image too.
	fs::remove( dir / "1.png" );
	CHECK( WaitChange( watcher, files, 2.0 ) && files.size() == 1 && FileNameOf( files[ 0 ].path ) == "2.png" );

	// Other files do not count.
	Touch( dir / "notas.txt" );
	CHECK( !WaitChange( watcher, files, 0.3 ) );

	// Watching nothing: no reports.
	watcher.Watch( "", {} );
	Touch( dir / "3.png" );
	CHECK( !WaitChange( watcher, files, 0.3 ) );

	fs::remove_all( dir );
}

int main()
{
	TestNaturalOrder();
	TestScanFolder();
	TestPlaylist();
	TestWatcher();
	if( failures == 0 )
		std::printf( "OK: todos os testes passaram\n" );
	return failures == 0 ? 0 : 1;
}
