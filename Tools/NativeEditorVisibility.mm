#import <AppKit/AppKit.h>
#import <CoreGraphics/CGSession.h>
#include "NativeEditorVisibility.h"

bool nativeEditorForegroundVisible(juce::AudioProcessorEditor& editor,juce::String* diagnostic) {
    @autoreleasepool {
        auto session = CGSessionCopyCurrentDictionary();
        if (!session) { if (diagnostic) *diagnostic = "graphical session unavailable"; return false; }
        auto value = CFDictionaryGetValue(session,CFSTR("CGSSessionScreenIsLocked"));
        const bool locked = value && CFGetTypeID(value) == CFBooleanGetTypeID() && CFBooleanGetValue(static_cast<CFBooleanRef>(value));
        CFRelease(session);
        if (locked || !editor.getPeer()) { if (diagnostic) *diagnostic = locked ? "desktop locked" : "native peer unavailable"; return false; }
        auto* view = static_cast<NSView*>(editor.getPeer()->getNativeHandle());
        auto* window = view.window;
        if (diagnostic) *diagnostic = "app_active="+juce::String([NSApp isActive] ? 1 : 0)
            +", key_window="+juce::String([window isKeyWindow] ? 1 : 0)+", visible="+juce::String([window isVisible] ? 1 : 0)
            +", unoccluded="+juce::String((window.occlusionState & NSWindowOcclusionStateVisible) != 0 ? 1 : 0);
        return [NSApp isActive] && [window isKeyWindow] && [window isVisible]
            && (window.occlusionState & NSWindowOcclusionStateVisible) != 0;
    }
}
void activateNativeEditor(juce::AudioProcessorEditor& editor) {
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    if (@available(macOS 14.0,*)) [NSApp activate];
    else [NSApp activateIgnoringOtherApps:YES];
    auto* view = static_cast<NSView*>(editor.getPeer()->getNativeHandle());
    [view.window makeKeyAndOrderFront:nil]; [view.window makeFirstResponder:view];
}
