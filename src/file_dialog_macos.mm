#include "global.hpp"
#import <AppKit/AppKit.h>

namespace frontage {
std::filesystem::path choose_replay_file(bool save) {
    @autoreleasepool {
        NSSavePanel* panel;
        if (save) {
            panel = [NSSavePanel savePanel];
            panel.nameFieldStringValue = @"frontage-replay.jsonl";
        } else {
            panel = [NSOpenPanel openPanel];
        }
        if ([panel runModal] == NSModalResponseOK) {
            if (const char* path = panel.URL.fileSystemRepresentation) return path;
        }
        return {};
    }
}
}
