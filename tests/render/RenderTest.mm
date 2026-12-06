// Headless FFGL host for macOS: loads the plugin, renders it offscreen and prints the colour
// at the centre and left edge of the output over time, plus the slowest frame.
//
//   render_test <plugin binary> <image folder> [tempo=1] [transicao=0.2] [segundos=4.3] [largura=400] [altura=100] [fundo=0]
//
// fundo: 0 Preto, 1 Desfocado, 2 Transparente.
// If RENDER_TEST_SNAPSHOT=<file.ppm> is set, the last frame is saved there (view/convert with
// `sips -s format png file.ppm --out file.png` on macOS).
//
// The folder's parent is used as the plugin's library and the folder is selected in "Pasta".
//
// Use with images from make_images.py to check timing, transitions, fit and frame cost.
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <dlfcn.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#define TARGET_OS_MAC 1
#include <ffgl/FFGL.h>
#include <filesystem>
#include <string>
#include <vector>
#include "Library.h"

// Must match ParamIndex in src/Slideshow.cpp.
enum : unsigned
{
	PI_FOLDER             = 0,
	PI_SLIDE_SECONDS      = 2,
	PI_TRANSITION_SECONDS = 3,
	PI_LIBRARY            = 4,
	PI_BACKGROUND         = 5,
};

static FF_Main_FuncPtr pluginMain = nullptr;

static FFMixed Call( FFUInt32 code, void* pointer, FFInstanceID instance = nullptr )
{
	FFMixed in;
	in.PointerValue = pointer;
	return pluginMain( code, in, instance );
}

static void SetFloat( FFInstanceID instance, unsigned index, float value )
{
	SetParameterStruct s;
	s.ParameterNumber = index;
	std::memcpy( &s.NewParameterValue.UIntValue, &value, sizeof( float ) );
	Call( FF_SET_PARAMETER, &s, instance );
}

static void SetText( FFInstanceID instance, unsigned index, const char* value )
{
	SetParameterStruct s;
	s.ParameterNumber                = index;
	s.NewParameterValue.PointerValue = (void*)value;
	Call( FF_SET_PARAMETER, &s, instance );
}

int main( int argc, char** argv )
{
	if( argc < 3 )
	{
		std::printf( "uso: %s <plugin> <pasta> [tempo] [transicao] [segundos] [largura] [altura]\n", argv[ 0 ] );
		return 2;
	}
	float slide      = argc > 3 ? std::atof( argv[ 3 ] ) : 1.0f;
	float transition = argc > 4 ? std::atof( argv[ 4 ] ) : 0.2f;
	double seconds   = argc > 5 ? std::atof( argv[ 5 ] ) : 4.3;
	const int W      = argc > 6 ? std::atoi( argv[ 6 ] ) : 400;
	const int H      = argc > 7 ? std::atoi( argv[ 7 ] ) : 100;
	float background = argc > 8 ? std::atof( argv[ 8 ] ) : 0.0f;

	CGLPixelFormatAttribute attributes[] = { kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core,
		                                     kCGLPFAAccelerated, (CGLPixelFormatAttribute)0 };
	CGLPixelFormatObj pixelFormat;
	GLint count;
	CGLContextObj context;
	CGLChoosePixelFormat( attributes, &pixelFormat, &count );
	CGLCreateContext( pixelFormat, nullptr, &context );
	CGLSetCurrentContext( context );

	GLuint fbo, texture;
	glGenFramebuffers( 1, &fbo );
	glBindFramebuffer( GL_FRAMEBUFFER, fbo );
	glGenTextures( 1, &texture );
	glBindTexture( GL_TEXTURE_2D, texture );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0 );
	glBindTexture( GL_TEXTURE_2D, 0 );
	glViewport( 0, 0, W, H );

	void* library = dlopen( argv[ 1 ], RTLD_NOW );
	if( !library || !( pluginMain = (FF_Main_FuncPtr)dlsym( library, "plugMain" ) ) )
	{
		std::printf( "não foi possível carregar o plugin: %s\n", dlerror() );
		return 1;
	}

	Call( FF_INITIALISE_V2, nullptr );
	FFGLViewportStruct viewport = { 0, 0, (GLuint)W, (GLuint)H };
	FFInstanceID instance       = (FFInstanceID)Call( FF_INSTANTIATE_GL, &viewport ).PointerValue;
	if( !instance )
	{
		std::printf( "FF_INSTANTIATE_GL falhou\n" );
		return 1;
	}

	std::filesystem::path folder = std::filesystem::u8path( argv[ 2 ] );
	if( !folder.has_filename() )
		folder = folder.parent_path();// tolerate a trailing slash
	std::string libraryPath = folder.parent_path().u8string();
	std::string folderName = folder.filename().u8string();

	SetFloat( instance, PI_SLIDE_SECONDS, slide );
	SetFloat( instance, PI_TRANSITION_SECONDS, transition );
	SetFloat( instance, PI_BACKGROUND, background );
	SetText( instance, PI_LIBRARY, libraryPath.c_str() );
	SetFloat( instance, PI_FOLDER, FolderOptionValue( folderName ) );

	ProcessOpenGLStruct process = {};
	process.HostFBO             = fbo;

	auto start       = std::chrono::steady_clock::now();
	double lastPrint = -1.0, worstMs = 0.0;
	for( ;; )
	{
		double t = std::chrono::duration< double >( std::chrono::steady_clock::now() - start ).count();
		if( t > seconds )
			break;

		glBindFramebuffer( GL_FRAMEBUFFER, fbo );
		auto frameStart = std::chrono::steady_clock::now();
		Call( FF_PROCESS_OPENGL, &process, instance );
		glFinish();
		double ms = std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - frameStart ).count();
		worstMs   = ms > worstMs ? ms : worstMs;
		if( ms > 8.0 )
			std::printf( "  quadro lento: %.1f ms em t=%.2f\n", ms, t );

		if( t - lastPrint >= 0.1 )
		{
			lastPrint = t;
			unsigned char centre[ 4 ], edge[ 4 ];
			glReadPixels( W / 2, H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, centre );
			glReadPixels( 2, H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, edge );
			std::printf( "t=%.1f centro=(%3d,%3d,%3d,%3d) borda=(%3d,%3d,%3d,%3d)\n", t, centre[ 0 ], centre[ 1 ], centre[ 2 ],
			             centre[ 3 ], edge[ 0 ], edge[ 1 ], edge[ 2 ], edge[ 3 ] );
		}
		std::this_thread::sleep_for( std::chrono::milliseconds( 16 ) );
	}

	if( const char* snapshot = std::getenv( "RENDER_TEST_SNAPSHOT" ) )
	{
		std::vector< unsigned char > pixels( size_t( W ) * H * 4 );
		glReadPixels( 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data() );
		if( FILE* f = std::fopen( snapshot, "wb" ) )
		{
			std::fprintf( f, "P6\n%d %d\n255\n", W, H );
			for( int y = H - 1; y >= 0; --y )// GL rows are bottom-up
				for( int x = 0; x < W; ++x )
					std::fwrite( &pixels[ ( size_t( y ) * W + x ) * 4 ], 1, 3, f );
			std::fclose( f );
			std::printf( "quadro salvo em %s\n", snapshot );
		}
	}

	Call( FF_DEINSTANTIATE_GL, nullptr, instance );
	Call( FF_DEINITIALISE, nullptr );
	std::printf( "fim: pior quadro %.1f ms\n", worstMs );
	return 0;
}
