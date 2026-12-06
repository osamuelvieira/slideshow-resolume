// Minimal test runner (no framework): returns non-zero if any check fails.
#include "FolderScanner.h"
#include "Library.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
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
	std::vector< std::string > files = ScanImageFolder( ( dir / "2_meio.jpg" ).u8string() );
	CHECK( files.size() == 3 );
	if( files.size() == 3 )
	{
		CHECK( FileNameOf( files[ 0 ] ) == "1_início.jpeg" );
		CHECK( FileNameOf( files[ 1 ] ) == "2_meio.jpg" );
		CHECK( FileNameOf( files[ 2 ] ) == "10_fim.PNG" );
	}

	// Selecting the folder itself also works.
	CHECK( ScanImageFolder( dir.u8string() ).size() == 3 );
	// Missing folder / empty path: no crash, no files.
	CHECK( ScanImageFolder( ( dir / "nao_existe" / "x.png" ).u8string() ).empty() );
	CHECK( ScanImageFolder( "" ).empty() );

	fs::remove_all( dir );
}

static void TestLibrary()
{
	fs::path lib = fs::temp_directory_path() / "slideshow_tests_library";
	fs::remove_all( lib );
	fs::create_directories( lib / "Domingo noite" );
	fs::create_directories( lib / "Domingo manha" );
	fs::create_directories( lib / "Santa Ceia" );
	fs::create_directories( lib / ".oculta" );
	Touch( lib / "Domingo manha" / "01.png" );
	Touch( lib / "Domingo manha" / "02.jpg" );
	Touch( lib / "solto.png" );// files directly in the library are not folders

	std::vector< LibraryFolder > folders = ListLibrary( lib.u8string() );
	CHECK( folders.size() == 3 );
	if( folders.size() == 3 )
	{
		CHECK( folders[ 0 ].name == "Domingo manha" );
		CHECK( folders[ 0 ].imageCount == 2 );
		CHECK( folders[ 1 ].name == "Domingo noite" );
		CHECK( folders[ 1 ].imageCount == 0 );
		CHECK( folders[ 2 ].name == "Santa Ceia" );
	}

	// Option values: stable, non-zero, distinct, exactly representable.
	CHECK( FolderOptionValue( "Domingo manha" ) == FolderOptionValue( "Domingo manha" ) );
	CHECK( FolderOptionValue( "Domingo manha" ) != FolderOptionValue( "Domingo noite" ) );
	CHECK( FolderOptionValue( "" ) != 0.0f );
	float v = FolderOptionValue( "Santa Ceia" );
	CHECK( v == float( int( v ) ) && v > 0.0f && v < 16777216.0f );

	// Missing library: empty list; EnsureFolderExists creates it.
	fs::path missing = lib / "nova" / "biblioteca";
	CHECK( ListLibrary( missing.u8string() ).empty() );
	CHECK( EnsureFolderExists( missing.u8string() ) );
	CHECK( fs::is_directory( missing ) );
	CHECK( !EnsureFolderExists( "" ) );

	CHECK( !DefaultLibraryPath().empty() );

	fs::remove_all( lib );
}

int main()
{
	TestNaturalOrder();
	TestScanFolder();
	TestLibrary();
	if( failures == 0 )
		std::printf( "OK: todos os testes passaram\n" );
	return failures == 0 ? 0 : 1;
}
