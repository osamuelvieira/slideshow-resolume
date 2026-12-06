#pragma once
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "FolderScanner.h"

// Re-reads the slideshow folder on a background thread (directory access can be slow on Windows,
// with antivirus or network drives) and reports when its images change.
//
// A change is only reported after two consecutive scans agree, so a file that is still being
// copied (size or date still changing) is not picked up half-written.
//
// Usage from the render thread:  Watch(folder, list being shown)  ...every frame...  TakeChange()
class FolderWatcher
{
public:
	explicit FolderWatcher( std::chrono::milliseconds interval = std::chrono::milliseconds( 1000 ) );
	~FolderWatcher();

	FolderWatcher( const FolderWatcher& )            = delete;
	FolderWatcher& operator=( const FolderWatcher& ) = delete;

	// Starts watching `folder` ("" = stop). `known` is the list the plugin already has.
	void Watch( const std::string& folder, std::vector< ImageFile > known );

	// Returns true and fills `files` (natural order) when the folder changed since the last call.
	bool TakeChange( std::vector< ImageFile >& files );

private:
	void WorkerLoop();

	const std::chrono::milliseconds interval;
	std::mutex mutex;
	std::condition_variable wakeUp;
	std::string folder;
	unsigned generation = 0;// bumped by Watch(): a scan started before it is discarded
	std::vector< ImageFile > known;
	std::vector< ImageFile > candidate;// differs from `known`, waiting for a second identical scan
	bool hasCandidate = false;
	std::vector< ImageFile > changed;
	bool hasChange = false;
	bool quit      = false;
	std::thread worker;
};
