#import <AppKit/AppKit.h>
#import <CoreGraphics/CGSession.h>
#include "NativeAccessibility.h"
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace {
void require(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
juce::Button* findButton(juce::Component& root,const juce::String& title) {
    if (auto* button = dynamic_cast<juce::Button*>(&root); button
        && (button->getTitle() == title || (title == "Audition" && button->getButtonText() == "Stop audition")
            || (title == "Stop" && button->getButtonText() == "Cancel analysis"))) return button;
    for (auto* child : root.getChildren()) if (auto* button = findButton(*child,title)) return button;
    return nullptr;
}
void collect(id node,std::vector<id>& result) {
    if (node == nil || std::find(result.begin(),result.end(),node) != result.end()) return;
    require(result.size() < 512,"native accessibility tree unexpectedly large/cyclic");
    result.push_back(node);
    if ([node respondsToSelector:@selector(accessibilityChildren)])
        for (id child in [node accessibilityChildren]) collect(child,result);
}
}

// Query only this test's own NSView through Cocoa accessibility. No AX permission
// prompt, other application, VoiceOver setting, keyboard injection or mic access.
NativeFocusReadiness prepareNativeAccessibilityWindow(juce::AudioProcessorEditor& editor) {
    // Optional field observed on this macOS reference host. If absent, try real
    // activation; never infer a lock or inspect/print identity/session details.
    if (auto session = CGSessionCopyCurrentDictionary()) {
        auto value = CFDictionaryGetValue(session,CFSTR("CGSSessionScreenIsLocked"));
        const bool locked = value && CFGetTypeID(value) == CFBooleanGetTypeID() && CFBooleanGetValue(static_cast<CFBooleanRef>(value));
        CFRelease(session);
        if (locked) return NativeFocusReadiness::DesktopLocked;
    }
    auto* view = static_cast<NSView*>(editor.getPeer()->getNativeHandle());
    if ([NSApp isActive] && [view.window isKeyWindow]) return NativeFocusReadiness::Ready;
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    if (@available(macOS 14.0,*)) [NSApp activate];
    else [NSApp activateIgnoringOtherApps:YES];
    [view.window makeKeyAndOrderFront:nil]; [view.window makeFirstResponder:view];
    // AppKit activation is asynchronous. Let the normal message loop retry.
    return [NSApp isActive] && [view.window isKeyWindow] ? NativeFocusReadiness::Ready : NativeFocusReadiness::PendingActivation;
}
void checkNativeAccessibilityBridge(juce::AudioProcessorEditor& editor,bool dynamicActions,bool checkKeyboardFocus) {
    @autoreleasepool {
        require(editor.getPeer() != nullptr,"native accessibility needs a real editor peer");
        auto* view = static_cast<NSView*>(editor.getPeer()->getNativeHandle());
        require([view isKindOfClass:[NSView class]],"editor peer exposes its native NSView");
        std::vector<id> elements; collect(view,elements);
        for (const auto* title : {"Record","Stop","Audition","Undo","Redo","Reset","Save MIDI file"}) {
            auto* button = findButton(editor,title);
            require(button && button->getAccessibilityHandler(),"primary control has an accessibility handler");
            // Pinned JUCE exposes this native handle for integration. Ensure the
            // object is actually reachable through NSView's advertised tree.
            id element = static_cast<id>(button->getAccessibilityHandler()->getNativeImplementation());
            require(std::find(elements.begin(),elements.end(),element) != elements.end(),"primary control absent from Cocoa accessibility tree");
            require([[element accessibilityRole] isEqualToString:NSAccessibilityButtonRole],"primary action has native button role");
            const auto name = dynamicActions && (juce::String{title} == "Stop" || juce::String{title} == "Audition")
                ? button->getButtonText() : button->getTitle();
            NSString* expectedName = [NSString stringWithUTF8String:name.toRawUTF8()];
            if (expectedName == nil) throw std::runtime_error("native action title is not valid UTF-8");
            require([[element accessibilityTitle] isEqualToString:expectedName],"native action name must match the visible state");
            require(([element isAccessibilityEnabled] == YES) == button->isEnabled(),"native enabled state matches the control");
            const NSRect frame = [element accessibilityFrame];
            require(frame.size.width > 0 && frame.size.height > 0,"primary control has a native accessibility frame");
        }
        if (checkKeyboardFocus) {
            auto* record = findButton(editor,"Record"); auto* reset = findButton(editor,"Reset");
            require(record && reset && record->isEnabled() && reset->isEnabled(),"initial focus fixture ready");
            record->grabKeyboardFocus();
            id recordElement = static_cast<id>(record->getAccessibilityHandler()->getNativeImplementation());
            if ([view accessibilityFocusedUIElement] != recordElement) {
                const auto* focused = juce::Component::getCurrentlyFocusedComponent();
                throw std::runtime_error("keyboard focus bridge: key_window="+std::to_string([view.window isKeyWindow] == YES)
                    +", component="+(focused ? focused->getTitle().toStdString() : "none")
                    +", handler_focus="+std::to_string(record->getAccessibilityHandler()->hasFocus(false)));
            }
            record->moveKeyboardFocusToSibling(true);
            require(juce::Component::getCurrentlyFocusedComponent() == reset,"focus traversal skips disabled primary actions");
            id resetElement = static_cast<id>(reset->getAccessibilityHandler()->getNativeImplementation());
            require([view accessibilityFocusedUIElement] == resetElement,"traversal reaches native focused element");
            [recordElement setAccessibilityFocused:YES];
            require(juce::Component::getCurrentlyFocusedComponent() == record,"native accessibility focus returns to the component");
        }
    }
}
void checkNativeUncertaintyValue(juce::AudioProcessorEditor& editor,juce::Component& selector) {
    @autoreleasepool {
        auto* view = static_cast<NSView*>(editor.getPeer()->getNativeHandle());
        std::vector<id> elements; collect(view,elements);
        id element = static_cast<id>(selector.getAccessibilityHandler()->getNativeImplementation());
        require(std::find(elements.begin(),elements.end(),element) != elements.end(),"uncertain-note selector reachable in Cocoa tree");
        id value = [element accessibilityValue];
        require([value isKindOfClass:[NSString class]],"note selector exposes native text value");
        require([value containsString:@"Uncertain"] && [value containsString:@"0.60"],"native selector value exposes diagnostic uncertainty score");
    }
}
