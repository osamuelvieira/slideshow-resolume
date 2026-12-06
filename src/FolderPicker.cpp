#include <functional>
#include "FolderPicker.h"

FolderPicker::FolderPicker() :
	state( std::make_shared< State >() )
{
}

bool FolderPicker::Open( const std::string& initialFolder )
{
	{
		std::lock_guard< std::mutex > lock( state->mutex );
		if( state->open )
			return false;
		state->open = true;
	}

	std::shared_ptr< State > shared = state;
	ShowNativeFolderDialog( initialFolder, [ shared ]( bool ok, const std::string& folder ) {
		std::lock_guard< std::mutex > lock( shared->mutex );
		shared->open = false;
		if( ok && !folder.empty() )
		{
			shared->result    = folder;
			shared->hasResult = true;
		}
	} );
	return true;
}

bool FolderPicker::TakeResult( std::string& folder )
{
	std::lock_guard< std::mutex > lock( state->mutex );
	if( !state->hasResult )
		return false;
	folder           = state->result;
	state->hasResult = false;
	return true;
}
