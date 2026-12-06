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
// `scale` is the fraction of the output each image covers on each axis (fit);
// outside an image, or when a slot is empty, we draw `background`.
static const char fragmentShaderCode[] = R"(#version 410 core
uniform sampler2D imageA;
uniform sampler2D imageB;
uniform vec2 scaleA;
uniform vec2 scaleB;
uniform int hasA;
uniform int hasB;
uniform float mixAmount;
uniform vec4 background;
in vec2 uv;
out vec4 fragColor;

vec4 sampleImage( sampler2D image, vec2 scale, int hasImage )
{
	vec2 p = ( uv - 0.5 ) / scale + 0.5;
	if( hasImage == 0 || p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 )
		return background;
	// Images are stored top row first; flip vertically.
	return texture( image, vec2( p.x, 1.0 - p.y ) );
}

void main()
{
	vec4 a = sampleImage( imageA, scaleA, hasA );
	vec4 b = mixAmount > 0.0 ? sampleImage( imageB, scaleB, hasB ) : a;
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

// Re-reads the library and rebuilds the "Pasta" option list.
void Slideshow::RefreshLibrary( bool raiseEvent )
{
	bool isDefault = libraryText.empty();
	libraryRoot    = isDefault ? DefaultLibraryPath() : libraryText;
	if( isDefault )
		EnsureFolderExists( libraryRoot );// so the operator finds it right away

	folders = ListLibrary( libraryRoot );

	std::vector< std::string > names  = { "(nenhuma)" };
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

static void FitScale( int imageWidth, int imageHeight, const FFGLViewportStruct& viewport, float& scaleX, float& scaleY )
{
	scaleX = scaleY = 1.0f;
	if( imageWidth <= 0 || imageHeight <= 0 || viewport.width == 0 || viewport.height == 0 )
		return;
	float imageAspect  = float( imageWidth ) / float( imageHeight );
	float outputAspect = float( viewport.width ) / float( viewport.height );
	if( imageAspect > outputAspect )
		scaleY = outputAspect / imageAspect;
	else
		scaleX = imageAspect / outputAspect;
}

void Slideshow::Draw()
{
	float scaleAX, scaleAY, scaleBX, scaleBY;
	FitScale( current.Width(), current.Height(), currentViewport, scaleAX, scaleAY );
	FitScale( next.Width(), next.Height(), currentViewport, scaleBX, scaleBY );

	ScopedShaderBinding shaderBinding( shader.GetGLID() );
	ScopedSamplerActivation activateA( 0 );
	Scoped2DTextureBinding bindA( current.Texture() );
	ScopedSamplerActivation activateB( 1 );
	Scoped2DTextureBinding bindB( next.Texture() );

	glUniform1i( shader.FindUniform( "imageA" ), 0 );
	glUniform1i( shader.FindUniform( "imageB" ), 1 );
	glUniform2f( shader.FindUniform( "scaleA" ), scaleAX, scaleAY );
	glUniform2f( shader.FindUniform( "scaleB" ), scaleBX, scaleBY );
	glUniform1i( shader.FindUniform( "hasA" ), current.IsEmpty() ? 0 : 1 );
	glUniform1i( shader.FindUniform( "hasB" ), transitioning ? 1 : 0 );
	glUniform1f( shader.FindUniform( "mixAmount" ), transitioning ? transitionProgress : 0.0f );
	glUniform4f( shader.FindUniform( "background" ), 0.0f, 0.0f, 0.0f, 1.0f );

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
	case PI_SLIDE_SECONDS:
	case PI_TRANSITION_SECONDS:
		std::snprintf( displayBuffer, sizeof( displayBuffer ), "%.1f s", GetFloatParameter( index ) );
		return displayBuffer;
	default:
		return CFFGLPlugin::GetParameterDisplay( index );
	}
}
