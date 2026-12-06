#pragma once
#include <FFGLSDK.h>
#include <chrono>
#include <string>
#include <vector>
#include "GpuImage.h"
#include "ImageLoader.h"
#include "Library.h"

// FFGL source plugin: plays all images of a folder in sequence inside a single Resolume clip,
// with its own timer, so it keeps running no matter which deck is open.
class Slideshow : public CFFGLPlugin
{
public:
	Slideshow();
	~Slideshow() override;

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pGL ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetTextParameter( unsigned int index ) override;
	char* GetParameterDisplay( unsigned int index ) override;

private:
	using Clock     = std::chrono::steady_clock;
	using TimePoint = Clock::time_point;

	void AddRangeParam( unsigned int index, const char* name, float defaultValue, float min, float max );
	void UpdateBackgroundParamVisibility( bool raiseEvent );
	void RefreshLibrary( bool raiseEvent );
	void ApplyFolderSelection();
	void ResetPlayback( int startIndex );
	void ReceiveDecodedImage();
	void RequestNextImage();
	void UpdateTimeline( TimePoint now );
	void Draw();
	int WrapIndex( int index ) const;

	// Library: its subfolders are offered in the "Pasta" option list.
	std::string libraryText;// "Biblioteca" parameter as typed ("" = default)
	std::string libraryRoot;// effective library path
	std::vector< LibraryFolder > folders;
	float selectedFolderValue = 0.0f;// option value of the chosen folder (0 = none)
	std::string selectedFolderName;
	std::string folderPath;// folder being played ("" = none)
	bool refreshHeld = false;

	// Timing parameters
	float slideSeconds      = 12.0f;
	float transitionSeconds = 1.0f;

	// Background around images that do not cover the whole canvas
	int backgroundMode         = 0;// BackgroundMode
	float blurAmount           = 0.5f;
	float backgroundBrightness = 0.6f;

	// Folder contents (UTF-8 paths, natural order)
	std::vector< std::string > files;
	bool folderDirty = false;

	// Loading pipeline: decode on a worker thread, then upload into `next` a little per frame.
	ImageLoader loader;
	int loadingIndex     = -1;// index being decoded, -1 = none
	int wantedIndex      = 0; // next index to show
	int failedInARow     = 0; // consecutive unreadable files, to stop retrying a broken folder

	// Two slots: what is on screen and what comes next.
	GpuImage current;
	GpuImage next;
	bool transitioning = false;
	TimePoint slideStart;
	TimePoint transitionStart;
	float transitionProgress = 0.0f;
	bool glReady = false;

	ffglex::FFGLShader shader;
	ffglex::FFGLScreenQuad quad;
	char displayBuffer[ 256 ] = {};
};
