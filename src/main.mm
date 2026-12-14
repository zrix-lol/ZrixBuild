#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include <string>
#include "anticheat.h"
#include "overlay.h"
#include "breadcrumb.h"

// online: any detection = account ban, use an alt
// Runs when the dylib is loaded (injected into the app). UnityFramework is a dependency of the main executable,
// so it is already mapped; the overlay waits a few seconds so UIKit and Unity have a window up first.
__attribute__((constructor)) static void MlbbEspLoad() {
    Breadcrumb("1 constructor ran, pid %d", getpid());
    AcInit();                       // stealth first: file hooks, dyld name, telemetry overrides
    Breadcrumb("1b %s", AcStatus().c_str());
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(6 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        Breadcrumb("2 6s timer fired");
        NSString* ver = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleVersion"];
        OverlayStart(ver ? std::string(ver.UTF8String) : std::string());
        Breadcrumb("5 OverlayStart returned");
    });
}
