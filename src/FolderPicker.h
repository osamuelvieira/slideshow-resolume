#pragma once
#include <functional>
#include <memory>
#include <mutex>
#include <string>

// Opens the operating system's own folder dialog (Explorer on Windows, Finder on macOS).
// FFGL has no folder parameter type, so the plugin shows the dialog itself.
//
// The dialog never blocks the caller: Resolume keeps rendering while it is open. The chosen
// folder is collected later with TakeResult() (poll it every frame).
class FolderPicker
{
public:
	FolderPicker();

	// Returns false if a dialog of this picker is already open.
	bool Open( const std::string& initialFolder );

	// True once, after the operator confirmed a folder (UTF-8 path in `folder`).
	bool TakeResult( std::string& folder );

private:
	// Shared with the dialog, which may outlive the plugin instance.
	struct State
	{
		std::mutex mutex;
		bool open      = false;
		bool hasResult = false;
		std::string result;
	};
	std::shared_ptr< State > state;
};

// Platform part (FolderPicker_win.cpp / FolderPicker_mac.mm). Must not block; `done` may be
// called from any thread, with ok=false if the dialog was cancelled or failed.
void ShowNativeFolderDialog( const std::string& initialFolder, std::function< void( bool ok, const std::string& folder ) > done );
