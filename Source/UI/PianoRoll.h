#pragma once
#include "State/CompositionWorker.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <cmath>
#include <set>
namespace voice_midi {
class PianoRoll final : public juce::Component, public juce::SettableTooltipClient {
public:
    using NoteIds = std::vector<std::uint64_t>;
    PianoRoll();
    void setSnapshot(std::shared_ptr<const PreparedComposition>);
    void setCursor(double beat) { if (std::abs(cursor_-beat) > 1e-5) { cursor_ = beat; repaint(); } }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { setTooltip({}); }
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    std::function<void(const NoteIds&,std::uint64_t)> select;
    std::function<void(const NoteIds&,double,int)> move;
    std::function<void(const NoteIds&,double)> resize;
    std::function<void(const NoteIds&)> remove;
private:
    void paintScene(juce::Graphics&);
    juce::Rectangle<float> boundsFor(const Note&, bool source) const;
    double displayedLength() const;
    std::shared_ptr<const PreparedComposition> snapshot_;
    bool contains(std::uint64_t) const;
    void publishSelection();
    void cancelGesture();
    void updateLasso(juce::Point<float>);
    NoteIds selectedIds_, lassoBase_;
    std::uint64_t primary_{}, lassoPrimary_{};
    bool resizing_{}, draggable_{}, lasso_{}, pressed_{}, lassoAdditive_{};
    juce::Point<float> lassoStart_;
    juce::Rectangle<float> lassoBounds_;
    juce::Point<float> delta_;
    double cursor_{};
    int low_{36}, high_{96};
    std::set<std::uint64_t> locked_;
};
}
