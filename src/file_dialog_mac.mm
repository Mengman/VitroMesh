#include "file_dialog.h"

#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

std::vector<std::string> openMeshFilesDialog() {
  std::vector<std::string> paths;
  @autoreleasepool {
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    [panel setTitle:@"Open Mesh Files"];
    [panel setPrompt:@"Open"];
    [panel setCanChooseFiles:YES];
    [panel setCanChooseDirectories:NO];
    [panel setAllowsMultipleSelection:YES];

    NSMutableArray<UTType*>* allowedTypes = [NSMutableArray array];
    NSArray<NSString*>* exts = @[ @"stl", @"ply", @"obj", @"off", @"xyz", @"pts" ];
    for (NSString* ext in exts) {
      UTType* ut = [UTType typeWithFilenameExtension:ext];
      if (ut != nil) {
        [allowedTypes addObject:ut];
      }
    }
    if ([allowedTypes count] > 0) {
      [panel setAllowedContentTypes:allowedTypes];
    }

    if ([panel runModal] == NSModalResponseOK) {
      for (NSURL* url in [panel URLs]) {
        if ([url isFileURL]) {
          const char* utf8 = [[url path] UTF8String];
          if (utf8) {
            paths.emplace_back(utf8);
          }
        }
      }
    }
  }
  return paths;
}

std::string openFolderDialog() {
  std::string folder;
  @autoreleasepool {
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    [panel setTitle:@"Open Folder of Meshes"];
    [panel setPrompt:@"Open Folder"];
    [panel setCanChooseFiles:NO];
    [panel setCanChooseDirectories:YES];
    [panel setAllowsMultipleSelection:NO];

    if ([panel runModal] == NSModalResponseOK) {
      NSURL* url = [[panel URLs] firstObject];
      if (url && [url isFileURL]) {
        const char* utf8 = [[url path] UTF8String];
        if (utf8) {
          folder = utf8;
        }
      }
    }
  }
  return folder;
}
