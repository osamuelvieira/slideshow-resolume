#include "GpuImage.h"
#include <algorithm>
#include <utility>

using namespace ffglex;

GpuImage::~GpuImage()
{
	// Textures must be freed through Release() on the GL thread (DeInitGL).
}

void GpuImage::Begin( std::unique_ptr< DecodedImage > image, int newIndex )
{
	bool sameSize = texture != 0 && image->width == width && image->height == height;
	width         = image->width;
	height        = image->height;
	index         = newIndex;
	path          = image->path;
	hasContent    = true;
	pending       = std::move( image );
	rowsUploaded  = 0;

	if( texture == 0 )
		glGenTextures( 1, &texture );

	Scoped2DTextureBinding binding( texture );
	if( !sameSize )
		glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

	// The thumbnail is tiny (<= 256 px, ~256 KB): upload it at once, with mipmaps for the blur.
	if( thumbnail == 0 )
		glGenTextures( 1, &thumbnail );
	Scoped2DTextureBinding thumbBinding( thumbnail );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, pending->thumbWidth, pending->thumbHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE,
	              pending->thumbPixels.data() );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
	glGenerateMipmap( GL_TEXTURE_2D );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
}

bool GpuImage::Step( size_t maxBytes )
{
	if( !pending )
		return hasContent;

	size_t rowBytes = size_t( width ) * 4;
	int rows        = int( std::max< size_t >( 1, maxBytes / rowBytes ) );
	rows            = std::min( rows, height - rowsUploaded );

	Scoped2DTextureBinding binding( texture );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexSubImage2D( GL_TEXTURE_2D, 0, 0, rowsUploaded, width, rows, GL_RGBA, GL_UNSIGNED_BYTE,
	                 pending->pixels.data() + rowsUploaded * rowBytes );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );

	rowsUploaded += rows;
	if( rowsUploaded >= height )
		pending.reset();// frees the CPU copy
	return pending == nullptr;
}

void GpuImage::Clear()
{
	index        = -1;
	path.clear();
	hasContent   = false;
	rowsUploaded = 0;
	pending.reset();
}

void GpuImage::Release()
{
	if( texture != 0 )
		glDeleteTextures( 1, &texture );
	if( thumbnail != 0 )
		glDeleteTextures( 1, &thumbnail );
	texture      = 0;
	thumbnail    = 0;
	width        = 0;
	height       = 0;
	index        = -1;
	path.clear();
	hasContent   = false;
	rowsUploaded = 0;
	pending.reset();
}

void GpuImage::Swap( GpuImage& other )
{
	std::swap( texture, other.texture );
	std::swap( thumbnail, other.thumbnail );
	std::swap( width, other.width );
	std::swap( height, other.height );
	std::swap( index, other.index );
	std::swap( path, other.path );
	std::swap( hasContent, other.hasContent );
	std::swap( pending, other.pending );
	std::swap( rowsUploaded, other.rowsUploaded );
}
