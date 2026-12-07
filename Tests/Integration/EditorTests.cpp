#include "Plugin/PluginProcessor.h"
#include "UI/PluginEditor.h"
#include "TestPlayHead.h"
#include <iostream>
#include <numbers>
#include <stdexcept>
#if JUCE_MAC
#include "NativeAccessibility.h"
#endif

namespace {
void check(bool b,const char* text) { if (!b) throw std::runtime_error(text); }
template<class T> T* find(juce::Component& root,const juce::String& title) {
    if (auto* c = dynamic_cast<T*>(&root); c && c->getTitle() == title) return c;
    for (auto* child : root.getChildren()) if (auto* result = find<T>(*child,title)) return result;
    return nullptr;
}
juce::Button* button(juce::Component& root,const juce::String& text) {
    if (auto* b = dynamic_cast<juce::Button*>(&root); b && b->getButtonText() == text) return b;
    for (auto* child : root.getChildren()) if (auto* result = button(*child,text)) return result;
    return nullptr;
}
bool labelContains(juce::Component& root,const juce::String& text) {
    if (auto* label = dynamic_cast<juce::Label*>(&root); label && label->getText().contains(text)) return true;
    for (auto* child : root.getChildren()) if (labelContains(*child,text)) return true;
    return false;
}
void hostTimingTests(voice_midi::PluginProcessor& processor) {
    processor.changeSession([](auto& s) { s.capture.hostSync = true; s.capture.tempo = {120}; return true; },false,false);
    for (int i = 0; i < 1000 && !processor.composition()->session.capture.hostSync; ++i) {
        processor.updateApplication(); juce::Thread::sleep(1);
    }
    check(processor.composition()->session.capture.hostSync,"host display fixture published");
    TestPlayHead playhead; processor.setPlayHead(&playhead);
    juce::AudioBuffer<float> audio(2,128); juce::MidiBuffer midi;
    const auto verify = [&](const char* text) {
        audio.clear(); processor.processBlock(audio,midi);
        voice_midi::PluginEditor editor(processor);
        check(labelContains(editor,text),"host timing label shows actual values and availability");
        check(std::abs(find<juce::Slider>(editor,"Manual tempo")->getValue()-120) < 1e-9,"host display preserves manual fallback tempo");
    };
    playhead.set(137.25,3,4); verify("Host: 137.25 BPM, 3/4 | next bar ready");
    playhead.set(137.25,3,4,false); verify("Host: 137.25 BPM, 3/4 | start DAW / check timing");
    playhead.set(300,7,8); verify("Host: 300.00 BPM, 7/8 | timing unavailable: choose Manual");
    playhead.position = juce::nullopt; verify("Host: -- BPM, -- meter | timing unavailable: choose Manual");
    processor.setPlayHead(nullptr);
    processor.changeSession([](auto& s) { s.capture.hostSync = false; return true; },false,false);
    for (int i = 0; i < 1000 && processor.composition()->session.capture.hostSync; ++i) {
        processor.updateApplication(); juce::Thread::sleep(1);
    }
    check(!processor.composition()->session.capture.hostSync,"manual mode restored after display fixture");
}
void rasterTileTests() {
    using namespace voice_midi;
    auto prepared = std::make_shared<PreparedComposition>();
    prepared->session = sessionFromClip({88,1,{120},{4},{{1,{0},{4},60,100,0,1}}});
    prepared->session.view.mode = NoteView::Source; prepared->session.view.lowPitch = 48; prepared->session.view.highPitch = 84;
    // Dense editable overlap is legal before collision repair. Keep a long
    // background note so seam samples are away from all musical boundaries.
    for (std::uint64_t id = 2; id <= 1024; ++id) {
        const auto start = static_cast<double>(id)*.003;
        prepared->session.edits.push_back({{id,{start},{start+.01},60,100,0,1},1,false});
    }
    check(validateSession(prepared->session),"dense tile fixture remains a valid editable session");
    prepared->rendered = render(prepared->session);
    PianoRoll roll; roll.setSize(2300,392); roll.setSnapshot(prepared);
    juce::Image image{juce::Image::RGB,2875,490,true,juce::SoftwareImageType{}};
    { juce::Graphics g(image); g.addTransform(juce::AffineTransform::scale(1.25f)); roll.paint(g); }
    const auto solid = [](juce::Colour pixel) {
        // Layered fractional rectangles can round by one colour code; a tile
        // seam is a much darker stripe (the original failure differed by >20).
        const juce::Colour target{0xff56b7d4};
        return pixel.getAlpha() == 255 && std::abs(pixel.getRed()-target.getRed()) <= 1
            && std::abs(pixel.getGreen()-target.getGreen()) <= 1 && std::abs(pixel.getBlue()-target.getBlue()) <= 1;
    };
    for (int x : {1022,1023,1024,1025,2047,2048,2049}) {
        if (!solid(image.getPixelAt(x,334)))
            throw std::runtime_error("fractional-scale tile pixel "+std::to_string(x)+": "+image.getPixelAt(x,334).toString().toStdString());
    }
    juce::Image clipped{juce::Image::RGB,2300,392,true,juce::SoftwareImageType{}};
    { juce::Graphics g(clipped); g.reduceClipRegion({750,250,1100,40}); roll.paint(g); }
    for (int x : {750,1023,1024,1773,1774,1849})
        check(solid(clipped.getPixelAt(x,266)),"partial viewport clipping preserves tile coordinates");
    check(clipped.getPixelAt(749,266) == juce::Colours::black,"rasterisation respects the original clip");
}
void pianoSelectionTests(juce::Component& parent) {
    using namespace voice_midi;
    auto source = sessionFromClip({77,1,{120},{4},{{1,{.5},{1},60,100,0,1},{2,{1.5},{2},64,100,0,1},{3,{2.5},{3},67,100,0,1}}});
    source.view.mode = NoteView::Source; source.view.lowPitch = 48; source.view.highPitch = 84; source.music.strength = 0;
    Session session = source; SessionHistory history; std::uint64_t revision = 1;
    PianoRoll roll; parent.addAndMakeVisible(roll); roll.setBounds(0,0,844,392);
    const auto publish = [&] {
        session.revision = ++revision;
        auto prepared = std::make_shared<PreparedComposition>(); prepared->session = session; prepared->rendered = render(session);
        check(prepared->rendered.valid,"selection fixture remains valid"); roll.setSnapshot(std::move(prepared));
    };
    const auto apply = [&](const auto& operation) {
        auto next = session;
        if (operation(next)) { history.commit(session); session = std::move(next); publish(); }
    };
    roll.select = [&](const auto& ids,auto primary) { session.view.selectedId = primary; session.view.selectedIds = ids; publish(); };
    roll.move = [&](const auto& ids,double beats,int pitch) { apply([&](Session& s) { return moveNotes(s,ids,beats,pitch); }); };
    roll.resize = [&](const auto& ids,double beats) { apply([&](Session& s) { return resizeNotes(s,ids,beats); }); };
    roll.remove = [&](const auto& ids) { apply([&](Session& s) { return deleteNotes(s,ids); }); };
    const auto event = [&](juce::Point<float> point,juce::Point<float> down,int modifiers,bool dragged = false) {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),point,juce::ModifierKeys{modifiers},1,0,0,0,0,&roll,&roll,now,down,now,1,dragged);
    };
    const auto click = [&](juce::Point<float> point,int modifiers = 0) {
        roll.mouseDown(event(point,point,modifiers|juce::ModifierKeys::leftButtonModifier)); roll.mouseUp(event(point,point,modifiers));
    };
    const auto drag = [&](juce::Point<float> from,juce::Point<float> to,int modifiers = 0) {
        roll.mouseDown(event(from,from,modifiers|juce::ModifierKeys::leftButtonModifier));
        roll.mouseDrag(event(to,from,modifiers|juce::ModifierKeys::leftButtonModifier,true)); roll.mouseUp(event(to,from,modifiers,true));
    };
    const auto reset = [&] { session = source; history.clear(); publish(); };
    publish();
    // Known synthetic geometry: four quarter notes across 800 px, 10 px per
    // semitone. Exercise actual MouseEvents and observe source/domain effects.
    click({194,266}); click({394,226},juce::ModifierKeys::shiftModifier);
    check(roll.keyPressed(juce::KeyPress(juce::KeyPress::upKey)),"group arrow handled");
    check(session.edits[0].note.pitch == 61 && session.edits[1].note.pitch == 65 && session.edits[2].note.pitch == 67,"modifier selection edits only selected notes");
    check(history.undo(session) && !history.canUndo(),"group keyboard command undoes once"); publish();
    click({194,266},juce::ModifierKeys::commandModifier); roll.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    check(session.edits[0].note.pitch == 60 && session.edits[1].note.pitch == 65,"modifier click removes a note from group");

    reset(); roll.mouseDown(event({130,180},{130,180},juce::ModifierKeys::leftButtonModifier));
    roll.mouseDrag(event({650,280},{130,180},juce::ModifierKeys::leftButtonModifier,true));
    roll.mouseDrag(event({450,280},{130,180},juce::ModifierKeys::leftButtonModifier,true)); roll.mouseUp(event({450,280},{130,180},0,true));
    roll.keyPressed(juce::KeyPress(juce::KeyPress::rightKey));
    check(std::abs(session.edits[0].note.start.value-.75) < 1e-9 && std::abs(session.edits[1].note.start.value-1.75) < 1e-9
        && std::abs(session.edits[2].note.start.value-2.5) < 1e-9,"shrinking lasso excludes notes outside final rectangle");

    reset(); drag({130,210},{450,280}); drag({194,266},{274,246});
    check(std::abs(session.edits[0].note.start.value-.9) < 1e-9 && session.edits[0].note.pitch == 62
        && std::abs(session.edits[1].note.start.value-1.9) < 1e-9 && session.edits[1].note.pitch == 66,"lasso group drag applies uniform source deltas");
    check(history.undo(session) && !history.canUndo(),"whole group drag is one undo"); publish();
    drag({242,266},{282,266});
    check(std::abs(session.edits[0].note.end.value-1.2) < 1e-9 && std::abs(session.edits[1].note.end.value-2.2) < 1e-9
        && std::abs(session.edits[2].note.end.value-3) < 1e-9,"group edge drag resizes selected durations");
    check(history.undo(session) && !history.canUndo(),"group resize is one undo"); publish();
    roll.keyPressed(juce::KeyPress('A',juce::ModifierKeys::commandModifier,0));
    roll.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
    check(session.edits.empty() && session.raw->notes.size() == 3,"select-all group deletion preserves raw transcription");
    check(history.undo(session) && session.edits.size() == 3,"group delete undo restores all notes"); publish();

    reset(); click({594,196}); drag({130,210},{450,280},juce::ModifierKeys::shiftModifier);
    roll.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    check(session.edits[0].note.pitch == 61 && session.edits[1].note.pitch == 65 && session.edits[2].note.pitch == 68,"additive lasso keeps previous selection outside rectangle");
    const auto savedGroup = decodeSession(encodeSession(session)); check(savedGroup.has_value(),"selected group persists");
    {
        PianoRoll reopened; parent.addAndMakeVisible(reopened); reopened.setBounds(0,0,844,392);
        auto prepared = std::make_shared<PreparedComposition>(); prepared->session = *savedGroup; prepared->rendered = render(*savedGroup); reopened.setSnapshot(prepared);
        auto restored = *savedGroup;
        reopened.remove = [&](const auto& ids) { check(deleteNotes(restored,ids),"reopened group delete"); };
        reopened.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        check(restored.edits.empty() && restored.raw->notes.size() == 3,"reopened roll restores all selected notes, not just primary");
    }

    reset(); click({194,266}); roll.mouseDown(event({130,180},{130,180},juce::ModifierKeys::leftButtonModifier));
    roll.mouseDrag(event({650,280},{130,180},juce::ModifierKeys::leftButtonModifier,true));
    check(roll.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),"Escape cancels lasso"); roll.mouseUp(event({650,280},{130,180},0,true));
    roll.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
    check(session.edits[0].note.pitch == 61 && session.edits[1].note.pitch == 64,"cancelled lasso restores previous selection");

    reset(); click({194,266}); roll.mouseDown(event({194,266},{194,266},juce::ModifierKeys::leftButtonModifier));
    roll.mouseDrag(event({274,266},{194,266},juce::ModifierKeys::leftButtonModifier,true));
    auto replacement = *source.raw; replacement.takeId = 88; session = sessionFromClip(std::move(replacement));
    session.view = source.view; publish(); roll.mouseUp(event({274,266},{194,266},0,true));
    check(std::abs(session.edits[0].note.start.value-.5) < 1e-9,"new take cancels old drag even when note IDs are reused");

    reset(); click({194,266}); roll.mouseDown(event({194,266},{194,266},juce::ModifierKeys::leftButtonModifier));
    roll.mouseDrag(event({274,266},{194,266},juce::ModifierKeys::leftButtonModifier,true));
    session.music.playbackRate = .5; publish(); roll.mouseUp(event({274,266},{194,266},0,true));
    check(std::abs(session.edits[0].note.start.value-.5) < 1e-9 && !history.canUndo(),"concurrent speed change cancels drag in old coordinates");

    reset(); session.view.mode = NoteView::Processed; session.music.key = Key{0,ScaleMode::Major}; session.music.creative = CreativeMode::Triad; publish();
    drag({194,226},{274,226});
    check(std::abs(session.edits[0].note.start.value-.5) < 1e-9 && !history.canUndo(),"generated harmony cannot be dragged as a source note");
    check(session.raw->notes[0].pitch == 60 && std::abs(session.raw->notes[0].start.value-.5) < 1e-9,"all selection gestures leave raw source unchanged");

    // A short note is rendered at the minimum three pixels: uncertainty must
    // remain visually distinct even though a text icon cannot fit inside it.
    auto narrow = *source.raw; narrow.notes[0].end = {.5001}; narrow.notes[0].confidence = .5;
    session = sessionFromClip(narrow); session.view = source.view; publish();
    roll.mouseMove(event({145,266},{145,266},0));
    check(roll.getTooltip().contains("Uncertain note") && roll.getTooltip().contains("MIDI 60"),"narrow uncertain note exposes readable hover details");
    const auto uncertain = roll.createComponentSnapshot(roll.getLocalBounds());
    narrow.notes[0].confidence = 1; session = sessionFromClip(narrow); session.view = source.view; publish();
    const auto confident = roll.createComponentSnapshot(roll.getLocalBounds());
    int changed = 0;
    for (int y = 260; y < 274; ++y) for (int x = 143; x < 149; ++x) if (uncertain.getPixelAt(x,y) != confident.getPixelAt(x,y)) ++changed;
    check(changed > 0,"narrow uncertainty changes the rendered pattern without relying on text width");

    reset(); session.capture.meter = {3,4}; publish();
    roll.mouseMove(event({744,10},{744,10},0));
    check(roll.getTooltip().contains("Bar 1") && roll.getTooltip().contains("4.500"),"timeline uses frozen 4/4 source meter, not next-take 3/4");
    session.music.playbackRate = .5; session.view.mode = NoteView::Processed; publish();
    roll.mouseMove(event({444,10},{444,10},0));
    check(roll.getTooltip().contains("Bar 2") && roll.getTooltip().contains("grid 0.5000"),"processed timeline displays scaled grid and output bars");
    reset(); session.music.grid = Grid::Quarter; publish(); const auto straight = roll.createComponentSnapshot(roll.getLocalBounds());
    session.music.grid = Grid::EighthTriplet; publish(); const auto triplet = roll.createComponentSnapshot(roll.getLocalBounds());
    int gridChanged = 0;
    for (int y = 354; y < 358; ++y) for (int x = 110; x < 114; ++x) if (straight.getPixelAt(x,y) != triplet.getPixelAt(x,y)) ++gridChanged;
    check(gridChanged > 0,"selected triplet subdivision is drawn at its musical time");
}
class TestWindow final : public juce::DocumentWindow {
public:
    TestWindow() : DocumentWindow("VoiceMidi native editor checks",juce::Colours::black,0) { setUsingNativeTitleBar(true); }
    void closeButtonPressed() override {}
};
class EditorTests final : public juce::JUCEApplication,private juce::Timer {
public:
    const juce::String getApplicationName() override { return "VoiceMidi Editor Tests"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    void initialise(const juce::String&) override {
        try {
            processor_ = std::make_unique<voice_midi::PluginProcessor>(); processor_->prepareToPlay(48000,128);
            hostTimingTests(*processor_);
            rasterTileTests();
            uncertaintyAccessibilityTests();
            openEditor();
            auto* live = button(*editor_,"Live MIDI");
            check(live && live->getAccessibilityHandler(),"Live MIDI exposes an accessible control");
            live->setToggleState(true,juce::dontSendNotification); live->onClick();
            check(processor_->liveMidiEnabled(),"Live MIDI control enables streaming");
            closeEditor(); openEditor();
            check(button(*editor_,"Live MIDI")->getToggleState(),"editor reopen preserves processor-owned live mode");
            editor_->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
            check(!processor_->liveMidiEnabled(),"Escape stops live MIDI");
            for (float scale : {1.f,1.25f,1.5f,2.f}) {
                editor_->setScaleFactor(scale); editor_->setSize(800,620);
                for (const auto* text : {"Record","Stop","Audition","Undo","Reset","Save MIDI..."}) {
                    auto* c = button(*editor_,text);
                    check(c && (!c->isEnabled() || c->getWantsKeyboardFocus()) && c->getTitle().isNotEmpty()
                        && c->getExplicitFocusOrder() > 0 && c->getAccessibilityHandler(),"Primary action exposes named keyboard/accessibility control");
                    check(editor_->getLocalBounds().contains(c->getBounds()),"Primary action stays in minimum scaled editor bounds");
                }
            }
            editor_->setScaleFactor(1); editor_->setSize(1000,680);
            pianoSelectionTests(*editor_);
            combo("Capture length",1); slider("Manual tempo",240);
            deadline_ = juce::Time::getMillisecondCounterHiRes()+15000; startTimer(10);
        } catch (const std::exception& e) { fail(e.what()); }
    }
    void shutdown() override { stopTimer(); closeEditor(); if (processor_) processor_->releaseResources(); processor_.reset(); }
private:
    void uncertaintyAccessibilityTests() {
        using namespace voice_midi;
        auto seed = sessionFromClip({331,1,{120},{4},{{1,{.5},{1.5},60,100,0,.6}}}); seed.view.selectedId = 1;
        const auto restore = [&](const Session& session,bool withSource) {
            const auto bytes = encodeSession(session); processor_->setStateInformation(bytes.data(),static_cast<int>(bytes.size()));
            for (int i = 0; i < 1000; ++i) {
                audio_.clear(); processor_->processBlock(audio_,midi_); processor_->updateApplication();
                const auto current = processor_->composition();
                if (processor_->readyForCapture() && (withSource ? current->session.raw && current->session.raw->takeId == 331 : !current->session.raw)) return;
                juce::Thread::sleep(1);
            }
            throw std::runtime_error("uncertainty accessibility fixture restore timed out");
        };
        restore(seed,true); openEditor();
        auto* selector = find<juce::ComboBox>(*editor_,"Selected source note");
        check(selector && selector->getText().contains("Uncertain") && selector->getText().contains("0.60"),"keyboard selector exposes uncertainty without hovering");
#if JUCE_MAC
        checkNativeUncertaintyValue(*editor_,*selector);
#endif
        uncertaintyValueChecked_ = true; closeEditor(); restore(Session{},false);
    }
    void closeEditor() { window_.reset(); editor_.reset(); }
    void openEditor() {
        closeEditor();
        editor_ = std::make_unique<voice_midi::PluginEditor>(*processor_);
        window_ = std::make_unique<TestWindow>(); window_->setContentNonOwned(editor_.get(),false);
        window_->centreWithSize(1000,680); window_->setVisible(true);
        juce::Process::makeForegroundProcess(); window_->toFront(true);
    }
    void fail(const char* text) { std::cerr << text << '\n'; setApplicationReturnValue(1); stopTimer(); quit(); }
    void combo(const char* title,int value) { auto* c = find<juce::ComboBox>(*editor_,title); check(c != nullptr,"Missing editor combo"); c->setSelectedId(value,juce::sendNotificationSync); }
    void slider(const char* title,double value) { auto* c = find<juce::Slider>(*editor_,title); check(c != nullptr,"Missing editor slider"); c->setValue(value,juce::sendNotificationSync); }
    void click(const char* text) { auto* c = button(*editor_,text); check(c && c->isEnabled(),"Missing or disabled editor action"); c->triggerClick(); }
    void feed() {
        for (int block = 0; block < 16; ++block) {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 128; ++i)
                audio_.setSample(c,i,static_cast<float>(.3*std::sin(2*std::numbers::pi*440*static_cast<double>(sample_+i)/48000)));
            processor_->processBlock(audio_,midi_); sample_ += 128;
            outputHeard_ = outputHeard_ || audio_.getMagnitude(0,128) > 1e-5f;
        }
    }
    void timerCallback() override {
        try {
            check(juce::Time::getMillisecondCounterHiRes() < deadline_,"Editor workflow deadline");
            feed(); const auto current = processor_->composition();
            switch (stage_) {
                case 0:
                    if (current->session.capture.bars != 1 || std::abs(current->session.capture.tempo.bpm-240) > 1e-9) return;
#if JUCE_MAC
                    {
                        const auto readiness = prepareNativeAccessibilityWindow(*editor_);
                        if (readiness == NativeFocusReadiness::PendingActivation) return;
                        nativeFocusChecked_ = readiness == NativeFocusReadiness::Ready;
                        nativeDesktopLocked_ = readiness == NativeFocusReadiness::DesktopLocked;
                        checkNativeAccessibilityBridge(*editor_,false,nativeFocusChecked_);
                    }
#endif
                    click("Record"); ++stage_; return;
                case 1:
                    if (processor_->capture().status().capturedFrames > 0) { closeEditor(); ++stage_; } return;
                case 2:
                    if (!current->session.raw || processor_->analyzing() || !processor_->readyForCapture()) return;
                    check(current->session.raw->notes.size() == 1 && current->session.raw->notes[0].pitch == 69,"Capture completes with editor closed");
                    openEditor();
                    combo("Manual key selection",2); combo("Playback speed",1); combo("Creative mode",4); combo("Chord inversion before drop-2",2);
                    combo("Selected source note",1); ++stage_; return;
                case 3:
                    if (current->session.music.creative != voice_midi::CreativeMode::Triad || std::abs(current->session.music.playbackRate-.5) > 1e-9
                        || current->session.music.inversion != 1 || current->session.view.selectedId == 0) return;
                    check(std::abs(current->rendered.clip.length.value-8) < 1e-9 && current->rendered.clip.notes.size() == 3,"Creative UI and half-speed output agree");
                    slider("Source MIDI pitch",70); ++stage_; return;
                case 4:
                    if (current->session.edits[0].note.pitch != 70) return;
                    check(editor_->keyPressed(juce::KeyPress('Z',juce::ModifierKeys::commandModifier,0)),"Command Z consumed"); ++stage_; return;
                case 5:
                    if (current->session.edits[0].note.pitch != 69) return;
                    check(editor_->keyPressed(juce::KeyPress('Z',juce::ModifierKeys::commandModifier|juce::ModifierKeys::shiftModifier,0)),"Redo shortcut consumed"); ++stage_; return;
                case 6:
                    if (current->session.edits[0].note.pitch != 70) return;
                    click("Scale fit"); ++stage_; return;
                case 7:
                    if (!current->session.music.scaleFit) return;
                    check(current->rendered.clip.notes.size() == 3 && current->session.raw->notes[0].pitch == 69,"Fit and triad preserve raw source");
                    click("Loop"); ++stage_; return;
                case 8:
                    if (!current->session.loop) return;
                    click("Audition"); outputHeard_ = false; ++stage_; return;
                case 9:
                    if (!outputHeard_) return;
#if JUCE_MAC
                    if (!button(*editor_,"Stop audition")) return;
                    checkNativeAccessibilityBridge(*editor_,true,false); nativeBridgeChecked_ = true;
#endif
                    check(processor_->previewPlaying(),"Editor audition uses processor preview");
                    check(editor_->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),"Escape stops audition");
                    processor_->getStateInformation(state_); closeEditor();
                    processor_->setStateInformation(state_.getData(),static_cast<int>(state_.getSize()));
                    savedRevision_ = current->session.revision; ++stage_; return;
                case 10:
                    if (current->session.revision == savedRevision_ || processor_->audioAvailable() || !processor_->readyForCapture()) return;
                    check(current->session.edits[0].note.pitch == 70 && current->session.music.playbackRate == .5
                        && current->session.music.creative == voice_midi::CreativeMode::Triad,"Editor-independent state recall");
                    openEditor();
                    check(!button(*editor_,"Reanalyze voice")->isEnabled(),"Restored audio unavailable in UI");
                    ++stage_; return;
                case 11:
                    if (!processor_->midiArtifact()) return;
                    check(!processor_->previewPlaying(),"Recall leaves no stuck preview");
                    restoredTake_ = current->session.raw->takeId;
                    { voice_midi::CaptureConfig config; config.bars = 1; config.tempo = {240}; check(processor_->armCapture(config),"Retake after restored session"); }
                    ++stage_; return;
                case 12:
                    if (!labelContains(*editor_,"Recording ")) return;
                    processor_->capture().stop(); ++stage_; return;
                case 13:
                    if (processor_->capture().status().state != voice_midi::CaptureState::Pending) return;
                    check(current->session.raw->takeId == restoredTake_,"Partial retake preserves restored composition");
                    processor_->discardPending(); ++stage_; return;
                case 14:
                    if (!processor_->readyForCapture()) return;
                    std::cout << "{\"cocoa_tree_and_dynamic_actions\":" << (nativeBridgeChecked_ ? "true" : "false") << ",\"native_keyboard_focus\":" << (nativeFocusChecked_ ? "true" : "false")
                        << ",\"keyboard_uncertainty_value\":" << (uncertaintyValueChecked_ ? "true" : "false")
                        << ",\"native_focus_status\":\"" << (nativeDesktopLocked_ ? "desktop_locked" : nativeFocusChecked_ ? "passed" : "not_run") << "\""
                        << ",\"restored_retake_progress\":true,\"musical_timeline_grid\":true,\"narrow_uncertainty_pattern_and_tooltip\":true,\"piano_group_selection_and_undo\":true,\"primary_focus_and_scale_geometry\":true,\"synthetic_capture_editor_closed\":true,\"creative_ui\":true,\"half_speed\":true,\"undo_redo_shortcuts\":true,\"audition_pcm\":true,\"recall_without_audio\":true}\n";
                    stopTimer(); quit(); return;
            }
        } catch (const std::exception& e) { fail(e.what()); }
    }
    std::unique_ptr<voice_midi::PluginProcessor> processor_;
    std::unique_ptr<TestWindow> window_;
    std::unique_ptr<voice_midi::PluginEditor> editor_;
    juce::AudioBuffer<float> audio_{2,128}; juce::MidiBuffer midi_; juce::MemoryBlock state_;
    std::int64_t sample_{}; std::uint64_t savedRevision_{}, restoredTake_{}; int stage_{}; double deadline_{}; bool outputHeard_{};
    bool nativeBridgeChecked_{},nativeFocusChecked_{},nativeDesktopLocked_{},uncertaintyValueChecked_{};
};
}
START_JUCE_APPLICATION(EditorTests)
