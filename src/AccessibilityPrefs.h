// Author: Huy Tran
#pragma once

// The system's Reduce Motion and Reduce Transparency settings. Qt has no API for these,
// so macOS reads them from AppKit; other platforms report false.
namespace AccessibilityPrefs {
bool reduceMotion();
bool reduceTransparency();
}  // namespace AccessibilityPrefs
