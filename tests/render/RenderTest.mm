// Headless FFGL host for macOS: loads the plugin, renders it offscreen and prints the colour
// at the centre and left edge of the output over time, plus the slowest frame.
//
//   render_test <plugin binary> <image folder> [tempo=1] [transicao=0.2] [segundos=4.3] [largura=400] [altura=100]
//               [fundo=0] [ajuste=0] [tipo transicao=0] [ordem=0] [loop=1]
//
// fundo: 0 Preto, 1 Desfocado, 2 Transparente.
// ajuste: 0 Inteira (Fit), 1 Preencher (Fill), 2 Esticar (Stretch), 3 Original (1:1).
// ordem: 0 Nome do arquivo, 1 Aleatoria. loop: 1 liga, 0 para na última imagem.
// If RENDER_TEST_SNAPSHOT=<file.ppm> is set, the last frame is saved there (view/convert with
// `sips -s format png file.ppm --out file.png` on macOS).
//
// The folder is set in the plugin's "Pasta" parameter.
//
// RENDER_TEST_ACOES="1.5:proxima,2:pausar,4:pausar,5:anterior,6:reiniciar,7:atualizar" presses those
// buttons at those times (seconds). Each printed line also shows the "Proxima em" text.
// Settings can change too: "nome", "aleatoria" (Ordem), "loop" and "semloop" (Loop).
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
#include <string>
#include <vector>

// Must match ParamIndex in src/Slideshow.cpp.
enum : unsigned
{
	PI_FOLDER             = 0,
	PI_REFRESH            = 2,
	PI_SLIDE_SECONDS      = 3,
	PI_TRANSITION_SECONDS = 4,
	PI_BACKGROUND         = 5,
	PI_PREVIOUS           = 8,
	PI_NEXT               = 9,
	PI_PAUSE              = 10,
	PI_RESTART            = 11,
	PI_COUNTDOWN          = 12,
	PI_FIT                = 13,
	PI_TRANSITION_TYPE    = 14,
	PI_ORDER              = 15,
	PI_LOOP               = 16,
};

struct Action
{
	double time;
	unsigned param;
	std::string name;
	float value = -1.0f;// -1: button (press and release); otherwise the value to set
};

static std::vector< Action > ParseActions( const char* text )
{
	std::vector< Action > actions;
	std::string all = text ? text : "";
	size_t pos      = 0;
	while( pos < all.size() )
	{
		size_t end = all.find( ',', pos );
		if( end == std::string::npos )
			end = all.size();
		std::string item = all.substr( pos, end - pos );
		pos              = end + 1;
		size_t colon     = item.find( ':' );
		if( colon == std::string::npos )
			continue;
		std::string name = item.substr( colon + 1 );
		unsigned param   = name == "anterior" ? PI_PREVIOUS : name == "proxima" ? PI_NEXT : name == "pausar" ? PI_PAUSE
		                                                    : name == "reiniciar" ? PI_RESTART
		                                                    : name == "atualizar" ? PI_REFRESH : 0u;
		float value      = -1.0f;
		if( name == "nome" || name == "aleatoria" )
		{
			param = PI_ORDER;
			value = name == "aleatoria" ? 1.0f : 0.0f;
		}
		else if( name == "loop" || name == "semloop" )
		{
			param = PI_LOOP;
			value = name == "loop" ? 1.0f : 0.0f;
		}
		if( param == 0u )
		{
			std::printf( "ação desconhecida: %s\n", name.c_str() );
			continue;
		}
		actions.push_back( { std::atof( item.substr( 0, colon ).c_str() ), param, name, value } );
	}
	return actions;
}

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
		std::printf( "uso: %s <plugin> <pasta> [tempo] [transicao] [segundos] [largura] [altura] [fundo] [ajuste] [tipo transicao] [ordem] [loop]\n", argv[ 0 ] );
		return 2;
	}
	float slide      = argc > 3 ? std::atof( argv[ 3 ] ) : 1.0f;
	float transition = argc > 4 ? std::atof( argv[ 4 ] ) : 0.2f;
	double seconds   = argc > 5 ? std::atof( argv[ 5 ] ) : 4.3;
	const int W      = argc > 6 ? std::atoi( argv[ 6 ] ) : 400;
	const int H      = argc > 7 ? std::atoi( argv[ 7 ] ) : 100;
	float background = argc > 8 ? std::atof( argv[ 8 ] ) : 0.0f;
	float fit        = argc > 9 ? std::atof( argv[ 9 ] ) : 0.0f;
	float transType  = argc > 10 ? std::atof( argv[ 10 ] ) : 0.0f;
	float order      = argc > 11 ? std::atof( argv[ 11 ] ) : 0.0f;
	float loop       = argc > 12 ? std::atof( argv[ 12 ] ) : 1.0f;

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

	SetFloat( instance, PI_SLIDE_SECONDS, slide );
	SetFloat( instance, PI_TRANSITION_SECONDS, transition );
	SetFloat( instance, PI_BACKGROUND, background );
	SetFloat( instance, PI_FIT, fit );
	SetFloat( instance, PI_TRANSITION_TYPE, transType );
	SetFloat( instance, PI_ORDER, order );
	SetFloat( instance, PI_LOOP, loop );
	SetText( instance, PI_FOLDER, argv[ 2 ] );

	std::vector< Action > actions = ParseActions( std::getenv( "RENDER_TEST_ACOES" ) );
	size_t nextAction             = 0;

	ProcessOpenGLStruct process = {};
	process.HostFBO             = fbo;

	auto start       = std::chrono::steady_clock::now();
	double lastPrint = -1.0, worstMs = 0.0;
	for( ;; )
	{
		double t = std::chrono::duration< double >( std::chrono::steady_clock::now() - start ).count();
		if( t > seconds )
			break;

		while( nextAction < actions.size() && t >= actions[ nextAction ].time )
		{
			const Action& action = actions[ nextAction ];
			std::printf( ">>> t=%.2f %s %s\n", t, action.value < 0.0f ? "botão" : "ajuste", action.name.c_str() );
			if( action.value < 0.0f )
			{
				SetFloat( instance, action.param, 1.0f );
				SetFloat( instance, action.param, 0.0f );
			}
			else
				SetFloat( instance, action.param, action.value );
			++nextAction;
		}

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
			FFMixed in;
			in.UIntValue          = PI_COUNTDOWN;
			const char* countdown = (const char*)pluginMain( FF_GET_PARAMETER, in, instance ).PointerValue;
			std::printf( "t=%.1f centro=(%3d,%3d,%3d,%3d) borda=(%3d,%3d,%3d,%3d) proxima em: %s\n", t, centre[ 0 ], centre[ 1 ],
			             centre[ 2 ], centre[ 3 ], edge[ 0 ], edge[ 1 ], edge[ 2 ], edge[ 3 ], countdown ? countdown : "?" );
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
