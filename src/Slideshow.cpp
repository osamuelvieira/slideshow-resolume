#include "Slideshow.h"
#include "FolderScanner.h"
#include "Library.h"
#include <algorithm>
#include <cstdio>
#include <string>

using namespace ffglex;

// Parameter names identify the values saved in Resolume compositions:
// never rename or reorder them once released (new ones go at the end). Keep them ASCII.
// (v0.3.0 deliberately broke compatibility with the v0.1/v0.2 test releases.)
enum ParamIndex : FFUInt32
{
	PI_FOLDER = 0,         // option: subfolder of the library
	PI_REFRESH,            // event: re-read the library and the selected folder
	PI_SLIDE_SECONDS,
	PI_TRANSITION_SECONDS,
	PI_LIBRARY,            // text: library folder ("" = Documents/Slideshow)
	PI_BACKGROUND,         // option: what fills the canvas around an image that does not cover it
	PI_BLUR,               // 0..1, only with BG_BLURRED
	PI_BG_BRIGHTNESS,      // 0..1, only with BG_BLURRED
};

enum BackgroundMode
{
	BG_BLACK       = 0,
	BG_BLURRED     = 1,
	BG_TRANSPARENT = 2,
};

static const float NO_FOLDER_VALUE = 0.0f;

// Upload budget per frame. 2 MB ≈ 85 rows of a 6144-wide image, so a full 6144x1536 image
// reaches the GPU in ~18 frames (~300 ms at 60 fps), far below any slide duration, while
// keeping every frame light.
static const size_t UPLOAD_BYTES_PER_FRAME = 2 * 1024 * 1024;

static CFFGLPluginInfo PluginInfo(
	PluginFactory< Slideshow >,
	"SLSH",                              // Unique 4-char plugin ID
	"Slideshow",                         // Name shown in Resolume (max 16 chars)
	2,                                   // FFGL API major
	1,                                   // FFGL API minor
	SLIDESHOW_VERSION_MAJOR,             // Plugin major
	SLIDESHOW_VERSION_MINOR,             // Plugin minor
	FF_SOURCE,
	"Slideshow de imagens de uma pasta, com timer próprio (independe do deck aberto)",
	"Slideshow " SLIDESHOW_VERSION_STRING " - github.com/osamuelvieira/slideshow-resolume" );

static const char vertexShaderCode[] = R"(#version 410 core
layout( location = 0 ) in vec4 vPosition;
layout( location = 1 ) in vec2 vUV;
out vec2 uv;
void main()
{
	gl_Position = vPosition;
	uv = vUV;
}
)";

// Two images (A = on screen, B = incoming) blended by `mixAmount`.
// fitScale:  fraction of the output the image covers on each axis (image fully visible).
// fillScale: the same for an image enlarged to cover the whole output (used for the blur).
// Around the image we draw black, a blurred enlarged copy of the image, or transparency.
static const char fragmentShaderCode[] = R"(#version 410 core
uniform sampler2D imageA;
uniform sampler2D imageB;
uniform sampler2D thumbA;// small copies (<= 256 px) with mipmaps, for the blur
uniform sampler2D thumbB;
uniform vec2 fitScaleA;
uniform vec2 fitScaleB;
uniform vec2 fillScaleA;
uniform vec2 fillScaleB;
uniform int hasA;
uniform int hasB;
uniform float mixAmount;
uniform int backgroundMode;// 0 black, 1 blurred, 2 transparent
uniform float blurAmount;  // 0..1
uniform float bgBrightness;// 0..1
in vec2 uv;
out vec4 fragColor;

// Images are stored top row first; flip vertically.
vec2 toImage( vec2 scale )
{
	vec2 p = ( uv - 0.5 ) / scale + 0.5;
	return vec2( p.x, 1.0 - p.y );
}

// Cheap wide blur: a mipmap level of the small thumbnail (already averaged) smoothed with a
// 3x3 gaussian. The blur size is relative to the image, so it looks the same at any resolution.
vec4 blurred( sampler2D thumb, vec2 fillScale )
{
	vec2 p        = toImage( fillScale );
	vec2 size     = vec2( textureSize( thumb, 0 ) );
	float target  = mix( 160.0, 10.0, blurAmount );// texels across the longest side
	float lod     = max( 0.0, log2( max( size.x, size.y ) / target ) );
	vec2 texel    = exp2( lod ) / size;
	vec4 sum      = vec4( 0.0 );
	float weights = 0.0;
	for( int y = -1; y <= 1; ++y )
		for( int x = -1; x <= 1; ++x )
		{
			float w = ( x == 0 ? 2.0 : 1.0 ) * ( y == 0 ? 2.0 : 1.0 );
			sum += w * textureLod( thumb, p + vec2( x, y ) * texel, lod );
			weights += w;
		}
	vec4 c = sum / weights;
	return vec4( c.rgb * bgBrightness, 1.0 );
}

vec4 background( sampler2D thumb, vec2 fillScale )
{
	if( backgroundMode == 2 )
		return vec4( 0.0 );
	if( backgroundMode == 1 )
		return blurred( thumb, fillScale );
	return vec4( 0.0, 0.0, 0.0, 1.0 );
}

vec4 sampleSlot( sampler2D image, sampler2D thumb, vec2 fitScale, vec2 fillScale, int hasImage )
{
	if( hasImage == 0 )
		return backgroundMode == 2 ? vec4( 0.0 ) : vec4( 0.0, 0.0, 0.0, 1.0 );

	vec2 p = toImage( fitScale );
	if( p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 )
		return background( thumb, fillScale );

	vec4 c = texture( image, p );
	// Opaque pixels (the usual case) never pay for the background.
	if( c.a >= 1.0 || backgroundMode == 2 )
		return c;// in transparent mode, keep the image's own transparency
	// Transparent PNG over the background.
	return vec4( mix( background( thumb, fillScale ).rgb, c.rgb, c.a ), 1.0 );
}

void main()
{
	vec4 a = sampleSlot( imageA, thumbA, fitScaleA, fillScaleA, hasA );
	vec4 b = mixAmount > 0.0 ? sampleSlot( imageB, thumbB, fitScaleB, fillScaleB, hasB ) : a;
	fragColor = mix( a, b, mixAmount );
}
)";

Slideshow::Slideshow()
{
	SetMinInputs( 0 );
	SetMaxInputs( 0 );

	SetOptionParamInfo( PI_FOLDER, "Pasta", 1, NO_FOLDER_VALUE );
	SetParamElementInfo( PI_FOLDER, 0, "(nenhuma)", NO_FOLDER_VALUE );
	SetParamInfof( PI_REFRESH, "Atualizar", FF_TYPE_EVENT );
	AddRangeParam( PI_SLIDE_SECONDS, "Tempo (s)", slideSeconds, 1.0f, 120.0f );
	AddRangeParam( PI_TRANSITION_SECONDS, "Transicao (s)", transitionSeconds, 0.0f, 5.0f );
	SetParamInfo( PI_LIBRARY, "Biblioteca", FF_TYPE_TEXT, "" );

	SetOptionParamInfo( PI_BACKGROUND, "Fundo", 3, float( BG_BLACK ) );
	SetParamElementInfo( PI_BACKGROUND, 0, "Preto", float( BG_BLACK ) );
	SetParamElementInfo( PI_BACKGROUND, 1, "Desfocado", float( BG_BLURRED ) );
	SetParamElementInfo( PI_BACKGROUND, 2, "Transparente", float( BG_TRANSPARENT ) );
	AddRangeParam( PI_BLUR, "Desfoque", blurAmount, 0.0f, 1.0f );
	AddRangeParam( PI_BG_BRIGHTNESS, "Brilho fundo", backgroundBrightness, 0.0f, 1.0f );
	UpdateBackgroundParamVisibility( false );

	RefreshLibrary( false );

	FFGLLog::LogToHost( "Slideshow " SLIDESHOW_VERSION_STRING " criado" );
}

Slideshow::~Slideshow() = default;

void Slideshow::AddRangeParam( unsigned int index, const char* name, float defaultValue, float min, float max )
{
	SetParamInfo( index, name, FF_TYPE_STANDARD, defaultValue );
	// SetParamInfo clamps FF_TYPE_STANDARD defaults to 0..1; restore the real default.
	if( ParamInfo* info = FindParamInfo( index ) )
		info->defaultFloatVal = defaultValue;
	SetParamRange( index, min, max );
}

// Blur settings only make sense with the blurred background.
void Slideshow::UpdateBackgroundParamVisibility( bool raiseEvent )
{
	bool blurred = backgroundMode == BG_BLURRED;
	SetParamVisibility( PI_BLUR, blurred, raiseEvent );
	SetParamVisibility( PI_BG_BRIGHTNESS, blurred, raiseEvent );
}

// Last two components of a path ("C:\\Users\\x\\Documents\\Slideshow" -> "Documents\\Slideshow").
static std::string ShortPath( const std::string& path )
{
	size_t last = path.find_last_of( "/\\" );
	if( last == std::string::npos || last == 0 )
		return path;
	size_t previous = path.find_last_of( "/\\", last - 1 );
	return previous == std::string::npos ? path : path.substr( previous + 1 );
}

// Re-reads the library and rebuilds the "Pasta" option list.
void Slideshow::RefreshLibrary( bool raiseEvent )
{
	bool isDefault = libraryText.empty();
	libraryRoot    = isDefault ? DefaultLibraryPath() : libraryText;
	if( isDefault )
		EnsureFolderExists( libraryRoot );// so the operator finds it right away

	folders = ListLibrary( libraryRoot );

	// With an empty library the menu has a single entry, which Resolume shows as a button that
	// does nothing: tell the operator where to put the folders instead.
	std::string noneLabel = "(nenhuma)";
	if( folders.empty() )
		noneLabel = "Crie subpastas em " + ShortPath( libraryRoot ) + " e clique em Atualizar";
	std::vector< std::string > names  = { noneLabel };
	std::vector< float > values       = { NO_FOLDER_VALUE };
	bool selectionFound               = selectedFolderValue == NO_FOLDER_VALUE;
	for( const LibraryFolder& folder : folders )
	{
		names.push_back( folder.name + " (" + std::to_string( folder.imageCount ) + ")" );
		values.push_back( folder.value );
		if( folder.value == selectedFolderValue )
			selectionFound = true;
	}
	// Keep a saved/selected folder that disappeared visible, so the host value stays valid
	// and the operator sees what happened.
	if( !selectionFound )
	{
		names.push_back( ( selectedFolderName.empty() ? std::string( "?" ) : selectedFolderName ) + " (nao encontrada)" );
		values.push_back( selectedFolderValue );
	}
	SetParamElements( PI_FOLDER, names, values, raiseEvent );

	std::string message = "Slideshow: biblioteca " + libraryRoot + " com " + std::to_string( folders.size() ) + " pasta(s)";
	FFGLLog::LogToHost( message.c_str() );

	ApplyFolderSelection();
}

// Points the slideshow at the folder matching `selectedFolderValue` (or at nothing).
void Slideshow::ApplyFolderSelection()
{
	std::string newPath;
	for( const LibraryFolder& folder : folders )
	{
		if( folder.value == selectedFolderValue )
		{
			newPath            = folder.path;
			selectedFolderName = folder.name;
			break;
		}
	}
	if( newPath != folderPath )
	{
		folderPath  = newPath;
		folderDirty = true;
	}
}

FFResult Slideshow::InitGL( const FFGLViewportStruct* vp )
{
	if( !shader.Compile( vertexShaderCode, fragmentShaderCode ) || !quad.Initialise() )
	{
		DeInitGL();
		return FF_FAIL;
	}

	GLint maxTextureSize = 0;
	glGetIntegerv( GL_MAX_TEXTURE_SIZE, &maxTextureSize );
	loader.SetMaxDimension( maxTextureSize );

	glReady = true;
	return CFFGLPlugin::InitGL( vp );
}

FFResult Slideshow::DeInitGL()
{
	// Remember where we were so a GL re-init resumes on the same image.
	if( current.Index() >= 0 )
		wantedIndex = current.Index();
	current.Release();
	next.Release();
	transitioning      = false;
	transitionProgress = 0.0f;
	loadingIndex       = -1;
	glReady            = false;

	shader.FreeGLResources();
	quad.Release();
	return FF_SUCCESS;
}

int Slideshow::WrapIndex( int index ) const
{
	if( files.empty() )
		return 0;
	int count = int( files.size() );
	return ( ( index % count ) + count ) % count;
}

// Starts over from `startIndex`. Whatever is on screen stays visible and crossfades into the
// new first image as soon as it is ready, so a folder change never flashes black on air.
void Slideshow::ResetPlayback( int startIndex )
{
	if( transitioning )
	{
		// Finish the running transition instantly so the incoming image becomes "current".
		current.Swap( next );
		transitioning      = false;
		transitionProgress = 0.0f;
	}
	next.Clear();
	loadingIndex  = -1;
	failedInARow  = 0;
	wantedIndex   = WrapIndex( startIndex );
	// Force the next ready image on air immediately.
	slideStart = Clock::now() - std::chrono::hours( 1 );
	// The on-screen image no longer belongs to the (new) list; with no images, go to background.
	if( files.empty() )
		current.Clear();
	else
		current.ForgetIndex();
}

void Slideshow::ReceiveDecodedImage()
{
	std::unique_ptr< DecodedImage > decoded = loader.TakeResult();
	if( !decoded )
		return;

	// Discard results that no longer match what we asked for (folder changed, GL re-init...).
	if( loadingIndex < 0 || loadingIndex >= int( files.size() ) || decoded->path != files[ loadingIndex ] )
		return;

	int index    = loadingIndex;
	loadingIndex = -1;

	if( decoded->ok )
	{
		failedInARow = 0;
		next.Begin( std::move( decoded ), index );
	}
	else
	{
		std::string message = "Slideshow: ignorando " + FileNameOf( decoded->path ) + " (" + decoded->error + ")";
		FFGLLog::LogToHost( message.c_str() );
		++failedInARow;
		wantedIndex = WrapIndex( index + 1 );
	}
}

void Slideshow::RequestNextImage()
{
	if( files.empty() || loadingIndex >= 0 || !next.IsEmpty() )
		return;
	if( failedInARow >= int( files.size() ) )
		return;// every file failed: wait for the folder to change
	if( current.Index() == wantedIndex )
		return;// single-image folder: it is already on screen

	loadingIndex = wantedIndex;
	loader.Request( files[ loadingIndex ] );
}

void Slideshow::UpdateTimeline( TimePoint now )
{
	using Seconds = std::chrono::duration< float >;

	if( !transitioning )
	{
		bool onScreenIsEmpty = current.IsEmpty();
		bool slideIsOver     = Seconds( now - slideStart ).count() >= slideSeconds;
		if( next.IsReady() && ( onScreenIsEmpty || slideIsOver ) )
		{
			transitioning      = true;
			transitionStart    = now;
			slideStart         = now;
			transitionProgress = 0.0f;
		}
	}

	if( transitioning )
	{
		// A transition can never be longer than the slide itself.
		float duration = std::min( transitionSeconds, slideSeconds );
		float progress = duration <= 0.0f ? 1.0f : Seconds( now - transitionStart ).count() / duration;
		if( progress < 1.0f )
		{
			transitionProgress = progress;
			return;
		}
		current.Swap( next );
		next.Clear();
		transitioning      = false;
		transitionProgress = 0.0f;
		wantedIndex        = WrapIndex( current.Index() + 1 );
	}
}

struct Scale
{
	float x = 1.0f, y = 1.0f;
};

// fit:  the whole image is visible (scale <= 1 on one axis, bars elsewhere).
// fill: the image covers the whole output (scale >= 1 on one axis, cropped).
static Scale ImageScale( int imageWidth, int imageHeight, const FFGLViewportStruct& viewport, bool fill )
{
	Scale s;
	if( imageWidth <= 0 || imageHeight <= 0 || viewport.width == 0 || viewport.height == 0 )
		return s;
	float ratio = ( float( imageWidth ) / float( imageHeight ) ) / ( float( viewport.width ) / float( viewport.height ) );
	bool wider  = ratio > 1.0f;// image is wider than the output
	// fit + wider image or fill + narrower image: height is the axis that changes.
	if( wider != fill )
		s.y = 1.0f / ratio;
	else
		s.x = ratio;
	return s;
}

void Slideshow::Draw()
{
	Scale fitA  = ImageScale( current.Width(), current.Height(), currentViewport, false );
	Scale fitB  = ImageScale( next.Width(), next.Height(), currentViewport, false );
	Scale fillA = ImageScale( current.Width(), current.Height(), currentViewport, true );
	Scale fillB = ImageScale( next.Width(), next.Height(), currentViewport, true );

	ScopedShaderBinding shaderBinding( shader.GetGLID() );
	ScopedSamplerActivation activateA( 0 );
	Scoped2DTextureBinding bindA( current.Texture() );
	ScopedSamplerActivation activateB( 1 );
	Scoped2DTextureBinding bindB( next.Texture() );
	ScopedSamplerActivation activateThumbA( 2 );
	Scoped2DTextureBinding bindThumbA( current.Thumbnail() );
	ScopedSamplerActivation activateThumbB( 3 );
	Scoped2DTextureBinding bindThumbB( next.Thumbnail() );

	glUniform1i( shader.FindUniform( "imageA" ), 0 );
	glUniform1i( shader.FindUniform( "imageB" ), 1 );
	glUniform1i( shader.FindUniform( "thumbA" ), 2 );
	glUniform1i( shader.FindUniform( "thumbB" ), 3 );
	glUniform2f( shader.FindUniform( "fitScaleA" ), fitA.x, fitA.y );
	glUniform2f( shader.FindUniform( "fitScaleB" ), fitB.x, fitB.y );
	glUniform2f( shader.FindUniform( "fillScaleA" ), fillA.x, fillA.y );
	glUniform2f( shader.FindUniform( "fillScaleB" ), fillB.x, fillB.y );
	glUniform1i( shader.FindUniform( "hasA" ), current.IsEmpty() ? 0 : 1 );
	glUniform1i( shader.FindUniform( "hasB" ), transitioning ? 1 : 0 );
	glUniform1f( shader.FindUniform( "mixAmount" ), transitioning ? transitionProgress : 0.0f );
	glUniform1i( shader.FindUniform( "backgroundMode" ), backgroundMode );
	glUniform1f( shader.FindUniform( "blurAmount" ), blurAmount );
	glUniform1f( shader.FindUniform( "bgBrightness" ), backgroundBrightness );

	quad.Draw();
}

FFResult Slideshow::ProcessOpenGL( ProcessOpenGLStruct* )
{
	if( folderDirty )
	{
		folderDirty = false;
		files       = ScanImageFolder( folderPath );
		std::string message = "Slideshow: " + std::to_string( files.size() ) + " imagem(ns) em " +
		                      ( folderPath.empty() ? std::string( "(nenhuma pasta)" ) : folderPath );
		FFGLLog::LogToHost( message.c_str() );
		ResetPlayback( 0 );
	}

	ReceiveDecodedImage();
	RequestNextImage();
	next.Step( UPLOAD_BYTES_PER_FRAME );
	UpdateTimeline( Clock::now() );
	RequestNextImage();// the slot may have been freed by a finished transition

	Draw();
	return FF_SUCCESS;
}

FFResult Slideshow::SetFloatParameter( unsigned int index, float value )
{
	switch( index )
	{
	case PI_FOLDER:
		if( value != selectedFolderValue )
		{
			selectedFolderValue = value;
			selectedFolderName.clear();
			ApplyFolderSelection();
			// Unknown folder (e.g. a composition saved with another library): list it as
			// "not found" so the host's value always matches an option.
			if( folderPath.empty() && value != NO_FOLDER_VALUE )
				RefreshLibrary( true );
		}
		return FF_SUCCESS;
	case PI_REFRESH:
	{
		bool pressed = value > 0.5f;
		if( pressed && !refreshHeld )
		{
			RefreshLibrary( true );
			folderDirty = true;// re-read the images even if the folder did not change
		}
		refreshHeld = pressed;
		return FF_SUCCESS;
	}
	case PI_SLIDE_SECONDS:
		slideSeconds = std::max( 1.0f, value );
		return FF_SUCCESS;
	case PI_BACKGROUND:
	{
		int mode = int( value + 0.5f );
		if( mode < BG_BLACK || mode > BG_TRANSPARENT )
			mode = BG_BLACK;
		if( mode != backgroundMode )
		{
			backgroundMode = mode;
			UpdateBackgroundParamVisibility( true );
		}
		return FF_SUCCESS;
	}
	case PI_BLUR:
		blurAmount = std::min( 1.0f, std::max( 0.0f, value ) );
		return FF_SUCCESS;
	case PI_BG_BRIGHTNESS:
		backgroundBrightness = std::min( 1.0f, std::max( 0.0f, value ) );
		return FF_SUCCESS;
	case PI_TRANSITION_SECONDS:
		transitionSeconds = std::max( 0.0f, value );
		return FF_SUCCESS;
	default:
		return FF_FAIL;
	}
}

float Slideshow::GetFloatParameter( unsigned int index )
{
	switch( index )
	{
	case PI_FOLDER:
		return selectedFolderValue;
	case PI_REFRESH:
		return refreshHeld ? 1.0f : 0.0f;
	case PI_SLIDE_SECONDS:
		return slideSeconds;
	case PI_BACKGROUND:
		return float( backgroundMode );
	case PI_BLUR:
		return blurAmount;
	case PI_BG_BRIGHTNESS:
		return backgroundBrightness;
	case PI_TRANSITION_SECONDS:
		return transitionSeconds;
	default:
		return 0.0f;
	}
}

FFResult Slideshow::SetTextParameter( unsigned int index, const char* value )
{
	if( index != PI_LIBRARY )
		return FF_FAIL;

	std::string newLibrary = value ? value : "";
	// Accept paths pasted with quotes (Windows "Copy as path") or trailing spaces.
	while( !newLibrary.empty() && ( newLibrary.back() == ' ' || newLibrary.back() == '"' ) )
		newLibrary.pop_back();
	while( !newLibrary.empty() && ( newLibrary.front() == ' ' || newLibrary.front() == '"' ) )
		newLibrary.erase( newLibrary.begin() );
	if( newLibrary == libraryText )
		return FF_SUCCESS;

	libraryText = newLibrary;
	RefreshLibrary( true );
	return FF_SUCCESS;
}

char* Slideshow::GetTextParameter( unsigned int index )
{
	if( index != PI_LIBRARY )
		return nullptr;
	return const_cast< char* >( libraryText.c_str() );
}

char* Slideshow::GetParameterDisplay( unsigned int index )
{
	switch( index )
	{
	case PI_FOLDER:
		std::snprintf( displayBuffer, sizeof( displayBuffer ), "%s",
		               selectedFolderName.empty() ? "(nenhuma)" : selectedFolderName.c_str() );
		return displayBuffer;
	case PI_BLUR:
	case PI_BG_BRIGHTNESS:
		std::snprintf( displayBuffer, sizeof( displayBuffer ), "%.0f%%", GetFloatParameter( index ) * 100.0f );
		return displayBuffer;
	case PI_SLIDE_SECONDS:
	case PI_TRANSITION_SECONDS:
		std::snprintf( displayBuffer, sizeof( displayBuffer ), "%.1f s", GetFloatParameter( index ) );
		return displayBuffer;
	default:
		return CFFGLPlugin::GetParameterDisplay( index );
	}
}
