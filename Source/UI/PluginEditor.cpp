#include "PluginEditor.h"
#include <cmath>
namespace voice_midi {
namespace {
const char* issueText(CaptureIssue issue) {
    switch (issue) {
        case CaptureIssue::UnsupportedRate: return "Select 44.1, 48, 88.2 or 96 kHz.";
        case CaptureIssue::UnsupportedTiming: return "Host timing unavailable: use Manual or start host playback.";
        case CaptureIssue::Busy: return "Busy: resolve the pending take.";
        case CaptureIssue::Stopped: return "Stopped early: Keep and analyze, or Discard.";
        case CaptureIssue::TransportChanged: return "Host timing changed: Keep and analyze, or Discard.";
        case CaptureIssue::DeviceReset: return "Device reset: Keep and analyze, or Discard.";
        case CaptureIssue::Backpressure: return "Command queue full: recording stopped safely.";
        case CaptureIssue::NoInput: return "Selected input unavailable: use L for mono.";
        case CaptureIssue::CallbacksSuspended: return "Host callbacks stopped: enable track processing.";
        case CaptureIssue::None: return "";
    }
    return "";
}
juce::String keyName(Key key) {
    constexpr const char* names[]{"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
    return juce::String(names[key.tonic]) + (key.mode == ScaleMode::Major ? " major" : " minor");
}
}
PluginEditor::PluginEditor(PluginProcessor& owner) : AudioProcessorEditor(owner), owner_(owner) {
    title_.setText("Voice-to-MIDI",juce::dontSendNotification); title_.setFont(juce::FontOptions{26.f});
    routing_.setText("DAW: enable this audio track's input monitoring. Standalone: Options > Audio/MIDI Settings.",juce::dontSendNotification);
    routing_.setTooltip("Insert on the audio track receiving your microphone. In Cubase, enable the track's speaker-shaped Monitor button so live input reaches insert effects. Plugin Monitor only controls listening; Monitor Off still records. Voice audio stays in memory only.");
    for (auto* label : {&title_,&status_,&routing_,&timing_,&next_}) { addAndMakeVisible(label); label->setColour(juce::Label::textColourId,juce::Colours::whitesmoke); }
    for (auto* button : {&record_,&stop_,&keep_,&discard_,&audition_,&undo_,&redo_,&reset_}) { addAndMakeVisible(button); button->setTitle(button->getButtonText()); }
    addAndMakeVisible(loop_);
    addAndMakeVisible(liveMidi_); liveMidi_.setTitle("Live audio to MIDI output");
    liveMidi_.setTooltip("Stream monophonic voice as MIDI channel 1. Route this plugin's MIDI output to a record-armed instrument track in your DAW. Notes arrive with detection delay. Raw pitches; clip transformations apply only to captured clips. Off after project load.");
    liveMidi_.onClick = [this] { owner_.setLiveMidi(liveMidi_.getToggleState()); };
    addAndMakeVisible(save_); save_.setTitle("Save MIDI file"); save_.onClick = [this] { saveMidi(); };
    int focusOrder = 1;
    for (auto* button : {&record_,&stop_,&audition_,&undo_,&redo_,&reset_,&save_}) {
        button->setWantsKeyboardFocus(true); button->setExplicitFocusOrder(focusOrder++);
    }
    addAndMakeVisible(drag_); drag_.artifact = [this] { return owner_.midiArtifact(); };
    drag_.started = [this](bool started) { handoffMessage_ = started ? "Native copy drag started; verify the DAW import." : "Drag unavailable. Use Save MIDI, then import the file."; };
    for (auto* toggle : {&monitor_,&sync_,&countIn_}) addAndMakeVisible(toggle);
    monitor_.setTooltip("Listen to the input through the plugin. Off still meters and records. In Cubase, the audio track's separate Monitor button must feed live input to this insert.");
    input_.setTooltip("Choose the channel carrying your voice on the track's input bus. A mono input uses L / mono; a stereo input can use L or R.");
    for (auto* combo : {&bars_,&meter_,&input_}) addAndMakeVisible(combo);
    for (int bars : {1,2,4,8,16}) bars_.addItem(juce::String(bars)+" bars",bars);
    meter_.addItem("4/4",4); meter_.addItem("3/4",3); input_.addItem("L / mono",1); input_.addItem("R",2);
    bars_.setTitle("Capture length"); meter_.setTitle("Manual meter"); input_.setTitle("Selected input");
    addAndMakeVisible(bpm_); bpm_.setRange(40,240,.01); bpm_.setTextValueSuffix(" BPM Manual"); bpm_.setTitle("Manual tempo");
    bpm_.setSliderStyle(juce::Slider::LinearHorizontal); bpm_.setTextBoxStyle(juce::Slider::TextBoxRight,false,150,24);
    for (auto* combo : {&bars_,&meter_,&input_}) combo->onChange = [this] { persistCapture(); };
    bpm_.onValueChange = [this] { persistCapture(); };
    sync_.onClick = countIn_.onClick = [this] { persistCapture(); };
    monitor_.onClick = [this] { owner_.setMonitor(monitor_.getToggleState()); };
    record_.onClick = [this] { record(); };
    stop_.onClick = [this] { owner_.setLiveMidi(false); owner_.stopAudition(); if (owner_.analyzing()) owner_.cancelAnalysis(); else owner_.capture().stop(); };
    keep_.onClick = [this] { owner_.analyzePending(); }; discard_.onClick = [this] { owner_.discardPending(); };
    audition_.onClick = [this] { if (owner_.previewPlaying()) owner_.stopAudition(); else owner_.audition(); };
    loop_.onClick = [this] { owner_.changeSession([this](Session& s) { s.loop = loop_.getToggleState(); return true; }); };
    undo_.onClick = [this] { owner_.undo(); }; redo_.onClick = [this] { owner_.redo(); }; reset_.onClick = [this] { confirmReset(); };
    addAndMakeVisible(rollViewport_); rollViewport_.setViewedComponent(&roll_,false); rollViewport_.setScrollBarsShown(false,true);
    roll_.select = [this](const auto& ids,auto primary) {
        const auto take = displayedTakeId_;
        owner_.changeSession([&](Session& s) { if (!s.raw || s.raw->takeId != take) return false; s.view.selectedId = primary; s.view.selectedIds = ids; return true; },false,false);
    };
    roll_.move = [this](const auto& ids,double beat,int semitones) {
        const auto take = displayedTakeId_;
        if (!owner_.changeSession([&](Session& s) { return s.raw && s.raw->takeId == take && moveNotes(s,ids,beat,semitones); }))
            handoffMessage_ = "Selected notes could not move. Check clip/pitch bounds or pending work; notes preserved.";
    };
    roll_.resize = [this](const auto& ids,double beat) {
        const auto take = displayedTakeId_;
        if (!owner_.changeSession([&](Session& s) { return s.raw && s.raw->takeId == take && resizeNotes(s,ids,beat); }))
            handoffMessage_ = "Selected notes could not resize. Check clip/duration bounds; notes preserved.";
    };
    roll_.remove = [this](const auto& ids) {
        const auto take = displayedTakeId_;
        if (!owner_.changeSession([&](Session& s) { return s.raw && s.raw->takeId == take && deleteNotes(s,ids); }))
            handoffMessage_ = "Selection changed during preparation. Select the current source notes and retry.";
    };
    addAndMakeVisible(detailsViewport_); detailsViewport_.setViewedComponent(&details_,false); detailsViewport_.setScrollBarsShown(true,false);
    for (auto* combo : {&key_,&grid_,&view_,&selected_,&speed_,&zoom_,&creative_,&inversion_,&exportVoices_}) details_.addAndMakeVisible(combo);
    for (auto* button : {&measured_,&fixed_,&normalize_}) { details_.addAndMakeVisible(button); button->setTitle(button->getButtonText()); }
    measured_.onClick = [this] { owner_.changeSession([](Session& s) { return setVelocityMode(s,VelocityMode::Measured); }); };
    fixed_.onClick = [this] { owner_.changeSession([](Session& s) { return setVelocityMode(s,VelocityMode::Fixed100); }); };
    normalize_.onClick = [this] { owner_.changeSession([](Session& s) { return setVelocityMode(s,VelocityMode::Normalize); }); };
    speed_.addItem("1/2x - twice length",1); speed_.addItem("1x",2); speed_.addItem("2x - half length",3); speed_.setTitle("Playback speed");
    speed_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.playbackRate = speed_.getSelectedId() == 1 ? .5 : (speed_.getSelectedId() == 3 ? 2 : 1); return true; }); };
    for (int zoom : {100,125,150,200,400,800}) zoom_.addItem("Roll "+juce::String(zoom)+"%",zoom);
    zoom_.setTitle("Piano roll horizontal zoom"); zoom_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.view.zoom = zoom_.getSelectedId()/100.; return true; },false,false); };
    creative_.addItem("Melody",1); creative_.addItem("Third harmony",2); creative_.addItem("Sixth harmony",3); creative_.addItem("Triad per note",4); creative_.setTitle("Creative mode");
    creative_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.creative = static_cast<CreativeMode>(creative_.getSelectedId()-1); return true; }); };
    inversion_.addItem("Root position",1); inversion_.addItem("First inversion",2); inversion_.addItem("Second inversion",3); inversion_.setTitle("Chord inversion before drop-2");
    inversion_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.inversion = inversion_.getSelectedId()-1; return true; }); };
    for (auto* toggle : {&below_,&open_}) details_.addAndMakeVisible(toggle);
    below_.onClick = [this] { owner_.changeSession([this](Session& s) { s.music.descending = below_.getToggleState(); return true; }); };
    open_.setTooltip("Open lowers the second-highest tone of the selected inversion by an octave. The entire chord moves together to fit the register.");
    open_.onClick = [this] { owner_.changeSession([this](Session& s) { s.music.drop2 = open_.getToggleState(); return true; }); };
    exportVoices_.addItem("Export All voices",1); exportVoices_.addItem("Export Melody / voiced root",2); exportVoices_.addItem("Export Generated only",3); exportVoices_.setTitle("MIDI export voice selection");
    exportVoices_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.exportSelection = static_cast<ExportSelection>(exportVoices_.getSelectedId()-1); return true; },true,false); };
    details_.addAndMakeVisible(clearVoices_); clearVoices_.setTitle("Clear every voice mute and solo"); clearVoices_.onClick = [this] { owner_.changeSession([](Session& s) { s.music.muted.fill(false); s.music.solo.fill(false); return true; }); };
    for (std::size_t i = 0; i < 4; ++i) {
        mute_[i].setButtonText(i == 0 ? "Mute melody / root" : "Mute voice "+juce::String(i+1)); solo_[i].setButtonText(i == 0 ? "Solo melody / root" : "Solo voice "+juce::String(i+1));
        details_.addAndMakeVisible(mute_[i]); details_.addAndMakeVisible(solo_[i]);
        mute_[i].onClick = [this,i] { owner_.changeSession([this,i](Session& s) { s.music.muted[i] = mute_[i].getToggleState(); return true; }); };
        solo_[i].onClick = [this,i] { owner_.changeSession([this,i](Session& s) { s.music.solo[i] = solo_[i].getToggleState(); return true; }); };
    }
    for (auto* toggle : {&fit_,&keepPitch_}) details_.addAndMakeVisible(toggle);
    for (auto* button : {&split_,&delete_,&reanalyze_}) { details_.addAndMakeVisible(button); button->setTitle(button->getButtonText()); }
    details_.addAndMakeVisible(suggestions_); suggestions_.setColour(juce::Label::textColourId,juce::Colours::whitesmoke);
    details_.addAndMakeVisible(handoff_); handoff_.setColour(juce::Label::textColourId,juce::Colours::whitesmoke);
    for (auto* control : {&type0_,&tempoMeta_,&meterMeta_,&keyMeta_}) {
        details_.addAndMakeVisible(control);
        control->onClick = [this] { owner_.setExportOptions(type0_.getToggleState(),tempoMeta_.getToggleState(),meterMeta_.getToggleState(),keyMeta_.getToggleState()); };
    }
    const auto options = owner_.exportOptions();
    type0_.setToggleState(options.type0,juce::dontSendNotification); tempoMeta_.setToggleState(options.includeTempo,juce::dontSendNotification);
    meterMeta_.setToggleState(options.includeMeter,juce::dontSendNotification); keyMeta_.setToggleState(options.includeKey,juce::dontSendNotification);
    view_.addItem("Source edit view",1); view_.addItem("Processed",2); view_.addItem("Overlay",3); view_.setTitle("Note view");
    view_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.view.mode = static_cast<NoteView>(view_.getSelectedId()-1); return true; },false,false); };
    key_.addItem("Choose key",1);
    for (int tonic = 0; tonic < 12; ++tonic) for (int mode = 0; mode < 2; ++mode) key_.addItem(keyName({tonic,mode == 0 ? ScaleMode::Major : ScaleMode::NaturalMinor}),2+tonic*2+mode);
    key_.setTitle("Manual key selection");
    key_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) {
        const int id = key_.getSelectedId()-2;
        if (id < 0) { s.music.key.reset(); s.music.scaleFit = false; s.music.creative = CreativeMode::Melody; }
        else s.music.key = Key{id/2,id%2 == 0 ? ScaleMode::Major : ScaleMode::NaturalMinor}; return true;
    }); };
    fit_.onClick = [this] { owner_.changeSession([this](Session& s) { s.music.scaleFit = fit_.getToggleState(); return true; }); };
    const char* grids[]{"1/4","1/8","1/16","1/32","1/8 triplet","1/16 triplet"};
    for (int i = 0; i < 6; ++i) grid_.addItem(grids[i],i+1); grid_.setTitle("Rhythm grid");
    grid_.onChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.grid = static_cast<Grid>(grid_.getSelectedId()-1); return true; }); };
    const auto slider = [this](juce::Slider& control,double low,double high,double interval,const char* title,const char* suffix) {
        details_.addAndMakeVisible(control); control.setRange(low,high,interval); control.setTitle(title); control.setTextValueSuffix(suffix);
        control.setSliderStyle(juce::Slider::LinearHorizontal); control.setTextBoxStyle(juce::Slider::TextBoxRight,false,115,26);
        control.onDragStart = [this] { owner_.beginEditGesture(); }; control.onDragEnd = [this] { owner_.endEditGesture(); };
    };
    slider(strength_,0,100,.1,"Rhythm strength","% rhythm"); slider(pitch_,0,127,1,"Source MIDI pitch"," MIDI");
    slider(start_,0,384,1./960,"Source onset in quarter notes"," beat start"); slider(duration_,1./960,384,1./960,"Source duration in quarter notes"," beat length");
    slider(velocity_,1,127,1,"Note velocity"," velocity"); slider(previewDb_,-60,0,.1,"Audition level"," dB preview");
    slider(monitorDb_,-60,0,.1,"Monitor level"," dB monitor");
    slider(registerLow_,0,127,1,"Generated register minimum MIDI pitch"," low MIDI"); slider(registerHigh_,0,127,1,"Generated register maximum MIDI pitch"," high MIDI");
    registerLow_.onValueChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.registerLow = static_cast<int>(registerLow_.getValue()); return true; }); };
    registerHigh_.onValueChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.registerHigh = static_cast<int>(registerHigh_.getValue()); return true; }); };
    strength_.onValueChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.music.strength = strength_.getValue()/100; return true; }); };
    previewDb_.onValueChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.previewDb = previewDb_.getValue(); return true; },false,false); };
    monitorDb_.onValueChange = [this] { if (!refreshing_) owner_.changeSession([this](Session& s) { s.monitorDb = monitorDb_.getValue(); return true; },false,false); };
    selected_.setTitle("Selected source note"); selected_.onChange = [this] { const int index = selected_.getSelectedId()-1; if (!refreshing_ && index >= 0 && static_cast<std::size_t>(index) < noteIds_.size()) chooseNote(noteIds_[static_cast<std::size_t>(index)]); };
    selected_.setTooltip("Inspector, Split and Delete note edit the primary source note. Piano-roll drag, arrows and Delete act on the selected group; Shift/Command/Control click or lasso to select several.");
    pitch_.onValueChange = [this] { if (!refreshing_) editSelected([this](Session& s,auto id) { for (auto& e : s.edits) if (e.note.id == id) { e.note.pitch = static_cast<int>(pitch_.getValue()); return true; } return false; }); };
    start_.onValueChange = [this] { if (!refreshing_) editSelected([this](Session& s,auto id) { for (auto& e : s.edits) if (e.note.id == id) return moveNote(s,id,(start_.getValue()-e.note.start.value)/s.music.playbackRate,0); return false; }); };
    duration_.onValueChange = [this] { if (!refreshing_) editSelected([this](Session& s,auto id) { for (auto& e : s.edits) if (e.note.id == id) { e.note.end.value = e.note.start.value + duration_.getValue(); return true; } return false; }); };
    velocity_.onValueChange = [this] { if (!refreshing_) editSelected([this](Session& s,auto id) { for (auto& e : s.edits) if (e.note.id == id) { e.note.velocity = static_cast<int>(velocity_.getValue()); return true; } return false; }); };
    keepPitch_.onClick = [this] { editSelected([this](Session& s,auto id) { for (auto& e : s.edits) if (e.note.id == id) { e.keepPitch = keepPitch_.getToggleState(); return true; } return false; }); };
    split_.onClick = [this] { editSelected([this](Session& s,auto id) {
        if (owner_.previewPlaying()) return splitNote(s,id,owner_.previewPosition());
        for (const auto& e : s.edits) if (e.note.id == id) return splitSourceNote(s,id,{(e.note.start.value+e.note.end.value)/2}); return false;
    }); };
    delete_.onClick = [this] { editSelected([](Session& s,auto id) { return deleteNote(s,id); }); };
    reanalyze_.onClick = [this] {
        juce::AlertWindow::showAsync(juce::MessageBoxOptions{}.withTitle("Reanalyze retained voice?").withMessage("A successful reanalysis replaces source-note edits; musical settings are kept.")
            .withButton("Reanalyze").withButton("Cancel"),[safe=juce::Component::SafePointer<PluginEditor>(this)](int result) { if (safe && result == 1) safe->owner_.reanalyze(); });
    };
    setResizable(true,true); setResizeLimits(800,620,1800,1400); setSize(1000,680); refreshControls(); timerCallback(); startTimerHz(30);
}
void PluginEditor::persistCapture() {
    if (refreshing_) return;
    CaptureConfig config; config.bars = bars_.getSelectedId(); config.tempo = {bpm_.getValue()}; config.meter = {meter_.getSelectedId(),4};
    config.inputChannel = input_.getSelectedId()-1; config.hostSync = sync_.getToggleState(); config.countIn = countIn_.getToggleState();
    owner_.setInputChannel(config.inputChannel); owner_.changeSession([&](Session& s) { s.capture = config; return true; },false,false);
}
void PluginEditor::record() {
    CaptureConfig config; config.bars = bars_.getSelectedId(); config.tempo = {bpm_.getValue()}; config.meter = {meter_.getSelectedId(),4};
    config.inputChannel = input_.getSelectedId()-1; config.hostSync = sync_.getToggleState(); config.countIn = countIn_.getToggleState();
    const auto arm = [safe=juce::Component::SafePointer<PluginEditor>(this),config] { if (safe) { safe->owner_.stopAudition(); if (!safe->owner_.armCapture(config)) safe->handoffMessage_ = "Record unavailable: resolve pending work, then retry."; } };
    if (owner_.composition()->session.raw) juce::AlertWindow::showAsync(juce::MessageBoxOptions{}.withTitle("Record a replacement?")
        .withMessage("Successful transcription replaces current notes and retained voice audio. Failed or discarded takes preserve them.").withButton("Record").withButton("Cancel"),[arm](int result) { if (result == 1) arm(); });
    else arm();
}
void PluginEditor::chooseNote(std::uint64_t id) { const auto take = displayedTakeId_; owner_.changeSession([&](Session& s) { if (!s.raw || s.raw->takeId != take) return false; s.view.selectedId = id; s.view.selectedIds = id == 0 ? std::vector<std::uint64_t>{} : std::vector<std::uint64_t>{id}; return true; },false,false); }
void PluginEditor::editSelected(const std::function<bool(Session&,std::uint64_t)>& edit) {
    const int index = selected_.getSelectedId()-1;
    if (index < 0 || static_cast<std::size_t>(index) >= noteIds_.size()) return;
    const auto id = noteIds_[static_cast<std::size_t>(index)], take = displayedTakeId_;
    if (!owner_.changeSession([&](Session& s) { return s.raw && s.raw->takeId == take && edit(s,id); })) refreshControls();
}
void PluginEditor::confirmReset() {
    saveWhenReady_ = false;
    if (!owner_.composition()->session.raw && owner_.capture().status().capturedFrames == 0) { owner_.resetSession(); return; }
    juce::AlertWindow::showAsync(juce::MessageBoxOptions{}.withTitle("Reset composition?").withMessage("This discards current notes, edits and in-memory voice audio. Saved MIDI files are kept.")
        .withButton("Reset").withButton("Cancel"),[safe=juce::Component::SafePointer<PluginEditor>(this)](int result) { if (safe && result == 1) safe->owner_.resetSession(); });
}
void PluginEditor::saveMidi() {
    if (chooser_) return;
    auto artifact = owner_.midiArtifact();
    if (!artifact) { saveWhenReady_ = true; owner_.retryExport(); handoffMessage_ = "Preparing current MIDI before opening Save..."; return; }
    saveWhenReady_ = false;
    chooser_ = std::make_unique<juce::FileChooser>("Save MIDI",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Voice-to-MIDI.mid"),"*.mid");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe=juce::Component::SafePointer<PluginEditor>(this),artifact](const juce::FileChooser& chooser) {
            if (!safe) return;
            const auto file = chooser.getResult();
            if (file == juce::File{}) { safe->handoffMessage_ = "Save cancelled. Composition preserved."; }
            else {
                const auto current = safe->owner_.midiArtifact();
                if (!current || current->revision != artifact->revision || current->profileRevision != artifact->profileRevision)
                    safe->handoffMessage_ = "Composition changed during the dialog. Save again for the current revision.";
                else if (!safe->owner_.saveMidi(artifact,file.withFileExtension(".mid"))) safe->handoffMessage_ = "Save queue busy. Try Save MIDI again.";
            }
            // FileChooser callbacks may be executing on the chooser itself.
            juce::MessageManager::callAsync([safe] { if (safe) safe->chooser_.reset(); });
        });
}
void PluginEditor::refreshControls() {
    auto current = owner_.composition(); const auto& s = current->session; refreshing_ = true; displayedRevision_ = s.revision;
    displayedTakeId_ = s.raw ? s.raw->takeId : 0;
    bars_.setSelectedId(s.capture.bars,juce::dontSendNotification); meter_.setSelectedId(s.capture.meter.numerator,juce::dontSendNotification);
    input_.setSelectedId(s.capture.inputChannel+1,juce::dontSendNotification); bpm_.setValue(s.capture.tempo.bpm,juce::dontSendNotification);
    sync_.setToggleState(s.capture.hostSync,juce::dontSendNotification); countIn_.setToggleState(s.capture.countIn,juce::dontSendNotification);
    key_.setSelectedId(s.music.key ? 2+s.music.key->tonic*2+(s.music.key->mode == ScaleMode::Major ? 0 : 1) : 1,juce::dontSendNotification);
    fit_.setToggleState(s.music.scaleFit,juce::dontSendNotification); fit_.setEnabled(s.music.key.has_value()); grid_.setSelectedId(static_cast<int>(s.music.grid)+1,juce::dontSendNotification);
    view_.setSelectedId(static_cast<int>(s.view.mode)+1,juce::dontSendNotification); strength_.setValue(s.music.strength*100,juce::dontSendNotification);
    previewDb_.setValue(s.previewDb,juce::dontSendNotification); loop_.setToggleState(s.loop,juce::dontSendNotification);
    monitorDb_.setValue(s.monitorDb,juce::dontSendNotification); speed_.setSelectedId(s.music.playbackRate < 1 ? 1 : (s.music.playbackRate > 1 ? 3 : 2),juce::dontSendNotification);
    zoom_.setSelectedId(static_cast<int>(std::lround(s.view.zoom*100)),juce::dontSendNotification);
    creative_.setSelectedId(static_cast<int>(s.music.creative)+1,juce::dontSendNotification); creative_.setEnabled(s.music.key.has_value());
    inversion_.setSelectedId(s.music.inversion+1,juce::dontSendNotification); inversion_.setEnabled(s.music.creative == CreativeMode::Triad);
    open_.setToggleState(s.music.drop2,juce::dontSendNotification); open_.setEnabled(s.music.creative == CreativeMode::Triad);
    below_.setToggleState(s.music.descending,juce::dontSendNotification); below_.setEnabled(s.music.creative == CreativeMode::Third || s.music.creative == CreativeMode::Sixth);
    registerLow_.setValue(s.music.registerLow,juce::dontSendNotification); registerHigh_.setValue(s.music.registerHigh,juce::dontSendNotification);
    registerLow_.setEnabled(s.music.creative != CreativeMode::Melody); registerHigh_.setEnabled(s.music.creative != CreativeMode::Melody);
    exportVoices_.setSelectedId(static_cast<int>(s.music.exportSelection)+1,juce::dontSendNotification);
    for (std::size_t i = 0; i < 4; ++i) { mute_[i].setToggleState(s.music.muted[i],juce::dontSendNotification); solo_[i].setToggleState(s.music.solo[i],juce::dontSendNotification); }
    mute_[3].setVisible(s.music.muted[3] || s.music.solo[3]); solo_[3].setVisible(s.music.muted[3] || s.music.solo[3]);
    selected_.clear(juce::dontSendNotification); noteIds_.clear(); int selectedIndex = 0;
    for (const auto& e : s.edits) {
        noteIds_.push_back(e.note.id); const int index = static_cast<int>(noteIds_.size());
        auto name = "Note "+juce::String(e.note.id)+" | "+juce::String(e.note.pitch);
        if (e.note.confidence < .9) name += " | [?] Uncertain (score "+juce::String(e.note.confidence,2)+")";
        selected_.addItem(name,index); if (e.note.id == s.view.selectedId) selectedIndex = index;
    }
    selected_.setSelectedId(selectedIndex,juce::dontSendNotification);
    for (auto* control : {&pitch_,&start_,&duration_,&velocity_}) control->setEnabled(selectedIndex > 0);
    keepPitch_.setEnabled(selectedIndex > 0); split_.setEnabled(selectedIndex > 0); delete_.setEnabled(selectedIndex > 0);
    if (selectedIndex > 0) {
        const auto& e = s.edits[static_cast<std::size_t>(selectedIndex-1)]; pitch_.setValue(e.note.pitch,juce::dontSendNotification);
        start_.setValue(e.note.start.value,juce::dontSendNotification); duration_.setValue(e.note.end.value-e.note.start.value,juce::dontSendNotification);
        velocity_.setValue(e.note.velocity,juce::dontSendNotification); keepPitch_.setToggleState(e.keepPitch,juce::dontSendNotification);
    }
    juce::String text = "Choose a key yourself; suggestions are tentative.";
    if (s.raw) {
        const auto suggestions = suggestKeys(*s.raw);
        text = suggestions.insufficient ? "Too little information for a reliable key. " : (suggestions.ambiguous ? "Ambiguous key: " : "Tentative keys: ");
        for (const auto& candidate : suggestions.candidates) text += keyName(candidate.key)+" ("+juce::String(candidate.score,2)+")  ";
        const auto harmonyWarnings = std::count_if(current->rendered.warnings.begin(),current->rendered.warnings.end(),[](const auto& warning) { return warning.reason == Repair::ChromaticOmitted || warning.reason == Repair::RegisterOmitted; });
        text += "\n"+juce::String(current->rendered.clip.notes.size())+" output notes | "+juce::String(current->rendered.warnings.size()-static_cast<std::size_t>(harmonyWarnings))+" timing repairs | "+juce::String(harmonyWarnings)+" harmony omissions | grid "+juce::String(gridBeats(s.music.grid)/s.music.playbackRate,4)+" beats. [?] uncertain; L! locked chromatic.";
        if (s.music.creative == CreativeMode::Triad) text += "\nTriad root follows the voicing/register. Melody export contains that voiced root; source notes stay unchanged.";
    }
    suggestions_.setText(text,juce::dontSendNotification); roll_.setSnapshot(current); refreshing_ = false; resized();
}
void PluginEditor::timerCallback() {
    owner_.updateApplication(); const auto snapshot = owner_.capture().status(); const auto current = owner_.composition();
    roll_.setCursor(owner_.previewPosition()); split_.setButtonText(owner_.previewPlaying() ? "Split at playhead" : "Split midpoint");
    if (current->session.revision != displayedRevision_) refreshControls();
    const bool active = owner_.recordQueued() || snapshot.state == CaptureState::Armed || snapshot.state == CaptureState::Recording;
    const bool pending = snapshot.state == CaptureState::Pending, analyzing = owner_.analyzing();
    record_.setEnabled(owner_.readyForCapture()); stop_.setEnabled(active || analyzing || owner_.previewPlaying() || owner_.liveMidiEnabled()); stop_.setButtonText(analyzing ? "Cancel analysis" : "Stop");
    stop_.setTitle(stop_.getButtonText());
    keep_.setEnabled(pending && !analyzing && !owner_.finalizingCapture()); discard_.setEnabled(pending && !analyzing && !owner_.finalizingCapture()); reanalyze_.setEnabled(owner_.audioAvailable() && !active && !pending && !analyzing);
    undo_.setEnabled(owner_.canUndo()); redo_.setEnabled(owner_.canRedo()); audition_.setEnabled(current->session.raw && !current->rendered.clip.notes.empty()); audition_.setButtonText(owner_.previewPlaying() ? "Stop audition" : "Audition");
    audition_.setTitle(audition_.getButtonText());
    bars_.setEnabled(!active); input_.setEnabled(!active); meter_.setEnabled(!active && !sync_.getToggleState()); bpm_.setEnabled(!active && !sync_.getToggleState()); sync_.setEnabled(!active); countIn_.setEnabled(!active && !sync_.getToggleState());
    juce::String status = active ? (snapshot.state == CaptureState::Armed ? "Waiting for bar / count-in" : "Recording "+juce::String(snapshot.capturedFrames)+" samples") : "Capture > shape melody > audition";
    if (pending) status = "Take pending: Keep and analyze, or Discard.";
    if (analyzing) status = "Analyzing locally: "+juce::String(owner_.analysisProgress()*100,0)+"%";
    else if (owner_.analysisError() == AnalysisError::NoReliableNotes) status = "No reliable notes: check input meter/routing; sing one note at a time. Previous notes preserved.";
    else if (owner_.analysisError() == AnalysisError::CapacityExceeded) status = "Analysis limit reached: try fewer bars. Previous notes preserved.";
    if (current->session.raw && !owner_.audioAvailable() && !active && !pending && !analyzing)
        status = "Notes restored. Original voice audio is not saved in the project; reanalysis is unavailable.";
    if (owner_.stateRejected()) status = "Invalid project state rejected. Current composition preserved.";
    if (owner_.finalizingCapture()) status = "Notes ready; finalizing the retained voice source. Audio callbacks must be running.";
    if (owner_.applicationFailed()) status = "Could not prepare this change. Previous composition preserved; retry or discard the pending take.";
    if (owner_.callbacksSuspended()) status = "No host audio callbacks. Start playback or enable track processing.";
    liveMidi_.setToggleState(owner_.liveMidiEnabled(),juce::dontSendNotification);
    if (owner_.liveMidiEnabled() && !owner_.callbacksSuspended())
        status = owner_.liveMidiOverloaded() ? "Live MIDI interrupted: processing fell behind. Notes released; retry with fewer busy plugins."
            : "Live MIDI: route this plugin to an instrument track, arm that track and record. Raw notes, channel 1; detection delay.";
    status_.setText(status+"\n"+issueText(snapshot.issue),juce::dontSendNotification);
    const double db = snapshot.peak > 0 ? 20*std::log10(snapshot.peak) : -100;
    const auto host = owner_.hostTimingDisplay();
    juce::String timing;
    if (sync_.getToggleState()) {
        timing = owner_.callbacksSuspended() ? "Last observed host: " : "Host: ";
        timing += (host.bpm ? juce::String(*host.bpm,2) : "--") + " BPM, ";
        timing += host.meter ? juce::String(host.meter->numerator)+"/"+juce::String(host.meter->denominator) : "-- meter";
        timing += owner_.callbacksSuspended() ? " | callbacks suspended" : host.canSync ? " | next bar ready"
            : !host.playing && host.bpm && host.meter && isSupported(Tempo{*host.bpm}) && barLength(*host.meter)
                ? " | start DAW / check timing" : " | timing unavailable: choose Manual";
    } else timing = "Manual: "+juce::String(bpm_.getValue(),2)+" BPM, "+meter_.getText();
    timing_.setText(timing+" | input "+juce::String(db,1)+" dBFS"+(db >= -.1 ? " - lower input gain" : ""),juce::dontSendNotification);
    auto take = owner_.capture().readPending(); if (!take) take = owner_.capture().readRetained();
    const auto outputLength = current->session.raw ? "Output: "+juce::String(current->rendered.clip.length.value,3)+" quarter notes / "+juce::String(current->rendered.clip.length.value/barLength(current->session.raw->meter)->value,2)+" bars" : juce::String{};
    if (take) next_.setText("Captured "+juce::String(static_cast<double>(take.metadata().frames.value)/take.metadata().rate.value,4)+" s | "+outputLength+(take.metadata().interruption == CaptureIssue::None ? "" : " | partial take")
        +(take.metadata().clippedSamples > 0 ? " | clipping detected" : "")+(take.metadata().nonFiniteSamples > 0 ? " | invalid input samples replaced" : ""),juce::dontSendNotification);
    else next_.setText(current->session.raw ? outputLength+". Source audio unavailable." : "Record a single humming/singing voice. Monitor Off still captures input.",juce::dontSendNotification);
    monitor_.setToggleState(owner_.monitorEnabled(),juce::dontSendNotification);
    for (auto* button : {&measured_,&fixed_,&normalize_}) button->setEnabled(current->session.raw != nullptr);
    const auto artifact = owner_.midiArtifact(); drag_.setEnabled(static_cast<bool>(artifact)); save_.setEnabled(current->session.raw != nullptr && !chooser_);
    if (saveWhenReady_ && artifact) saveMidi();
    if (!current->session.raw) saveWhenReady_ = false;
    juce::String exportText = artifact ? "MIDI ready: revision "+juce::String(artifact->revision)+" | "+juce::String(artifact->repairs)+" tick repairs." : "Preparing MIDI for the current revision...";
    if (!current->session.raw) exportText = "MIDI becomes available after a reliable take.";
    if (owner_.exportFailed()) exportText = "MIDI preparation failed. Notes are preserved; click Save MIDI to retry.";
    if (owner_.saveStatus() == SaveStatus::Failed) exportText += " Save failed: choose a writable destination and retry.";
    else if (owner_.saveStatus() == SaveStatus::Saved) exportText += " MIDI saved.";
    if (owner_.previewSteals() > 0) exportText += " Preview exceeded 16 voices; oldest voices were replaced.";
    if (owner_.previewIssue() == PreviewIssue::TransportChanged) exportText += " Preview stopped because host timing changed; retry Audition.";
    else if (owner_.previewIssue() == PreviewIssue::DeviceReset) exportText += " Preview stopped after an audio device reset.";
    handoff_.setText(exportText+"\n"+handoffMessage_,juce::dontSendNotification);
}
void PluginEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colour{0xff24282d}); }
void PluginEditor::resized() {
    auto area = getLocalBounds().reduced(16); auto heading = area.removeFromTop(32); liveMidi_.setBounds(heading.removeFromRight(130)); title_.setBounds(heading); status_.setBounds(area.removeFromTop(42)); routing_.setBounds(area.removeFromTop(28));
    auto config = area.removeFromTop(32); bars_.setBounds(config.removeFromLeft(110).reduced(2)); meter_.setBounds(config.removeFromLeft(75).reduced(2)); input_.setBounds(config.removeFromLeft(140).reduced(2)); bpm_.setBounds(config);
    auto modes = area.removeFromTop(28); sync_.setBounds(modes.removeFromLeft(160)); countIn_.setBounds(modes.removeFromLeft(240)); monitor_.setBounds(modes);
    timing_.setBounds(area.removeFromTop(26)); next_.setBounds(area.removeFromTop(30));
    auto bottom = area.removeFromBottom(40); const int bw = bottom.getWidth()/4;
    for (auto* button : {&record_,&stop_,&keep_,&discard_}) button->setBounds(bottom.removeFromLeft(bw).reduced(2));
    auto playback = area.removeFromBottom(40); audition_.setBounds(playback.removeFromLeft(130).reduced(2)); loop_.setBounds(playback.removeFromLeft(65));
    undo_.setBounds(playback.removeFromLeft(75).reduced(2)); redo_.setBounds(playback.removeFromLeft(75).reduced(2)); reset_.setBounds(playback.removeFromLeft(75).reduced(2));
    drag_.setBounds(playback.removeFromLeft(130).reduced(2)); save_.setBounds(playback.reduced(2));
    const int rollHeight = std::clamp(area.getHeight()/2,120,240); rollViewport_.setBounds(area.removeFromTop(rollHeight).reduced(2));
    detailsViewport_.setBounds(area.reduced(2)); details_.setSize(std::max(1,detailsViewport_.getWidth()-14),652);
    roll_.setSize(std::max(1,static_cast<int>(rollViewport_.getWidth()*owner_.composition()->session.view.zoom)),std::max(1,rollViewport_.getHeight()-14));
    auto controls = details_.getLocalBounds(); auto keys = controls.removeFromTop(36); view_.setBounds(keys.removeFromLeft(170).reduced(2)); key_.setBounds(keys.removeFromLeft(200).reduced(2)); fit_.setBounds(keys.removeFromLeft(120));
    zoom_.setBounds(keys.removeFromLeft(150).reduced(2));
    auto rhythm = controls.removeFromTop(36); grid_.setBounds(rhythm.removeFromLeft(160).reduced(2)); strength_.setBounds(rhythm);
    auto notes = controls.removeFromTop(36); selected_.setBounds(notes.removeFromLeft(190).reduced(2)); pitch_.setBounds(notes.removeFromLeft(notes.getWidth()/2)); velocity_.setBounds(notes);
    auto time = controls.removeFromTop(36); start_.setBounds(time.removeFromLeft(time.getWidth()/2)); duration_.setBounds(time);
    auto edits = controls.removeFromTop(36); keepPitch_.setBounds(edits.removeFromLeft(240)); split_.setBounds(edits.removeFromLeft(150).reduced(2)); delete_.setBounds(edits.removeFromLeft(130).reduced(2)); reanalyze_.setBounds(edits.removeFromLeft(150).reduced(2));
    auto playbackOptions = controls.removeFromTop(36); speed_.setBounds(playbackOptions.removeFromLeft(230).reduced(2)); previewDb_.setBounds(playbackOptions);
    auto dynamics = controls.removeFromTop(36); measured_.setBounds(dynamics.removeFromLeft(180).reduced(2)); fixed_.setBounds(dynamics.removeFromLeft(150).reduced(2)); normalize_.setBounds(dynamics.removeFromLeft(190).reduced(2));
    monitorDb_.setBounds(controls.removeFromTop(36).removeFromLeft(500));
    auto creative = controls.removeFromTop(36); creative_.setBounds(creative.removeFromLeft(200).reduced(2)); below_.setBounds(creative.removeFromLeft(150)); open_.setBounds(creative.removeFromLeft(170)); inversion_.setBounds(creative.reduced(2));
    auto registers = controls.removeFromTop(36); registerLow_.setBounds(registers.removeFromLeft(registers.getWidth()/2)); registerHigh_.setBounds(registers);
    for (std::size_t i = 0; i < 4; ++i) {
        auto voice = controls.removeFromTop(32); mute_[i].setBounds(voice.removeFromLeft(180)); solo_[i].setBounds(voice.removeFromLeft(180));
        if (i == 0) { exportVoices_.setBounds(voice.removeFromLeft(std::max(140,voice.getWidth()-170)).reduced(2)); clearVoices_.setBounds(voice.reduced(2)); }
    }
    auto exportOptions = controls.removeFromTop(36); type0_.setBounds(exportOptions.removeFromLeft(140)); tempoMeta_.setBounds(exportOptions.removeFromLeft(200)); meterMeta_.setBounds(exportOptions.removeFromLeft(120)); keyMeta_.setBounds(exportOptions.removeFromLeft(120));
    suggestions_.setBounds(controls.removeFromTop(70)); handoff_.setBounds(controls);
}
bool PluginEditor::keyPressed(const juce::KeyPress& key) {
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z' || key.getTextCharacter() == 'z')) { if (key.getModifiers().isShiftDown()) owner_.redo(); else owner_.undo(); return true; }
    if (key == juce::KeyPress::escapeKey) { owner_.setLiveMidi(false); owner_.stopAudition(); return true; }
    if (key == juce::KeyPress::spaceKey) { if (owner_.previewPlaying()) owner_.stopAudition(); else owner_.audition(); return true; }
    return false;
}
}
