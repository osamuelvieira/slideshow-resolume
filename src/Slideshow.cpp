#include "Slideshow.h"
#include "FolderScanner.h"
#include "Playlist.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace ffglex;

// Parameter names identify the values saved in Resolume compositions:
// never rename or reorder them once released (new ones go at the end). Keep them ASCII.
// (v0.5.0 deliberately broke compatibility with the earlier test releases.)
enum ParamIndex : FFUInt32
{
	PI_FOLDER = 0,         // text: full path of the image folder
	PI_CHOOSE_FOLDER,      // event: opens the system folder dialog
	PI_REFRESH,            // event: re-read the images of the folder
	PI_SLIDE_SECONDS,
	PI_TRANSITION_SECONDS,
	PI_BACKGROUND,         // option: what fills the canvas around an image that does not cover it
	PI_BLUR,               // 0..1, only with BG_BLURRED
	PI_BG_BRIGHTNESS,      // 0..1, only with BG_BLURRED
	PI_PREVIOUS,           // event: previous image (restarts the timer)
	PI_NEXT,               // event: next image (restarts the timer)
	PI_PAUSE,              // event: toggles pause. A button, not a toggle, so that a composition
	                       // saved while paused never starts paused.
	PI_RESTART,            // event: back to the first image
	PI_COUNTDOWN,          // text, read-only: time left until the next image
	PI_FIT,                // option: how the image is framed in the output (FitMode)
	PI_TRANSITION_TYPE,    // option: how one image changes into the next (TransitionType)
	PI_ORDER,              // option: play order (PlayOrder)
	PI_LOOP,               // boolean: start over after the last image (off = stop on it)
};

enum PlayOrder
{
	ORDER_NAME   = 0,// natural order of the file names
	ORDER_RANDOM = 1,// shuffled, reshuffled every round
};

enum TransitionType
{
	TR_CROSSFADE  = 0,// the new image dissolves over the old one
	TR_CUT        = 1,// instant change
	TR_FADE_BLACK = 2,// old image fades out to black, then the new one fades in
	TR_PUSH       = 3,// the new image pushes the old one out sideways
	TR_WIPE       = 4,// a soft edge sweeps across, revealing the new image
};

enum FitMode
{
	FIT_FIT      = 0,// whole image visible, background around it
	FIT_FILL     = 1,// covers the whole output, cropping what does not fit
	FIT_STRETCH  = 2,// covers the whole output, distorting the proportions
	FIT_ORIGINAL = 3,// one image pixel per output pixel, centred
};

enum BackgroundMode
{
	BG_BLACK       = 0,
	BG_BLURRED     = 1,
	BG_TRANSPARENT = 2,
};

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

// Two images (A = on screen, B = incoming); `mixAmount` (0..1) is the transition progress and
// `transitionType` how it looks. `transitionDir` is -1 after "Anterior" (push/wipe go the other way).
// imageScale:  fraction of the output the image covers on each axis (depends on "Ajuste").
// imageOffset: shift of the image centre, in output units (keeps "Original" pixel-aligned).
// fillScale:   the same for an image enlarged to cover the whole output (used for the blur).
// Around the image we draw black, a blurred enlarged copy of the image, or transparency.
static const char fragmentShaderCode[] = R"(#version 410 core
uniform sampler2D imageA;
uniform sampler2D imageB;
uniform sampler2D thumbA;// small copies (<= 256 px) with mipmaps, for the blur
uniform sampler2D thumbB;
uniform vec2 imageScaleA;
uniform vec2 imageScaleB;
uniform vec2 imageOffsetA;
uniform vec2 imageOffsetB;
uniform vec2 fillScaleA;
uniform vec2 fillScaleB;
uniform int hasA;
uniform int hasB;
uniform float mixAmount;
uniform int transitionType;// TransitionType
uniform float transitionDir;// +1 or -1
uniform int backgroundMode;// 0 black, 1 blurred, 2 transparent
uniform float blurAmount;  // 0..1
uniform float bgBrightness;// 0..1
uniform int placeholder;   // 1 = no folder chosen: draw the plugin's own art
uniform vec2 outputSize;   // in pixels
in vec2 uv;
out vec4 fragColor;

// ---- Art shown while no folder is chosen. Resolume takes the clip thumbnail from the first
// frames of a new clip, so this is what identifies the clip in the deck instead of black.

float roundBox( vec2 p, vec2 halfSize, float radius )// signed distance, < 0 inside
{
	vec2 q = abs( p ) - halfSize + radius;
	return length( max( q, 0.0 ) ) + min( max( q.x, q.y ), 0.0 ) - radius;
}

// 5x7 pixel font, one int per row (top row first, leftmost pixel = bit 4): S L I D E H O W.
const int glyphRows[ 56 ] = int[](
	15, 16, 16, 14, 1, 1, 30,     // S
	16, 16, 16, 16, 16, 16, 31,   // L
	14, 4, 4, 4, 4, 4, 14,        // I
	30, 17, 17, 17, 17, 17, 30,   // D
	31, 16, 16, 30, 16, 16, 31,   // E
	17, 17, 17, 31, 17, 17, 17,   // H
	14, 17, 17, 17, 17, 17, 14,   // O
	17, 17, 17, 21, 21, 21, 10 ); // W
const int title[ 9 ] = int[]( 0, 1, 2, 3, 4, 0, 5, 6, 7 );// "SLIDESHOW"

// 1 where `p` (in cells, origin at the bottom left of the text) falls on a lit pixel.
float titlePixel( vec2 p )
{
	if( p.x < 0.0 || p.y < 0.0 || p.x >= 53.0 || p.y >= 7.0 )
		return 0.0;
	int column = int( p.x );
	int letter = column / 6;
	int x      = column - letter * 6;
	if( x > 4 )
		return 0.0;// gap between letters
	int row = 6 - int( p.y );
	return float( ( glyphRows[ title[ letter ] * 7 + row ] >> ( 4 - x ) ) & 1 );
}

vec4 placeholderArt( vec2 pos )
{
	// Square units centred on the output, so the art keeps its shape at any aspect ratio.
	float aspect = outputSize.x / max( outputSize.y, 1.0 );
	vec2 p       = ( pos - 0.5 ) * vec2( aspect, 1.0 ) / min( aspect, 1.0 );
	float px     = max( fwidth( p.x ), 1e-5 );
	#define COVER( d ) clamp( 0.5 - ( d ) / px, 0.0, 1.0 )

	vec3 c = mix( vec3( 0.035, 0.04, 0.06 ), vec3( 0.10, 0.12, 0.18 ), pos.y );
	c *= 1.0 - 0.35 * clamp( length( p ) - 0.3, 0.0, 1.0 );// vignette

	// Three stacked photos; the front one shows a small landscape.
	vec2 centre   = vec2( -0.045, 0.09 );// the stack as a whole is centred
	vec2 halfSize = vec2( 0.25, 0.165 );
	float radius  = 0.025;
	c = mix( c, vec3( 0.20, 0.23, 0.31 ), COVER( roundBox( p - centre - vec2( 0.09, 0.08 ), halfSize, radius ) ) );
	c = mix( c, vec3( 0.36, 0.40, 0.52 ), COVER( roundBox( p - centre - vec2( 0.045, 0.04 ), halfSize, radius ) ) );
	c = mix( c, vec3( 0.93, 0.94, 0.96 ), COVER( roundBox( p - centre, halfSize, radius ) ) );

	vec2 q       = p - centre;
	float border = 0.018;
	float inner  = roundBox( q, halfSize - border, radius * 0.5 );
	float h      = clamp( q.y / ( halfSize.y - border ) * 0.5 + 0.5, 0.0, 1.0 );
	vec3 scene   = mix( vec3( 0.98, 0.66, 0.40 ), vec3( 0.32, 0.47, 0.86 ), h );// sky
	scene = mix( scene, vec3( 1.0, 0.90, 0.55 ), COVER( length( q - vec2( 0.11, 0.055 ) ) - 0.042 ) );// sun
	scene = mix( scene, vec3( 0.16, 0.40, 0.40 ), COVER( q.y - ( 0.03 - abs( q.x + 0.09 ) * 0.95 ) ) );// mountains
	scene = mix( scene, vec3( 0.09, 0.27, 0.29 ), COVER( q.y - ( -0.02 - abs( q.x - 0.10 ) * 0.80 ) ) );
	c = mix( c, scene, COVER( inner ) );

	// "SLIDESHOW" under the photos.
	float cell = 0.0125;
	vec2 text  = ( p - vec2( -26.5 * cell, -0.265 - 3.5 * cell ) ) / cell;
	c = mix( c, vec3( 0.88, 0.90, 0.95 ), titlePixel( text ) );
	#undef COVER
	return vec4( c, 1.0 );
}

// Images are stored top row first; flip vertically. `pos` is a point of the output (0..1).
vec2 toImage( vec2 pos, vec2 scale, vec2 offset )
{
	vec2 p = ( pos - 0.5 - offset ) / scale + 0.5;
	return vec2( p.x, 1.0 - p.y );
}

// Cheap wide blur: a mipmap level of the small thumbnail (already averaged) smoothed with a
// 3x3 gaussian. The blur size is relative to the image, so it looks the same at any resolution.
vec4 blurred( vec2 pos, sampler2D thumb, vec2 fillScale )
{
	vec2 p        = toImage( pos, fillScale, vec2( 0.0 ) );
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

// Black, or nothing at all in transparent mode.
vec4 empty()
{
	return backgroundMode == 2 ? vec4( 0.0 ) : vec4( 0.0, 0.0, 0.0, 1.0 );
}

vec4 background( vec2 pos, sampler2D thumb, vec2 fillScale )
{
	if( backgroundMode == 1 )
		return blurred( pos, thumb, fillScale );
	return empty();
}

vec4 sampleSlot( vec2 pos, sampler2D image, sampler2D thumb, vec2 scale, vec2 offset, vec2 fillScale, int hasImage )
{
	if( hasImage == 0 )
		return empty();

	vec2 p = toImage( pos, scale, offset );
	if( p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 )
		return background( pos, thumb, fillScale );

	vec4 c = texture( image, p );
	// Opaque pixels (the usual case) never pay for the background.
	if( c.a >= 1.0 || backgroundMode == 2 )
		return c;// in transparent mode, keep the image's own transparency
	// Transparent PNG over the background.
	return vec4( mix( background( pos, thumb, fillScale ).rgb, c.rgb, c.a ), 1.0 );
}

vec4 slotA( vec2 pos )
{
	return sampleSlot( pos, imageA, thumbA, imageScaleA, imageOffsetA, fillScaleA, hasA );
}

vec4 slotB( vec2 pos )
{
	return sampleSlot( pos, imageB, thumbB, imageScaleB, imageOffsetB, fillScaleB, hasB );
}

void main()
{
	if( placeholder == 1 )
	{
		fragColor = placeholderArt( uv );
		return;
	}

	float t = mixAmount;
	if( t <= 0.0 )
	{
		fragColor = slotA( uv );
		return;
	}

	if( transitionType == 2 )// fade through black: first half out, second half in
	{
		fragColor = t < 0.5 ? mix( slotA( uv ), empty(), t * 2.0 ) : mix( empty(), slotB( uv ), t * 2.0 - 1.0 );
		return;
	}

	// Push and wipe run along x; going backwards ("Anterior") they come from the other side.
	float x = transitionDir < 0.0 ? 1.0 - uv.x : uv.x;
	if( transitionType == 3 )// push: B enters from the right and pushes A out to the left
	{
		float s     = smoothstep( 0.0, 1.0, t );
		float shift = s * transitionDir;
		fragColor   = x < 1.0 - s ? slotA( uv + vec2( shift, 0.0 ) ) : slotB( uv + vec2( shift - transitionDir, 0.0 ) );
		return;
	}
	if( transitionType == 4 )// wipe: a soft edge sweeps from left to right revealing B
	{
		const float soft = 0.04;// width of the soft edge, fraction of the output width
		float edge = mix( -soft, 1.0 + soft, t );
		float k    = 1.0 - smoothstep( edge - soft * 0.5, edge + soft * 0.5, x );// 1 = B
		fragColor  = k <= 0.0 ? slotA( uv ) : k >= 1.0 ? slotB( uv ) : mix( slotA( uv ), slotB( uv ), k );
		return;
	}
	fragColor = mix( slotA( uv ), slotB( uv ), t );// crossfade
}
)";

Slideshow::Slideshow()
{
	SetMinInputs( 0 );
	SetMaxInputs( 0 );

	SetParamInfo( PI_FOLDER, "Pasta", FF_TYPE_TEXT, "" );
	SetParamInfof( PI_CHOOSE_FOLDER, "Escolher pasta", FF_TYPE_EVENT );
	SetParamInfof( PI_REFRESH, "Atualizar", FF_TYPE_EVENT );
	AddRangeParam( PI_SLIDE_SECONDS, "Tempo (s)", slideSeconds, 1.0f, 120.0f );
	AddRangeParam( PI_TRANSITION_SECONDS, "Transicao (s)", transitionSeconds, 0.0f, 5.0f );

	SetOptionParamInfo( PI_BACKGROUND, "Fundo", 3, float( BG_BLACK ) );
	SetParamElementInfo( PI_BACKGROUND, 0, "Preto", float( BG_BLACK ) );
	SetParamElementInfo( PI_BACKGROUND, 1, "Desfocado", float( BG_BLURRED ) );
	SetParamElementInfo( PI_BACKGROUND, 2, "Transparente", float( BG_TRANSPARENT ) );
	AddRangeParam( PI_BLUR, "Desfoque", blurAmount, 0.0f, 1.0f );
	AddRangeParam( PI_BG_BRIGHTNESS, "Brilho fundo", backgroundBrightness, 0.0f, 1.0f );
	UpdateBackgroundParamVisibility( false );

	SetParamInfof( PI_PREVIOUS, "Anterior", FF_TYPE_EVENT );
	SetParamInfof( PI_NEXT, "Proxima", FF_TYPE_EVENT );
	SetParamInfof( PI_PAUSE, "Pausar", FF_TYPE_EVENT );
	SetParamInfof( PI_RESTART, "Reiniciar", FF_TYPE_EVENT );
	SetParamInfo( PI_COUNTDOWN, "Proxima em", FF_TYPE_TEXT, countdownText.c_str() );

	SetOptionParamInfo( PI_FIT, "Ajuste", 4, float( FIT_FIT ) );
	SetParamElementInfo( PI_FIT, 0, "Inteira (Fit)", float( FIT_FIT ) );
	SetParamElementInfo( PI_FIT, 1, "Preencher (Fill)", float( FIT_FILL ) );
	SetParamElementInfo( PI_FIT, 2, "Esticar (Stretch)", float( FIT_STRETCH ) );
	SetParamElementInfo( PI_FIT, 3, "Original (1:1)", float( FIT_ORIGINAL ) );

	SetOptionParamInfo( PI_TRANSITION_TYPE, "Tipo transicao", 5, float( TR_CROSSFADE ) );
	SetParamElementInfo( PI_TRANSITION_TYPE, 0, "Crossfade", float( TR_CROSSFADE ) );
	SetParamElementInfo( PI_TRANSITION_TYPE, 1, "Corte", float( TR_CUT ) );
	SetParamElementInfo( PI_TRANSITION_TYPE, 2, "Fade pelo preto", float( TR_FADE_BLACK ) );
	SetParamElementInfo( PI_TRANSITION_TYPE, 3, "Empurrar (Push)", float( TR_PUSH ) );
	SetParamElementInfo( PI_TRANSITION_TYPE, 4, "Cortina (Wipe)", float( TR_WIPE ) );

	SetOptionParamInfo( PI_ORDER, "Ordem", 2, float( ORDER_NAME ) );
	SetParamElementInfo( PI_ORDER, 0, "Nome do arquivo", float( ORDER_NAME ) );
	SetParamElementInfo( PI_ORDER, 1, "Aleatoria", float( ORDER_RANDOM ) );
	SetParamInfo( PI_LOOP, "Loop", FF_TYPE_BOOLEAN, loop );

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

// Collects the folder chosen in the native dialog (if any) and makes it the slideshow folder.
// Called every frame and whenever the host reads parameters, so it also works while the clip is
// not being rendered.
void Slideshow::PollFolderPicker()
{
	std::string chosen;
	if( !folderPicker.TakeResult( chosen ) )
		return;
	SetFolder( chosen );
	RaiseParamEvent( PI_FOLDER, FF_EVENT_FLAG_VALUE );// make Resolume show (and save) the new path
}

// Sets the slideshow folder from a typed/pasted/chosen path.
void Slideshow::SetFolder( std::string path )
{
	// Accept paths pasted with quotes (Windows "Copy as path") or surrounding spaces.
	while( !path.empty() && ( path.back() == ' ' || path.back() == '"' ) )
		path.pop_back();
	while( !path.empty() && ( path.front() == ' ' || path.front() == '"' ) )
		path.erase( path.begin() );
	if( path == folderPath )
		return;
	folderPath  = path;
	folderDirty = true;
}

// Shows how many images the folder has right in the parameter name: "Pasta (8 imagens)".
void Slideshow::UpdateFolderDisplayName()
{
	std::string name = "Pasta";
	if( !folderPath.empty() )
	{
		if( files.empty() )
			name += " (sem imagens)";
		else
			name += " (" + std::to_string( files.size() ) + ( files.size() == 1 ? " imagem)" : " imagens)" );
	}
	SetParamDisplayName( PI_FOLDER, name, true );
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
	FinishTransitionNow();
	files       = playOrder == ORDER_RANDOM ? NewRound( folderFiles, "", rng ) : folderFiles;
	lastOfRound = false;
	next.Clear();
	loadingIndex  = -1;
	failedInARow  = 0;
	direction     = 1;
	wantedIndex   = WrapIndex( startIndex );
	// Put the new first image on air as soon as it is ready.
	advanceNow = true;
	StartSlideTimer( Clock::now() );
	// The on-screen image no longer belongs to the (new) list; with no images, go to background.
	if( files.empty() )
		current.Clear();
	else
		current.ForgetIndex();
}

std::string Slideshow::PathAt( int index ) const
{
	return index >= 0 && index < int( files.size() ) ? files[ size_t( index ) ].path : std::string();
}

// The image after `index`: -1 at the end of the show with Loop off. In random order, going past
// the last image starts a new round with a fresh shuffle (never opening with the same image).
int Slideshow::Following( int index )
{
	int count = int( files.size() );
	if( count == 0 )
		return -1;
	if( index < 0 )
		return 0;
	if( index + 1 < count )
		return index + 1;
	if( !loop )
		return -1;
	if( playOrder != ORDER_RANDOM || count == 1 )
		return 0;

	// The image on air (not necessarily `index`: the last file may have been unreadable) ends
	// this round. It does not open the next one, and it keeps showing "n/n".
	GpuImage& onAir = transitioning ? next : current;
	files           = NewRound( folderFiles, onAir.Path(), rng );
	onAir.ForgetIndex();
	lastOfRound = !onAir.IsEmpty();
	if( transitioning )
		current.SetIndex( FindFile( files, current.Path() ) );
	else
		next.Clear();
	loadingIndex = -1;
	return 0;
}

// The image before `index`: -1 before the first one with Loop off.
int Slideshow::Preceding( int index ) const
{
	int count = int( files.size() );
	if( count == 0 )
		return -1;
	if( index > 0 )
		return std::min( index, count ) - 1;
	return loop ? count - 1 : -1;
}

// "Atualizar" re-read the folder: update the playlist without touching
// the image on air. Removed files go away, new ones join, replaced ones are read again.
void Slideshow::ApplyFolderChange( std::vector< ImageFile > scanned )
{
	failedInARow = 0;// new or replaced files may be fine: try again
	if( scanned == folderFiles )
		return;
	folderFiles = std::move( scanned );
	std::string message = "Slideshow: a pasta mudou, " + std::to_string( folderFiles.size() ) + " imagem(ns)";
	FFGLLog::LogToHost( message.c_str() );

	const std::string& onAir = transitioning ? next.Path() : current.Path();
	ReplacePlaylist( playOrder == ORDER_RANDOM ? MergeShuffled( files, folderFiles, onAir, rng ) : folderFiles );
	UpdateFolderDisplayName();
}

// "Ordem" changed: name order, or a shuffle that goes on from the image on air.
void Slideshow::ChangeOrder()
{
	lastOfRound              = false;
	const std::string& onAir = transitioning ? next.Path() : current.Path();
	ReplacePlaylist( playOrder == ORDER_RANDOM ? ShuffledAfter( folderFiles, onAir, rng ) : folderFiles );
}

// Installs a new playlist, finding the images on screen, loading and wanted again by file name.
void Slideshow::ReplacePlaylist( std::vector< ImageFile > playlist )
{
	std::vector< ImageFile > old = std::move( files );
	files                        = std::move( playlist );
	auto oldEntry = [ &old ]( int index ) -> const ImageFile* {
		return index >= 0 && index < int( old.size() ) ? &old[ size_t( index ) ] : nullptr;
	};
	// Position in the new list of an old entry; with `sameContent`, -1 if the file was replaced.
	auto relocate = [ & ]( int oldIndex, bool sameContent ) -> int {
		const ImageFile* entry = oldEntry( oldIndex );
		if( !entry )
			return -1;
		int at = FindFile( files, entry->path );
		return ( at >= 0 && sameContent && files[ size_t( at ) ] != *entry ) ? -1 : at;
	};

	// What is on screen stays on screen, even if its file was removed.
	int oldCurrent = current.Index();
	int newCurrent = lastOfRound ? -1 : FindFile( files, current.Path() );
	if( !lastOfRound )
		current.SetIndex( newCurrent );
	if( transitioning )
	{
		next.SetIndex( FindFile( files, next.Path() ) );
		return;// what comes after is decided when the transition ends
	}

	int newWanted = relocate( wantedIndex, false );
	loadingIndex  = relocate( loadingIndex, true );// a replaced file is decoded again
	int newNext   = relocate( next.Index(), true );
	if( newNext < 0 )
		next.Clear();
	else
		next.SetIndex( newNext );

	if( files.empty() )
	{
		// Nothing left to play: the image on air stays until images come back.
		next.Clear();
		loadingIndex = -1;
		wantedIndex  = -1;
		return;
	}

	int target = -1;
	if( ( advanceNow || newCurrent < 0 ) && newWanted >= 0 )
		target = newWanted;// a pressed button, or the image that was coming after a removed one
	else if( newCurrent >= 0 )
		target = Following( newCurrent );
	else
	{
		// Continue with the first file that survived, after where we were.
		int count = int( old.size() );
		int from  = wantedIndex >= 0 ? wantedIndex : oldCurrent + 1;
		for( int k = 0; k < count && target < 0; ++k )
		{
			int i = from + k;
			if( i >= count )
			{
				if( !loop )
					break;
				i %= count;
			}
			target = FindFile( files, old[ size_t( i ) ].path );
		}
		if( target < 0 )
			target = 0;// only new files: start with them
	}
	Aim( target );
}

// Loop changed: decide again what comes after the image on air.
void Slideshow::ReAim()
{
	if( transitioning || advanceNow )
		return;
	if( lastOfRound && !loop )
		Aim( -1 );// the reshuffled next round will not happen
	else if( current.Index() >= 0 )
		Aim( Following( current.Index() ) );
}

void Slideshow::ReceiveDecodedImage()
{
	std::unique_ptr< DecodedImage > decoded = loader.TakeResult();
	if( !decoded )
		return;

	// Discard results that no longer match what we asked for (folder changed, GL re-init...).
	if( loadingIndex < 0 || loadingIndex >= int( files.size() ) || decoded->path != files[ size_t( loadingIndex ) ].path )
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
		wantedIndex = direction > 0 ? Following( index ) : Preceding( index );
	}
}

void Slideshow::RequestNextImage()
{
	if( files.empty() || loadingIndex >= 0 || !next.IsEmpty() )
		return;
	if( wantedIndex < 0 )
	{
		if( !loop )
			return;// end of the show: stay on the last image
		Aim( Following( current.Index() ) );// Loop was switched back on
		if( wantedIndex < 0 )
			return;
	}
	if( failedInARow >= int( files.size() ) )
		return;// every file failed: wait for the folder to change
	if( current.Index() == wantedIndex )
	{
		// What we want is already on screen: a single-image folder, or "Anterior" skipped
		// backwards over broken files. Start this image's time again and look ahead.
		if( advanceNow )
			RestartCurrentSlide();
		else if( files.size() > 1 )
			Aim( Following( current.Index() ) );// never wait for the image already on air
		if( wantedIndex < 0 || current.Index() == wantedIndex )
			return;
	}
	else if( playOrder == ORDER_RANDOM && current.Index() < 0 && PathAt( wantedIndex ) == current.Path() &&
	         wantedIndex + 1 < int( files.size() ) )
	{
		// A new random round would show the image on air again right away (the file before it
		// was unreadable): move it to a later place in the round.
		int later = std::uniform_int_distribution< int >( wantedIndex + 1, int( files.size() ) - 1 )( rng );
		std::swap( files[ size_t( wantedIndex ) ], files[ size_t( later ) ] );
	}

	loadingIndex = wantedIndex;
	loader.Request( files[ size_t( loadingIndex ) ].path );
}

void Slideshow::UpdateTimeline( TimePoint now )
{
	using Seconds = std::chrono::duration< float >;

	if( !transitioning )
	{
		bool onScreenIsEmpty = current.IsEmpty();
		bool slideIsOver     = SlideElapsed( now ) >= slideSeconds;// frozen while paused
		if( next.IsReady() && ( onScreenIsEmpty || slideIsOver || advanceNow ) )
		{
			transitioning      = true;
			transitionStart    = now;
			transitionProgress = 0.0f;
			transitionDir      = direction;// "Anterior" pushes/wipes the other way
			advanceNow         = false;
			StartSlideTimer( now );
		}
	}

	if( transitioning )
	{
		// A transition can never be longer than the slide itself. "Corte" is always instant.
		float duration = transitionType == TR_CUT ? 0.0f : std::min( transitionSeconds, slideSeconds );
		float progress = duration <= 0.0f ? 1.0f : Seconds( now - transitionStart ).count() / duration;
		if( progress < 1.0f )
		{
			transitionProgress = progress;
			return;
		}
		FinishTransitionNow();
	}
}

// Ends a running transition at once: the incoming image becomes the one on screen.
void Slideshow::FinishTransitionNow()
{
	if( !transitioning )
		return;
	current.Swap( next );
	next.Clear();
	transitioning      = false;
	transitionProgress = 0.0f;
	direction          = 1;
	lastOfRound        = false;
	wantedIndex        = Following( current.Index() );
}

// Makes `index` the next image to load, dropping a loaded/loading image that is not it.
void Slideshow::Aim( int index )
{
	wantedIndex = index;
	if( next.Index() != index )
		next.Clear();
	if( loadingIndex != index )
		loadingIndex = -1;// a late result for another file is discarded by ReceiveDecodedImage
}

// The image on screen starts its full time again, then the slideshow goes on forward.
void Slideshow::RestartCurrentSlide()
{
	advanceNow = false;
	direction  = 1;
	StartSlideTimer( Clock::now() );
	Aim( Following( current.Index() ) );
}

// Shows image `index` as soon as it is ready (it crossfades in like any other change).
// `dir` is where to look if that file turns out to be unreadable.
void Slideshow::GoTo( int index, int dir )
{
	FinishTransitionNow();// a press during a crossfade completes it first
	if( files.empty() )
		return;
	// With Loop off, Anterior/Proxima stop at the first/last image.
	index        = loop ? WrapIndex( index ) : std::max( 0, std::min( index, int( files.size() ) - 1 ) );
	failedInARow = 0;
	if( index == current.Index() )
	{
		RestartCurrentSlide();
		return;
	}
	direction  = dir;
	advanceNow = true;
	Aim( index );
}

// Anterior (-1) / Proxima (+1). Repeated presses add up even before the image has loaded.
void Slideshow::StepBy( int delta )
{
	FinishTransitionNow();
	int base;
	if( advanceNow && wantedIndex >= 0 )
		base = wantedIndex;// a press not shown yet
	else if( current.Index() >= 0 )
		base = current.Index();
	else
		base = wantedIndex - 1;// the image on air is no longer in the list (e.g. a random round ended)
	GoTo( base + delta, delta > 0 ? 1 : -1 );
}

// "Reiniciar": back to the first image. In random order, that is a new round.
void Slideshow::StartOver()
{
	FinishTransitionNow();
	if( files.size() > 1 && playOrder == ORDER_RANDOM )
	{
		files = NewRound( folderFiles, current.Path(), rng );
		current.ForgetIndex();
		lastOfRound = false;
		next.Clear();
		loadingIndex = -1;
	}
	GoTo( 0, 1 );
}

void Slideshow::StartSlideTimer( TimePoint now )
{
	slideStart = now;
	if( paused )
		pausedAt = now;// a new image while paused keeps its whole time for later
}

float Slideshow::SlideElapsed( TimePoint now ) const
{
	return std::chrono::duration< float >( ( paused ? pausedAt : now ) - slideStart ).count();
}

void Slideshow::SetPaused( bool pause )
{
	if( pause == paused )
		return;
	TimePoint now = Clock::now();
	if( pause )
		pausedAt = now;
	else
		slideStart += now - pausedAt;// resume where it stopped
	paused = pause;
	SetParamDisplayName( PI_PAUSE, paused ? "Continuar (pausado)" : "Pausar", true );
}

// Text of "Proxima em": seconds left on this image and its position, e.g. "7 s (3/8)".
const std::string& Slideshow::UpdateCountdownText( TimePoint now )
{
	int total = int( files.size() );
	int shown = transitioning ? next.Index() : current.Index();
	if( !transitioning && lastOfRound )
		shown = total - 1;// the next random round is already shuffled
	std::string position;
	if( shown >= 0 )
		position = " (" + std::to_string( shown + 1 ) + "/" + std::to_string( total ) + ")";

	if( folderPath.empty() )
		countdownText = "-";
	else if( files.empty() )
		countdownText = "sem imagens";
	else if( total == 1 && shown == 0 )
		countdownText = "imagem unica" + position;
	else if( shown < 0 && current.IsEmpty() )
		countdownText = "carregando";
	else// shown < 0: the file on air was removed from the folder, but it still finishes its time
	{
		float remaining = slideSeconds - SlideElapsed( now );
		if( wantedIndex < 0 && !transitioning )
			countdownText = "fim" + position;// Loop off: stays on the last image
		else if( advanceNow || remaining <= 0.0f )
			countdownText = "carregando" + position;// waiting for the next file to be ready
		else
			countdownText = std::to_string( int( std::ceil( remaining ) ) ) + " s" + position;
		if( paused )
			countdownText = "pausado - " + countdownText;
	}
	return countdownText;
}

struct Scale
{
	float x = 1.0f, y = 1.0f;
};

// Where the image goes in the output: its size (fraction of the output on each axis) and the
// shift of its centre (in output units).
struct Placement
{
	Scale scale;
	Scale offset{ 0.0f, 0.0f };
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

// Size and position of the image in the output for the "Ajuste" mode.
static Placement PlaceImage( int imageWidth, int imageHeight, const FFGLViewportStruct& viewport, int fitMode )
{
	Placement place;
	switch( fitMode )
	{
	case FIT_FILL:
		place.scale = ImageScale( imageWidth, imageHeight, viewport, true );
		break;
	case FIT_STRETCH:
		break;// scale 1 on both axes
	case FIT_ORIGINAL:
		if( imageWidth <= 0 || imageHeight <= 0 || viewport.width == 0 || viewport.height == 0 )
			break;
		place.scale = { float( imageWidth ) / float( viewport.width ), float( imageHeight ) / float( viewport.height ) };
		// Centred, the image edge falls on half an output pixel when the size difference is odd:
		// shift by half a pixel so each image pixel lands exactly on one output pixel (no blur).
		if( ( int( viewport.width ) - imageWidth ) % 2 != 0 )
			place.offset.x = 0.5f / float( viewport.width );
		if( ( int( viewport.height ) - imageHeight ) % 2 != 0 )
			place.offset.y = 0.5f / float( viewport.height );
		break;
	default:
		place.scale = ImageScale( imageWidth, imageHeight, viewport, false );
		break;
	}
	return place;
}

void Slideshow::Draw()
{
	Placement placeA = PlaceImage( current.Width(), current.Height(), currentViewport, fitMode );
	Placement placeB = PlaceImage( next.Width(), next.Height(), currentViewport, fitMode );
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
	glUniform2f( shader.FindUniform( "imageScaleA" ), placeA.scale.x, placeA.scale.y );
	glUniform2f( shader.FindUniform( "imageScaleB" ), placeB.scale.x, placeB.scale.y );
	glUniform2f( shader.FindUniform( "imageOffsetA" ), placeA.offset.x, placeA.offset.y );
	glUniform2f( shader.FindUniform( "imageOffsetB" ), placeB.offset.x, placeB.offset.y );
	glUniform2f( shader.FindUniform( "fillScaleA" ), fillA.x, fillA.y );
	glUniform2f( shader.FindUniform( "fillScaleB" ), fillB.x, fillB.y );
	glUniform1i( shader.FindUniform( "hasA" ), current.IsEmpty() ? 0 : 1 );
	glUniform1i( shader.FindUniform( "hasB" ), transitioning ? 1 : 0 );
	glUniform1f( shader.FindUniform( "mixAmount" ), transitioning ? transitionProgress : 0.0f );
	glUniform1i( shader.FindUniform( "transitionType" ), transitionType );
	glUniform1f( shader.FindUniform( "transitionDir" ), transitionDir < 0 ? -1.0f : 1.0f );
	glUniform1i( shader.FindUniform( "backgroundMode" ), backgroundMode );
	glUniform1f( shader.FindUniform( "blurAmount" ), blurAmount );
	glUniform1f( shader.FindUniform( "bgBrightness" ), backgroundBrightness );
	// No folder chosen: the plugin's own art, so a new clip gets a recognisable thumbnail.
	glUniform1i( shader.FindUniform( "placeholder" ), folderPath.empty() ? 1 : 0 );
	glUniform2f( shader.FindUniform( "outputSize" ), float( currentViewport.width ), float( currentViewport.height ) );

	quad.Draw();
}

FFResult Slideshow::ProcessOpenGL( ProcessOpenGLStruct* )
{
	PollFolderPicker();
	if( folderDirty )
	{
		folderDirty      = false;
		refreshRequested = false;
		orderDirty       = false;
		folderFiles      = ScanImageFolder( folderPath );
		std::string message = "Slideshow: " + std::to_string( folderFiles.size() ) + " imagem(ns) em " +
		                      ( folderPath.empty() ? std::string( "(nenhuma pasta)" ) : folderPath );
		FFGLLog::LogToHost( message.c_str() );
		ResetPlayback( 0 );
		UpdateFolderDisplayName();
	}
	else if( refreshRequested )
	{
		refreshRequested = false;
		ApplyFolderChange( ScanImageFolder( folderPath ) );
	}
	if( orderDirty )
	{
		orderDirty = false;
		ChangeOrder();
	}
	if( loopDirty )
	{
		loopDirty = false;
		ReAim();
	}

	ReceiveDecodedImage();
	RequestNextImage();
	next.Step( UPLOAD_BYTES_PER_FRAME );
	UpdateTimeline( Clock::now() );
	RequestNextImage();// the slot may have been freed by a finished transition

	// Tell Resolume when the countdown text changes (about once per second).
	if( UpdateCountdownText( Clock::now() ) != countdownSent )
	{
		countdownSent = countdownText;
		RaiseParamEvent( PI_COUNTDOWN, FF_EVENT_FLAG_VALUE );
	}

	Draw();
	return FF_SUCCESS;
}

FFResult Slideshow::SetFloatParameter( unsigned int index, float value )
{
	switch( index )
	{
	case PI_CHOOSE_FOLDER:
		if( ButtonPressed( value, chooseHeld ) )
			folderPicker.Open( folderPath );// non-blocking; result picked up by PollFolderPicker
		return FF_SUCCESS;
	case PI_REFRESH:
		if( ButtonPressed( value, refreshHeld ) )
			refreshRequested = true;// re-read the images of the folder, keeping the one on air
		return FF_SUCCESS;
	case PI_PREVIOUS:
		if( ButtonPressed( value, previousHeld ) )
			StepBy( -1 );
		return FF_SUCCESS;
	case PI_NEXT:
		if( ButtonPressed( value, nextHeld ) )
			StepBy( +1 );
		return FF_SUCCESS;
	case PI_PAUSE:
		if( ButtonPressed( value, pauseHeld ) )
			SetPaused( !paused );
		return FF_SUCCESS;
	case PI_RESTART:
		if( ButtonPressed( value, restartHeld ) )
			StartOver();
		return FF_SUCCESS;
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
	case PI_FIT:
	{
		int mode = int( value + 0.5f );
		fitMode  = ( mode < FIT_FIT || mode > FIT_ORIGINAL ) ? FIT_FIT : mode;
		return FF_SUCCESS;
	}
	case PI_TRANSITION_TYPE:
	{
		int type = int( value + 0.5f );
		if( type < TR_CROSSFADE || type > TR_WIPE )
			type = TR_CROSSFADE;
		if( type != transitionType )
		{
			transitionType = type;
			SetParamVisibility( PI_TRANSITION_SECONDS, transitionType != TR_CUT, true );
		}
		return FF_SUCCESS;
	}
	case PI_ORDER:
	{
		int order = int( value + 0.5f ) == ORDER_RANDOM ? ORDER_RANDOM : ORDER_NAME;
		if( order != playOrder )
		{
			playOrder  = order;
			orderDirty = true;// applied on the GL thread, with the playlist
		}
		return FF_SUCCESS;
	}
	case PI_LOOP:
	{
		bool on = value > 0.5f;
		if( on != loop )
		{
			loop      = on;
			loopDirty = true;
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
	case PI_CHOOSE_FOLDER:
		return chooseHeld ? 1.0f : 0.0f;
	case PI_REFRESH:
		return refreshHeld ? 1.0f : 0.0f;
	case PI_PREVIOUS:
		return previousHeld ? 1.0f : 0.0f;
	case PI_NEXT:
		return nextHeld ? 1.0f : 0.0f;
	case PI_PAUSE:
		return pauseHeld ? 1.0f : 0.0f;
	case PI_RESTART:
		return restartHeld ? 1.0f : 0.0f;
	case PI_SLIDE_SECONDS:
		return slideSeconds;
	case PI_BACKGROUND:
		return float( backgroundMode );
	case PI_FIT:
		return float( fitMode );
	case PI_TRANSITION_TYPE:
		return float( transitionType );
	case PI_ORDER:
		return float( playOrder );
	case PI_LOOP:
		return loop ? 1.0f : 0.0f;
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

// Buttons send 1 when pressed and 0 when released: act once per press.
bool Slideshow::ButtonPressed( float value, bool& held )
{
	bool pressed = value > 0.5f;
	bool edge    = pressed && !held;
	held         = pressed;
	return edge;
}

FFResult Slideshow::SetTextParameter( unsigned int index, const char* value )
{
	switch( index )
	{
	case PI_FOLDER:
		SetFolder( value ? value : "" );
		return FF_SUCCESS;
	case PI_COUNTDOWN:
		// Read-only: ignore edits (and the value saved in the composition) and show the real one.
		RaiseParamEvent( PI_COUNTDOWN, FF_EVENT_FLAG_VALUE );
		return FF_SUCCESS;
	default:
		return FF_FAIL;
	}
}

char* Slideshow::GetTextParameter( unsigned int index )
{
	switch( index )
	{
	case PI_FOLDER:
		PollFolderPicker();
		return const_cast< char* >( folderPath.c_str() );
	case PI_COUNTDOWN:
		return const_cast< char* >( UpdateCountdownText( Clock::now() ).c_str() );
	default:
		return nullptr;
	}
}

char* Slideshow::GetParameterDisplay( unsigned int index )
{
	switch( index )
	{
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
