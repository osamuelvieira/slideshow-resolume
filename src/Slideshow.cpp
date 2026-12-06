#include "Slideshow.h"
#include <algorithm>
#include <string>

using namespace ffglex;

// Parameter names are used by Resolume to save compositions: never rename them once released.
enum ParamIndex : FFUInt32
{
	PI_IMAGES = 0,
};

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

// uv (0..1, origin bottom-left) is mapped into image space using `scale`, which is the fraction of
// the output covered by the image on each axis (fit). Outside the image we draw `background`.
static const char fragmentShaderCode[] = R"(#version 410 core
uniform sampler2D image;
uniform vec2 scale;
uniform int hasImage;
uniform vec4 background;
in vec2 uv;
out vec4 fragColor;
void main()
{
	vec2 p = ( uv - 0.5 ) / scale + 0.5;
	if( hasImage == 0 || p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 )
	{
		fragColor = background;
		return;
	}
	// Images are stored top row first; flip vertically.
	fragColor = texture( image, vec2( p.x, 1.0 - p.y ) );
}
)";

Slideshow::Slideshow()
{
	SetMinInputs( 0 );
	SetMaxInputs( 0 );

	SetFileParamInfo( PI_IMAGES, "Imagens", { "png", "jpg", "jpeg", "bmp", "tga" }, "" );

	FFGLLog::LogToHost( "Slideshow " SLIDESHOW_VERSION_STRING " criado" );
}

Slideshow::~Slideshow() = default;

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

	// A saved composition may have set the path before the GL context existed.
	if( !imagePath.empty() && texture == 0 )
		loader.Request( imagePath );

	return CFFGLPlugin::InitGL( vp );
}

FFResult Slideshow::DeInitGL()
{
	ReleaseTexture();
	shader.FreeGLResources();
	quad.Release();
	return FF_SUCCESS;
}

void Slideshow::UploadTexture( const DecodedImage& image )
{
	if( texture == 0 )
		glGenTextures( 1, &texture );

	Scoped2DTextureBinding textureBinding( texture );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data() );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

	imageWidth  = image.width;
	imageHeight = image.height;
}

void Slideshow::ReleaseTexture()
{
	if( texture != 0 )
		glDeleteTextures( 1, &texture );
	texture     = 0;
	imageWidth  = 0;
	imageHeight = 0;
}

FFResult Slideshow::ProcessOpenGL( ProcessOpenGLStruct* )
{
	if( std::unique_ptr< DecodedImage > decoded = loader.TakeResult() )
	{
		if( decoded->ok )
		{
			UploadTexture( *decoded );
		}
		else
		{
			std::string message = "Slideshow: " + decoded->path + ": " + decoded->error;
			FFGLLog::LogToHost( message.c_str() );
		}
	}

	// Fit: keep the image aspect ratio, letterbox/pillarbox the rest.
	float scaleX = 1.0f, scaleY = 1.0f;
	if( imageWidth > 0 && imageHeight > 0 && currentViewport.width > 0 && currentViewport.height > 0 )
	{
		float imageAspect  = float( imageWidth ) / float( imageHeight );
		float outputAspect = float( currentViewport.width ) / float( currentViewport.height );
		if( imageAspect > outputAspect )
			scaleY = outputAspect / imageAspect;
		else
			scaleX = imageAspect / outputAspect;
	}

	ScopedShaderBinding shaderBinding( shader.GetGLID() );
	ScopedSamplerActivation samplerActivation( 0 );
	Scoped2DTextureBinding textureBinding( texture );

	glUniform1i( shader.FindUniform( "image" ), 0 );
	glUniform2f( shader.FindUniform( "scale" ), scaleX, scaleY );
	glUniform1i( shader.FindUniform( "hasImage" ), texture != 0 ? 1 : 0 );
	glUniform4f( shader.FindUniform( "background" ), 0.0f, 0.0f, 0.0f, 1.0f );

	quad.Draw();
	return FF_SUCCESS;
}

FFResult Slideshow::SetFloatParameter( unsigned int, float )
{
	return FF_FAIL;
}

float Slideshow::GetFloatParameter( unsigned int )
{
	return 0.0f;
}

FFResult Slideshow::SetTextParameter( unsigned int index, const char* value )
{
	if( index != PI_IMAGES )
		return FF_FAIL;

	std::string newPath = value ? value : "";
	if( newPath == imagePath )
		return FF_SUCCESS;

	imagePath = newPath;
	if( !imagePath.empty() )
		loader.Request( imagePath );
	return FF_SUCCESS;
}

char* Slideshow::GetTextParameter( unsigned int index )
{
	if( index != PI_IMAGES )
		return nullptr;
	return const_cast< char* >( imagePath.c_str() );
}
