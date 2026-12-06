#include "FolderWatcher.h"
#include <utility>

FolderWatcher::FolderWatcher( std::chrono::milliseconds interval ) : interval( interval )
{
	worker = std::thread( &FolderWatcher::WorkerLoop, this );
}

FolderWatcher::~FolderWatcher()
{
	{
		std::lock_guard< std::mutex > lock( mutex );
		quit = true;
	}
	wakeUp.notify_all();
	if( worker.joinable() )
		worker.join();
}

void FolderWatcher::Watch( const std::string& newFolder, std::vector< ImageFile > newKnown )
{
	std::lock_guard< std::mutex > lock( mutex );
	folder = newFolder;
	known  = std::move( newKnown );
	++generation;
	hasCandidate = false;
	hasChange    = false;
	changed.clear();
}

bool FolderWatcher::TakeChange( std::vector< ImageFile >& files )
{
	std::lock_guard< std::mutex > lock( mutex );
	if( !hasChange )
		return false;
	files     = std::move( changed );
	hasChange = false;
	changed.clear();
	return true;
}

void FolderWatcher::WorkerLoop()
{
	std::unique_lock< std::mutex > lock( mutex );
	for( ;; )
	{
		wakeUp.wait_for( lock, interval, [ this ] { return quit; } );
		if( quit )
			return;
		if( folder.empty() )
			continue;

		std::string scanFolder = folder;
		unsigned scanGeneration = generation;
		lock.unlock();
		std::vector< ImageFile > scanned = ScanImageFolder( scanFolder );
		lock.lock();
		if( quit )
			return;
		if( scanGeneration != generation )
			continue;// the folder (or the known list) changed while scanning

		if( scanned == known )
		{
			hasCandidate = false;// back to what the plugin has (e.g. a file copied and removed)
			continue;
		}
		if( hasCandidate && scanned == candidate )
		{
			// Stable for two scans: report it.
			known        = scanned;
			changed      = std::move( scanned );
			hasChange    = true;
			hasCandidate = false;
			continue;
		}
		candidate    = std::move( scanned );
		hasCandidate = true;
	}
}
