// Diagnostic breadcrumbs: appends one line per stage to <Documents>/mlbbesp.log so a crash can be located
// (did the constructor run? did the 6 s timer fire? did build validation pass?). Open with Filza.
#pragma once
#import <Foundation/Foundation.h>
#include <cstdio>
#include <cstdarg>

inline void Breadcrumb(const char* fmt, ...) {
    @autoreleasepool {
        NSArray* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
        NSString* dir = dirs.count ? dirs[0] : NSTemporaryDirectory();
        NSString* path = [dir stringByAppendingPathComponent:@"mlbbesp.log"];
        char msg[512];
        va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
        FILE* f = fopen(path.fileSystemRepresentation, "a");
        if (!f) return;
        fprintf(f, "%.3f %s\n", [NSDate date].timeIntervalSince1970, msg);
        fclose(f);
    }
}
