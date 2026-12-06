#pragma once
#include <FFGLSDK.h>
#include <chrono>
#include <random>
#include <string>
#include <vector>
#include "GpuImage.h"
#include "ImageLoader.h"
#include "FolderPicker.h"
#include "FolderScanner.h"
#include "FolderWatcher.h"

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
	void PollFolderPicker();
	void SetFolder( std::string path );
	void UpdateFolderDisplayName();
	void ResetPlayback( int startIndex );
	void ApplyFolderChange( std::vector< ImageFile > scanned );
	void ChangeOrder();
	void ReplacePlaylist( std::vector< ImageFile > playlist );
	void ReAim();
	int Following( int index );
	int Preceding( int index ) const;
	std::string PathAt( int index ) const;
	void ReceiveDecodedImage();
	void RequestNextImage();
	void UpdateTimeline( TimePoint now );
	void Draw();
	int WrapIndex( int index ) const;

	// Manual controls (Anterior, Proxima, Pausar, Reiniciar)
	bool ButtonPressed( float value, bool& held );
	void FinishTransitionNow();
	void Aim( int index );
	void RestartCurrentSlide();
	void GoTo( int index, int dir );
	void StepBy( int delta );
	void StartOver();
	void SetPaused( bool pause );
	void StartSlideTimer( TimePoint now );
	float SlideElapsed( TimePoint now ) const;
	const std::string& UpdateCountdownText( TimePoint now );

	// Folder: typed/pasted in "Pasta" or chosen with the system dialog ("Escolher pasta").
	std::string folderPath;// folder being played ("" = none)
	FolderPicker folderPicker;
	bool chooseHeld  = false;
	bool refreshHeld = false;
	bool nextHeld     = false;
	bool previousHeld = false;
	bool pauseHeld    = false;
	bool restartHeld  = false;

	// Timing parameters
	float slideSeconds      = 12.0f;
	float transitionSeconds = 1.0f;

	// Background around images that do not cover the whole canvas
	int backgroundMode         = 0;// BackgroundMode
	float blurAmount           = 0.5f;
	float backgroundBrightness = 0.6f;

	// Framing of the image in the output ("Ajuste")
	int fitMode = 0;// FitMode

	// Look of the change between images ("Tipo transicao")
	int transitionType = 0;// TransitionType

	// Play order ("Ordem") and what happens after the last image ("Loop").
	int playOrder = 0;// PlayOrder
	bool loop     = true;
	bool lastOfRound = false;// the image on screen ended a random round that was already reshuffled
	bool orderDirty  = false;// "Ordem"/"Loop" changed: applied on the GL thread
	bool loopDirty   = false;
	std::mt19937 rng{ std::random_device{}() };

	// Folder contents. `folderFiles` is the folder in natural order; `files` is the playlist
	// (the same, or shuffled). Image indexes everywhere refer to `files`.
	std::vector< ImageFile > folderFiles;
	std::vector< ImageFile > files;
	bool folderDirty      = false;// another folder: start over
	bool refreshRequested = false;// "Atualizar": re-read the folder without cutting what is on air
	FolderWatcher watcher;        // automatic re-read when the folder changes

	// Loading pipeline: decode on a worker thread, then upload into `next` a little per frame.
	ImageLoader loader;
	int loadingIndex     = -1;// index being decoded, -1 = none
	int wantedIndex      = 0; // next index to show, -1 = none (end of the show with Loop off)
	int failedInARow     = 0; // consecutive unreadable files, to stop retrying a broken folder
	int direction        = 1; // +1 forward, -1 after "Anterior" (to skip broken files backwards)
	bool advanceNow      = false;// show `wantedIndex` as soon as it is ready, without waiting the timer

	// Pause: the slide timer is frozen at `pausedAt` (transitions already running still finish).
	bool paused = false;
	TimePoint pausedAt;

	// Countdown shown in the "Proxima em" text parameter.
	std::string countdownText = "-";
	std::string countdownSent;// last value announced to Resolume

	// Two slots: what is on screen and what comes next.
	GpuImage current;
	GpuImage next;
	bool transitioning = false;
	TimePoint slideStart;
	TimePoint transitionStart;
	float transitionProgress = 0.0f;
	int transitionDir        = 1;// direction of the running transition (-1 after "Anterior")
	bool glReady = false;

	ffglex::FFGLShader shader;
	ffglex::FFGLScreenQuad quad;
	char displayBuffer[ 256 ] = {};
};
