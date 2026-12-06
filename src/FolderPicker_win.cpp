// Windows folder dialog (IFileOpenDialog with FOS_PICKFOLDERS), shown on its own thread so
// Resolume keeps rendering while it is open.
#include <functional>
#include <string>
#include <thread>
#include "FolderPicker.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>

static std::wstring Widen( const std::string& utf8 )
{
	if( utf8.empty() )
		return std::wstring();
	int length = MultiByteToWideChar( CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0 );
	std::wstring wide( length > 0 ? length - 1 : 0, L'\0' );
	if( length > 1 )
		MultiByteToWideChar( CP_UTF8, 0, utf8.c_str(), -1, &wide[ 0 ], length );
	return wide;
}

static std::string Narrow( const wchar_t* wide )
{
	if( !wide || !*wide )
		return std::string();
	int length = WideCharToMultiByte( CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr );
	std::string utf8( length > 0 ? length - 1 : 0, '\0' );
	if( length > 1 )
		WideCharToMultiByte( CP_UTF8, 0, wide, -1, &utf8[ 0 ], length, nullptr, nullptr );
	return utf8;
}

static void RunDialog( const std::string& initialFolder, const std::function< void( bool, const std::string& ) >& done )
{
	std::string chosen;
	HRESULT init = CoInitializeEx( nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE );

	IFileOpenDialog* dialog = nullptr;
	if( SUCCEEDED( CoCreateInstance( __uuidof( FileOpenDialog ), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS( &dialog ) ) ) )
	{
		DWORD options = 0;
		dialog->GetOptions( &options );
		dialog->SetOptions( options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST );
		dialog->SetTitle( L"Slideshow: escolha a pasta das imagens" );
		dialog->SetOkButtonLabel( L"Escolher pasta" );

		if( !initialFolder.empty() )
		{
			IShellItem* start = nullptr;
			if( SUCCEEDED( SHCreateItemFromParsingName( Widen( initialFolder ).c_str(), nullptr, IID_PPV_ARGS( &start ) ) ) )
			{
				dialog->SetFolder( start );
				start->Release();
			}
		}

		// No owner window: the dialog must not disable Resolume's window while it is open.
		if( SUCCEEDED( dialog->Show( nullptr ) ) )
		{
			IShellItem* item = nullptr;
			if( SUCCEEDED( dialog->GetResult( &item ) ) )
			{
				PWSTR path = nullptr;
				if( SUCCEEDED( item->GetDisplayName( SIGDN_FILESYSPATH, &path ) ) )
				{
					chosen = Narrow( path );
					CoTaskMemFree( path );
				}
				item->Release();
			}
		}
		dialog->Release();
	}

	if( SUCCEEDED( init ) )
		CoUninitialize();
	done( !chosen.empty(), chosen );
}

void ShowNativeFolderDialog( const std::string& initialFolder, std::function< void( bool ok, const std::string& folder ) > done )
{
	std::thread( RunDialog, initialFolder, std::move( done ) ).detach();
}
