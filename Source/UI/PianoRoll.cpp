#include "PianoRoll.h"
#include <algorithm>
#include <cmath>
namespace voice_midi {
PianoRoll::PianoRoll() {
    setOpaque(true);
    setWantsKeyboardFocus(true); setTitle("Piano roll");
    setDescription("Click to select. Shift or Command/Control click toggles notes; drag empty space to lasso. Command/Control A selects visible source roots. Drag selected notes to move or their right edge to resize as one undo action. Arrows move the group; Shift uses fine timing. Delete removes the group. Numeric controls and Split edit the primary source note.");
}
void PianoRoll::setSnapshot(std::shared_ptr<const PreparedComposition> snapshot) {
    setTooltip({});
    const bool newSource = !snapshot_ || snapshot_->session.raw != snapshot->session.raw;
    const auto selection = snapshot->session.view.selection();
    const bool primaryChanged = !snapshot_ || snapshot_->session.view.selectedId != snapshot->session.view.selectedId
        || !std::equal(selection.begin(),selection.end(),snapshot_->session.view.selection().begin(),snapshot_->session.view.selection().end());
    if (snapshot_ && snapshot_->session.revision != snapshot->session.revision) {
        if (lasso_ && !newSource) { selectedIds_ = lassoBase_; primary_ = lassoPrimary_; }
        cancelGesture();
    }
    if (newSource || primaryChanged) {
        selectedIds_.assign(selection.begin(),selection.end());
    }
    if (newSource || primaryChanged) primary_ = snapshot->session.view.selectedId;
    snapshot_ = std::move(snapshot);
    NoteIds available; available.reserve(snapshot_->session.edits.size());
    for (const auto& edit : snapshot_->session.edits) available.push_back(edit.note.id);
    std::sort(available.begin(),available.end());
    std::erase_if(selectedIds_,[&](auto id) { return !std::binary_search(available.begin(),available.end(),id); });
    if (!contains(primary_)) primary_ = selectedIds_.empty() ? 0 : selectedIds_.front();
    low_ = snapshot_->session.view.lowPitch; high_ = snapshot_->session.view.highPitch;
    const auto include = [&](const Note& n) { low_ = std::min(low_,std::max(0,n.pitch-3)); high_ = std::max(high_,std::min(127,n.pitch+3)); };
    locked_.clear();
    for (const auto& e : snapshot_->session.edits) { include(e.note); if (e.keepPitch) locked_.insert(e.note.id); }
    if (snapshot_->session.view.mode != NoteView::Source) for (const auto& n : snapshot_->rendered.clip.notes) include(n);
    repaint();
}
double PianoRoll::displayedLength() const {
    if (!snapshot_ || !snapshot_->session.raw) return 16;
    return snapshot_->session.view.mode == NoteView::Source ? snapshot_->session.raw->length.value : snapshot_->rendered.clip.length.value;
}
juce::Rectangle<float> PianoRoll::boundsFor(const Note& note, bool source) const {
    const auto& s = snapshot_->session;
    const double scale = source && s.view.mode != NoteView::Source ? 1 / s.music.playbackRate : 1;
    const float width = static_cast<float>(std::max(1,getWidth() - 44));
    const float row = static_cast<float>(getHeight() - 22) / static_cast<float>(high_ - low_ + 1);
    const float x = 44 + static_cast<float>(note.start.value * scale / displayedLength()) * width;
    return {x,22 + static_cast<float>(high_ - note.pitch) * row,
        std::max(3.f,static_cast<float>((note.end.value - note.start.value) * scale / displayedLength()) * width),std::max(3.f,row - 1)};
}
void PianoRoll::paint(juce::Graphics& g) {
    // A normal 16-note phrase plus three-voice rendering is at most 64 notes.
    // Keep that small native command list; avoid per-frame image allocation and
    // compositor copies. Dense selections use bounded software tiles below.
    if (!snapshot_ || snapshot_->session.edits.size()+snapshot_->rendered.clip.notes.size() <= 64) {
        paintScene(g); return;
    }
    // Render only visible tiles in software. CoreGraphics otherwise retains tens
    // of thousands of rectangle/path display-list objects for dense selections.
    // A tile is at most 1024x1024 RGB pixels (4 MiB with JUCE's padded pixels),
    // independent of the full 800% scrollable roll and native/host DPI scaling.
    const auto clip = g.getClipBounds().getIntersection(getLocalBounds());
    const float observedScale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (clip.isEmpty() || !std::isfinite(observedScale) || observedScale <= 0) return;
    // Covers supported host scaling and Retina displays; bounds unusual peers.
    const float scale = std::clamp(observedScale,.25f,8.f);
    // Overlap by at least two device pixels: separately composited images with
    // fractional destination edges would otherwise leave a dark seam.
    const int padding = static_cast<int>(std::ceil(2 / scale));
    const int step = std::max(1,static_cast<int>(1024 / scale)-2*padding);
    for (int y = clip.getY(); y < clip.getBottom(); y += step) {
        for (int x = clip.getX(); x < clip.getRight(); x += step) {
            const auto tile = juce::Rectangle<int>{x,y,std::min(step,clip.getRight()-x),std::min(step,clip.getBottom()-y)}.expanded(padding).getIntersection(clip);
            const int width = std::max(1,static_cast<int>(std::ceil(tile.getWidth()*scale)));
            const int height = std::max(1,static_cast<int>(std::ceil(tile.getHeight()*scale)));
            juce::Image image{juce::Image::RGB,width,height,false,juce::SoftwareImageType{}};
            {
                juce::Graphics raster(image);
                raster.addTransform(juce::AffineTransform::translation(-static_cast<float>(x),-static_cast<float>(y)).followedBy(juce::AffineTransform::scale(scale)));
                paintScene(raster);
            }
            g.drawImage(image,x,y,tile.getWidth(),tile.getHeight(),0,0,width,height);
        }
    }
}
void PianoRoll::paintScene(juce::Graphics& g) {
    g.fillAll(juce::Colour{0xff171d24});
    if (!snapshot_ || !snapshot_->session.raw) { g.setColour(juce::Colours::lightgrey); g.drawText("Record a voice to build a melody",getLocalBounds(),juce::Justification::centred); return; }
    const auto& s = snapshot_->session;
    const auto scale = s.music.key ? Scale::create(s.music.key->tonic,s.music.key->mode) : std::nullopt;
    g.setFont(juce::FontOptions{10.f});
    const float row = static_cast<float>(getHeight() - 22) / static_cast<float>(high_ - low_ + 1);
    for (int pitch = low_; pitch <= high_; ++pitch) {
        const float y = 22 + static_cast<float>(high_ - pitch) * row;
        if (pitch % 12 == 0) { g.setColour(juce::Colour{0xff647386}); g.drawText(juce::String(pitch),0,static_cast<int>(y),40,std::max(12,static_cast<int>(row)),juce::Justification::centredRight); }
        g.setColour(juce::Colour{0xff2b3541}); g.drawHorizontalLine(static_cast<int>(y),44.f,static_cast<float>(getWidth()));
    }
    const double length = displayedLength(), pixelsPerBeat = std::max(1,getWidth()-44)/length;
    const double grid = gridBeats(s.music.grid)/(s.view.mode == NoteView::Source ? 1 : s.music.playbackRate);
    const double bar = barLength(s.raw->meter)->value;
    const auto vertical = [&](double beat,juce::Colour colour) {
        const int x = 44+static_cast<int>(beat*pixelsPerBeat);
        g.setColour(colour); g.drawVerticalLine(x,20.f,static_cast<float>(getHeight()));
        return x;
    };
    // Dense subdivisions become useful after zooming in; avoid a solid field
    // of aliasing lines. Source/processed grids share musical units, not pixels.
    if (grid > 0 && grid*pixelsPerBeat >= 5) {
        const int divisions = std::min(4096,static_cast<int>(std::ceil(length/grid)));
        for (int i = 0; i <= divisions; ++i) if (i*grid <= length) vertical(i*grid,juce::Colour{0xff29333f});
    }
    const int quarterNotes = std::min(4096,static_cast<int>(std::floor(length)));
    for (int beat = 0; beat <= quarterNotes; ++beat) {
        const bool first = beat%static_cast<int>(bar) == 0;
        const int x = vertical(beat,first ? juce::Colour{0xff6a8196} : juce::Colour{0xff374354});
        const int labelBars = std::max(1,static_cast<int>(std::ceil(48/(bar*pixelsPerBeat))));
        if (pixelsPerBeat >= 48 || (first && (beat/static_cast<int>(bar))%labelBars == 0)) {
            g.setColour(juce::Colours::lightgrey);
            const auto label = juce::String(beat/static_cast<int>(bar)+1)+":"+juce::String(beat%static_cast<int>(bar)+1);
            g.drawText(label,x+2,0,46,18,juce::Justification::left);
        }
    }
    const auto draw = [&](const Note& n, bool source, bool overlay) {
        auto bounds = boundsFor(n,source);
        if (!bounds.intersects(g.getClipBounds().toFloat())) return;
        const auto id = source ? n.id : n.id / 4;
        g.setColour(overlay ? juce::Colour{0xff596779}.withAlpha(.45f) : (n.voice == 0 ? juce::Colour{0xff56b7d4} : juce::Colour{0xffd4a85c}));
        g.fillRect(bounds);
        if (contains(id) && !overlay) { g.setColour(juce::Colours::white); g.drawRect(bounds,id == primary_ ? 2.f : 1.f); }
        if (n.confidence < .9) {
            g.setColour(overlay ? juce::Colours::lightgrey : juce::Colours::black);
            constexpr float dash[]{2.f,2.f};
            g.drawDashedLine({bounds.getTopLeft(),bounds.getTopRight()},dash,2);
            g.drawDashedLine({bounds.getBottomLeft(),bounds.getBottomRight()},dash,2);
            g.drawDashedLine({bounds.getTopLeft(),bounds.getBottomLeft()},dash,2);
            g.drawDashedLine({bounds.getTopRight(),bounds.getBottomRight()},dash,2);
        }
        if (!overlay && bounds.getWidth() > 28) {
            juce::String flags = n.confidence < .9 ? "[?] " : "";
            if (locked_.contains(id)) flags += "L";
            if (scale && !scale->containsMidiPitch(n.pitch)) flags += "!";
            g.setColour(juce::Colours::black); g.drawText(flags + juce::String(n.pitch),bounds.toNearestInt(),juce::Justification::centred);
        }
    };
    if (s.view.mode != NoteView::Processed) for (const auto& e : s.edits) draw(e.note,true,s.view.mode == NoteView::Overlay);
    if (s.view.mode != NoteView::Source) for (const auto& n : snapshot_->rendered.clip.notes) draw(n,false,false);
    if (cursor_ > 0) {
        const double beat = cursor_*(s.view.mode == NoteView::Source ? s.music.playbackRate : 1);
        g.setColour(juce::Colours::white.withAlpha(.8f));
        g.drawVerticalLine(44+static_cast<int>(beat/displayedLength()*(getWidth()-44)),20.f,static_cast<float>(getHeight()));
    }
    if (draggable_ && (std::abs(delta_.x) > 1 || std::abs(delta_.y) > 1)) {
        g.setColour(juce::Colours::white.withAlpha(.5f));
        const auto ghost = [&](const Note& note,bool source) {
            if (!contains(source ? note.id : note.id/4)) return;
            auto b = boundsFor(note,source);
            if (resizing_) b.setWidth(std::max(3.f,b.getWidth()+delta_.x)); else b = b.translated(delta_.x,delta_.y);
            g.drawRect(b,2.f);
        };
        if (s.view.mode == NoteView::Source) { for (const auto& e : s.edits) ghost(e.note,true); }
        else for (const auto& n : snapshot_->rendered.clip.notes) ghost(n,false);
    }
    if (lasso_) { g.setColour(juce::Colours::white.withAlpha(.12f)); g.fillRect(lassoBounds_); g.setColour(juce::Colours::white); g.drawRect(lassoBounds_,1.f); }
}
bool PianoRoll::contains(std::uint64_t id) const { return std::binary_search(selectedIds_.begin(),selectedIds_.end(),id); }
void PianoRoll::publishSelection() {
    if (!select || !snapshot_) return;
    const auto selection = snapshot_->session.view.selection();
    if (snapshot_->session.view.selectedId != primary_ || !std::equal(selectedIds_.begin(),selectedIds_.end(),selection.begin(),selection.end())) select(selectedIds_,primary_);
}
void PianoRoll::cancelGesture() { pressed_ = draggable_ = lasso_ = false; delta_ = {}; lassoBounds_ = {}; }
void PianoRoll::mouseMove(const juce::MouseEvent& event) {
    setTooltip({});
    if (!snapshot_ || !snapshot_->session.raw) return;
    const bool source = snapshot_->session.view.mode == NoteView::Source;
    if (event.position.y < 22) {
        const double beat = std::clamp(static_cast<double>(event.position.x-44)/std::max(1,getWidth()-44)*displayedLength(),0.0,displayedLength());
        const double bar = barLength(snapshot_->session.raw->meter)->value;
        const double grid = gridBeats(snapshot_->session.music.grid)/(source ? 1 : snapshot_->session.music.playbackRate);
        setTooltip("Bar "+juce::String(static_cast<int>(beat/bar)+1)+", quarter-note beat "+juce::String(std::fmod(beat,bar)+1,3)
            +" | grid "+juce::String(grid,4)+" quarter notes | "+(source ? "source timing" : "processed timing"));
        return;
    }
    const auto describe = [&](const Note& note) {
        if (!boundsFor(note,source).expanded(0,2).contains(event.position)) return false;
        const auto id = source ? note.id : note.id/4;
        setTooltip((note.confidence < .9 ? juce::String{"[?] Uncertain note. "} : juce::String{})
            +"MIDI "+juce::String(note.pitch)+" | source "+juce::String(id)
            +" | confidence score "+juce::String(note.confidence,2)
            +(note.voice == 0 ? " | editable source root" : " | generated voice; edit its source root")
            +(locked_.contains(id) ? " | Keep pitch locked" : ""));
        return true;
    };
    if (source) { for (const auto& edit : snapshot_->session.edits) if (describe(edit.note)) return; }
    else for (const auto& note : snapshot_->rendered.clip.notes) if (describe(note)) return;
}
void PianoRoll::mouseDown(const juce::MouseEvent& event) {
    grabKeyboardFocus(); cancelGesture();
    if (!snapshot_ || !snapshot_->session.raw) return;
    pressed_ = true;
    const bool source = snapshot_->session.view.mode == NoteView::Source;
    const bool additive = event.mods.isShiftDown() || event.mods.isCommandDown() || event.mods.isCtrlDown();
    const auto hit = [&](const Note& n) {
        auto bounds = boundsFor(n,source).expanded(0,2);
        if (!bounds.contains(event.position)) return false;
        const auto id = source ? n.id : n.id/4;
        if (additive) {
            const auto at = std::lower_bound(selectedIds_.begin(),selectedIds_.end(),id);
            if (at != selectedIds_.end() && *at == id) selectedIds_.erase(at);
            else selectedIds_.insert(at,id);
        } else if (!contains(id)) selectedIds_ = {id};
        primary_ = contains(id) ? id : (selectedIds_.empty() ? 0 : selectedIds_.front());
        resizing_ = bounds.getRight() - event.position.x < 7;
        draggable_ = n.voice == 0 && contains(id);
        repaint(); return true;
    };
    if (source) { for (const auto& e : snapshot_->session.edits) if (hit(e.note)) return; }
    else for (const auto& n : snapshot_->rendered.clip.notes) if (hit(n)) return;
    lasso_ = true; lassoAdditive_ = additive; lassoStart_ = event.position; lassoPrimary_ = primary_;
    lassoBase_ = selectedIds_;
    if (!additive) { selectedIds_.clear(); primary_ = 0; }
    updateLasso(event.position); repaint();
}
void PianoRoll::updateLasso(juce::Point<float> end) {
    lassoBounds_ = {std::min(lassoStart_.x,end.x),std::min(lassoStart_.y,end.y),std::abs(end.x-lassoStart_.x),std::abs(end.y-lassoStart_.y)};
    std::set<std::uint64_t> selection;
    // Rebuild each drag from its initial selection so shrinking the rectangle
    // removes notes again; mouse-path history must not accumulate selections.
    if (lassoAdditive_) selection.insert(lassoBase_.begin(),lassoBase_.end());
    const bool source = snapshot_->session.view.mode == NoteView::Source;
    const auto include = [&](const Note& n) { if (n.voice == 0 && lassoBounds_.intersects(boundsFor(n,source))) selection.insert(source ? n.id : n.id/4); };
    if (source) { for (const auto& e : snapshot_->session.edits) include(e.note); }
    else for (const auto& n : snapshot_->rendered.clip.notes) include(n);
    selectedIds_.assign(selection.begin(),selection.end());
    primary_ = contains(lassoPrimary_) ? lassoPrimary_ : (selectedIds_.empty() ? 0 : selectedIds_.front());
}
void PianoRoll::mouseDrag(const juce::MouseEvent& event) {
    if (lasso_) updateLasso(event.position);
    else if (draggable_) delta_ = event.position-event.mouseDownPosition;
    repaint();
}
void PianoRoll::mouseUp(const juce::MouseEvent&) {
    if (!pressed_ || !snapshot_) return;
    const bool wasDraggable = draggable_, wasResizing = resizing_;
    const auto ids = selectedIds_;
    double beats = static_cast<double>(delta_.x)/std::max(1,getWidth()-44)*displayedLength();
    if (snapshot_->session.view.mode == NoteView::Source) beats /= snapshot_->session.music.playbackRate;
    const float row = static_cast<float>(getHeight()-22) / static_cast<float>(high_ - low_ + 1);
    const int semitones = static_cast<int>(std::lround(-delta_.y / row));
    cancelGesture(); publishSelection();
    if (wasDraggable) {
        if (wasResizing) { if (resize && std::abs(beats) > 1e-6) resize(ids,beats); }
        else if (move && (std::abs(beats) > 1e-6 || semitones != 0)) move(ids,beats,semitones);
    }
    repaint();
}
bool PianoRoll::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::escapeKey && pressed_) {
        if (lasso_) { selectedIds_ = lassoBase_; primary_ = lassoPrimary_; }
        cancelGesture(); repaint(); return true;
    }
    if (!snapshot_) return false;
    const int code = key.getKeyCode();
    if (key.getModifiers().isCommandDown() && (code == 'A' || code == 'a')) {
        selectedIds_.clear();
        if (snapshot_->session.view.mode == NoteView::Source) for (const auto& e : snapshot_->session.edits) selectedIds_.push_back(e.note.id);
        else for (const auto& n : snapshot_->rendered.clip.notes) if (n.voice == 0) selectedIds_.push_back(n.id/4);
        std::sort(selectedIds_.begin(),selectedIds_.end());
        selectedIds_.erase(std::unique(selectedIds_.begin(),selectedIds_.end()),selectedIds_.end());
        primary_ = selectedIds_.empty() ? 0 : selectedIds_.front(); publishSelection(); repaint(); return true;
    }
    if (selectedIds_.empty()) return false;
    const auto ids = selectedIds_;
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) { if (remove) remove(ids); return true; }
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) { if (move) move(ids,0,code == juce::KeyPress::upKey ? 1 : -1); return true; }
    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
        const double step = gridBeats(snapshot_->session.music.grid) / snapshot_->session.music.playbackRate / (key.getModifiers().isShiftDown() ? 4 : 1);
        if (move) move(ids,code == juce::KeyPress::leftKey ? -step : step,0); return true;
    }
    return false;
}
}
