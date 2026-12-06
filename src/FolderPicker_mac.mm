// macOS folder dialog (NSOpenPanel). AppKit UI must run on the main thread, and the panel is
// opened with beginWithCompletionHandler, which does not block: Resolume keeps rendering.
#include <functional>
#include <string>
#include "FolderPicker.h"
#import <Cocoa/Cocoa.h>

void ShowNativeFolderDialog( const std::string& initialFolder, std::function< void( bool ok, const std::string& folder ) > done )
{
	std::string start                                         = initialFolder;
	std::function< void( bool, const std::string& ) > callback = std::move( done );

	dispatch_async( dispatch_get_main_queue(), ^{
		NSOpenPanel* panel             = [NSOpenPanel openPanel];
		panel.canChooseDirectories     = YES;
		panel.canChooseFiles           = NO;
		panel.allowsMultipleSelection  = NO;
		panel.canCreateDirectories     = YES;
		panel.message                  = @"Slideshow: escolha a pasta das imagens";
		panel.prompt                   = @"Escolher pasta";
		if( !start.empty() )
		{
			NSString* path = [NSString stringWithUTF8String:start.c_str()];
			if( path )
				panel.directoryURL = [NSURL fileURLWithPath:path isDirectory:YES];
		}
		[NSApp activateIgnoringOtherApps:YES];
		[panel beginWithCompletionHandler:^( NSModalResponse response ) {
			if( response == NSModalResponseOK && panel.URL.path )
				callback( true, std::string( panel.URL.path.UTF8String ) );
			else
				callback( false, std::string() );
		}];
	} );
}
