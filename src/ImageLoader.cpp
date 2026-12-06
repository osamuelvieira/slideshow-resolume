#include "ImageLoader.h"
#include <stb_image.h>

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
	image->ok = true;
	return image;
}
