#pragma once
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Image decoded to 8-bit RGBA in CPU memory, rows top-to-bottom.
struct DecodedImage
{
	std::string path;
	int width  = 0;
	int height = 0;
	std::vector< uint8_t > pixels;
	// Small copy (longest side <= THUMBNAIL_SIZE) used for the blurred background.
	int thumbWidth  = 0;
	int thumbHeight = 0;
	std::vector< uint8_t > thumbPixels;
	bool ok = false;
	std::string error;
};

static const int THUMBNAIL_SIZE = 256;

// Decodes images on a background thread so that the render thread never blocks on disk
// access or PNG/JPG decoding (a 6144x1536 image can take ~100+ ms to decode).
//
// Usage from the render thread:  Request(path)  ...later...  TakeResult()
// Only the most recent request matters: a newer Request() replaces a pending one.
class ImageLoader
{
public:
	ImageLoader();
	~ImageLoader();

	ImageLoader( const ImageLoader& )            = delete;
	ImageLoader& operator=( const ImageLoader& ) = delete;

	void Request( const std::string& path );

	// Returns the finished image, or nullptr if nothing new is ready.
	std::unique_ptr< DecodedImage > TakeResult();

	// Largest width/height accepted (the GPU's GL_MAX_TEXTURE_SIZE). 0 = no limit.
	void SetMaxDimension( int maxDimension );

private:
	void WorkerLoop();
	static std::unique_ptr< DecodedImage > Decode( const std::string& path, int maxDimension );

	std::mutex mutex;
	std::condition_variable wakeUp;
	std::string pendingPath;
	bool hasPending = false;
	bool quit       = false;
	int maxDimension = 0;
	std::unique_ptr< DecodedImage > result;
	std::thread worker;
};
