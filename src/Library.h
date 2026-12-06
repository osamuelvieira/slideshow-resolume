#pragma once
#include <string>
#include <vector>

// The "library" is a folder whose subfolders are the slideshows the operator can pick
// (e.g. Documents/Slideshow/Domingo manha, Documents/Slideshow/Santa Ceia).

struct LibraryFolder
{
	std::string name;// folder name (UTF-8)
	std::string path;// full path (UTF-8)
	int imageCount = 0;
	float value    = 0.0f;// stable option value, see FolderOptionValue
};

// <Documents>/Slideshow. Uses the real Documents location (it may be redirected, e.g. to OneDrive).
std::string DefaultLibraryPath();

// Creates the folder (and parents) if missing. Returns true if it exists afterwards.
bool EnsureFolderExists( const std::string& path );

// Non-hidden subfolders of `libraryPath`, natural order, with their image counts.
std::vector< LibraryFolder > ListLibrary( const std::string& libraryPath );

// Value used for a folder in the "Pasta" option list. Derived from the folder name, so a saved
// composition still points to the same folder after other folders are added or removed.
// Never 0 (0 is reserved for "no folder").
float FolderOptionValue( const std::string& folderName );
