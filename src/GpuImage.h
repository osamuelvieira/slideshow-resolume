#pragma once
#include <FFGLSDK.h>
#include <memory>
#include "ImageLoader.h"

// One image living in a GL texture. The upload of a decoded image is spread over several
// frames (Step) so that a 6144x1536 image (~38 MB) never causes a visible frame drop.
// All methods must be called on the GL thread.
class GpuImage
{
public:
	GpuImage() = default;
	~GpuImage();
	GpuImage( const GpuImage& )            = delete;
	GpuImage& operator=( const GpuImage& ) = delete;

	// Starts uploading `image` (replaces any previous content).
	void Begin( std::unique_ptr< DecodedImage > image, int index );
	// Uploads up to `maxBytes` more pixel data. Returns true when the texture is complete.
	bool Step( size_t maxBytes );
	// Marks the slot empty but keeps the texture object, to be reused by the next Begin().
	void Clear();
	// Frees the GL texture.
	void Release();

	bool IsEmpty() const { return !hasContent; }
	bool IsReady() const { return hasContent && pending == nullptr; }
	// Keeps the image visible but no longer tied to a position in the folder list.
	void ForgetIndex() { index = -1; }
	// New position of the same file after the playlist changed (-1 = no longer in it).
	void SetIndex( int newIndex ) { index = newIndex; }
	GLuint Texture() const { return texture; }
	GLuint Thumbnail() const { return thumbnail; }// small copy for the blurred background
	int Width() const { return width; }
	int Height() const { return height; }
	int Index() const { return index; }// position in the playlist, -1 if none
	const std::string& Path() const { return path; }// file shown ("" if empty)

	void Swap( GpuImage& other );

private:
	GLuint texture   = 0;
	GLuint thumbnail = 0;
	int width      = 0;
	int height     = 0;
	int index      = -1;
	std::string path;
	bool hasContent = false;
	std::unique_ptr< DecodedImage > pending;// pixels still to upload
	int rowsUploaded = 0;
};
