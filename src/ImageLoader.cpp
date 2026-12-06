#include "ImageLoader.h"
#include <stb_image.h>
#include <algorithm>

// Box-filter downscale of RGBA pixels so the longest side is at most THUMBNAIL_SIZE.
// Runs on the worker thread, so the render thread never pays for it.
static void MakeThumbnail( DecodedImage& image )
{
	int w = image.width, h = image.height;
	float factor = std::max( 1.0f, float( std::max( w, h ) ) / float( THUMBNAIL_SIZE ) );
	int tw = std::max( 1, int( w / factor + 0.5f ) );
	int th = std::max( 1, int( h / factor + 0.5f ) );

	image.thumbWidth  = tw;
	image.thumbHeight = th;
	image.thumbPixels.assign( size_t( tw ) * th * 4, 0 );

	for( int ty = 0; ty < th; ++ty )
	{
		int y0 = ty * h / th, y1 = std::max( y0 + 1, ( ty + 1 ) * h / th );
		for( int tx = 0; tx < tw; ++tx )
		{
			int x0 = tx * w / tw, x1 = std::max( x0 + 1, ( tx + 1 ) * w / tw );
			uint32_t sum[ 4 ] = { 0, 0, 0, 0 };
			for( int y = y0; y < y1; ++y )
			{
				const uint8_t* row = image.pixels.data() + ( size_t( y ) * w + x0 ) * 4;
				for( int x = x0; x < x1; ++x, row += 4 )
					for( int c = 0; c < 4; ++c )
						sum[ c ] += row[ c ];
			}
			uint32_t count = uint32_t( ( y1 - y0 ) * ( x1 - x0 ) );
			uint8_t* out   = image.thumbPixels.data() + ( size_t( ty ) * tw + tx ) * 4;
			for( int c = 0; c < 4; ++c )
				out[ c ] = uint8_t( sum[ c ] / count );
		}
	}
}

ImageLoader::ImageLoader()
{
	worker = std::thread( &ImageLoader::WorkerLoop, this );
}

ImageLoader::~ImageLoader()
{
	{
		std::lock_guard< std::mutex > lock( mutex );
		quit = true;
	}
	wakeUp.notify_all();
	if( worker.joinable() )
		worker.join();
}

void ImageLoader::Request( const std::string& path )
{
	{
		std::lock_guard< std::mutex > lock( mutex );
		pendingPath = path;
		hasPending  = true;
	}
	wakeUp.notify_all();
}

std::unique_ptr< DecodedImage > ImageLoader::TakeResult()
{
	std::lock_guard< std::mutex > lock( mutex );
	return std::move( result );
}

void ImageLoader::SetMaxDimension( int value )
{
	std::lock_guard< std::mutex > lock( mutex );
	maxDimension = value;
}

void ImageLoader::WorkerLoop()
{
	for( ;; )
	{
		std::string path;
		int maxDim;
		{
			std::unique_lock< std::mutex > lock( mutex );
			wakeUp.wait( lock, [ this ] { return quit || hasPending; } );
			if( quit )
				return;
			path       = pendingPath;
			maxDim     = maxDimension;
			hasPending = false;
		}

		std::unique_ptr< DecodedImage > decoded = Decode( path, maxDim );

		std::lock_guard< std::mutex > lock( mutex );
		// Drop the result if a newer request arrived meanwhile; it will be decoded next.
		if( !hasPending )
			result = std::move( decoded );
	}
}

std::unique_ptr< DecodedImage > ImageLoader::Decode( const std::string& path, int maxDim )
{
	auto image  = std::make_unique< DecodedImage >();
	image->path = path;

	int w = 0, h = 0, channels = 0;
	if( !stbi_info( path.c_str(), &w, &h, &channels ) )
	{
		image->error = std::string( "formato não suportado ou arquivo ilegível: " ) + stbi_failure_reason();
		return image;
	}
	if( maxDim > 0 && ( w > maxDim || h > maxDim ) )
	{
		image->error = "imagem maior que o limite da GPU (" + std::to_string( w ) + "x" + std::to_string( h ) +
		               ", máximo " + std::to_string( maxDim ) + ")";
		return image;
	}

	unsigned char* data = stbi_load( path.c_str(), &w, &h, &channels, 4 );
	if( !data )
	{
		image->error = std::string( "falha ao decodificar: " ) + stbi_failure_reason();
		return image;
	}

	image->width  = w;
	image->height = h;
	image->pixels.assign( data, data + static_cast< size_t >( w ) * h * 4 );
	stbi_image_free( data );
	MakeThumbnail( *image );
	image->ok = true;
	return image;
}
