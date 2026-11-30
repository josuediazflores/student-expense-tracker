// Author: Huy Tran
#include "AccessibilityPrefs.h"

#import <AppKit/AppKit.h>

namespace AccessibilityPrefs {

bool reduceMotion() {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}

bool reduceTransparency() {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency;
}

}  // namespace AccessibilityPrefs
