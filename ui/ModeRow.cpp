#include "ModeRow.h"
#include "../PluginProcessor.h"
ModeRow::ModeRow(SkellGlitchAudioProcessor& p, juce::TextButton& syncControl)
    : processor(p), sync(syncControl),
      modes{EffectButton("REVERSE"), EffectButton("GATE"), EffectButton("GLITCH")} {
    addAndMakeVisible(sync);
    sync.setTooltip("Follow the host tempo for loop and gate timing.");
    for (int i = 0; i < 3; ++i) {
        auto& button=modes[static_cast<size_t>(i)];
        addAndMakeVisible(button);
        button.setTooltip("Click to solo; right-click or Shift-click to add. GLITCH uses Skell Beat (native rack, 47 samples).");
        button.onClick=[this,i] { selectEffect(i,juce::ModifierKeys::getCurrentModifiers().isShiftDown()); };
        button.onAdd=[this,i] { selectEffect(i,true); };
    }
    freeze.setName("PERFORMANCE_FREEZE");
    freeze.setTooltip("Hold the captured slice until Freeze is switched off");
    freeze.setClickingTogglesState(true);
    addAndMakeVisible(freeze);
    freezeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.apvts, "freeze", freeze);
    timerCallback(); // Correct active mode on first paint.
    startTimerHz(20);
}
void ModeRow::selectEffect(int index, bool add) {
    if (index<0 || index>2) return;
    auto get=[&](const char* id){return processor.apvts.getRawParameterValue(id)->load();};
    auto set=[&](const char* id,float value) {
        if(auto* p=processor.apvts.getParameter(id)) {
            p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(value)); p->endChangeGesture();
        }
    };
    processor.undo.beginNewTransaction("Select effect");
    if(index==2) {
        set("nativeRack",1.f);
        if(get("glitchMix")<=0.f) set("glitchMix",100.f);
        if(!add) { set("legacyEnabled",0.f); set("nativeFilterMix",0.f); }
    } else {
        const int current=static_cast<int>(get("mode"));
        const bool legacy=get("legacyEnabled")>=.5f;
        set("mode",static_cast<float>(add&&legacy&&(current==2||current!=index)?2:index));
        set("legacyEnabled",1.f);
        if(!add) {set("glitchMix",0.f);set("nativeFilterMix",0.f);}
        // Keep rack PDC stable while switching effects.
    }
    timerCallback();
}
void ModeRow::resized() {
    constexpr int gap = 11, count = 5, w = 92;
    const int start = (getWidth() - (count*w+(count-1)*gap))/2;
    sync.setBounds(start, 5, w, 29);
    for (int i=0; i<3; ++i)
        modes[static_cast<size_t>(i)].setBounds(start+(i+1)*(w+gap),5,w,29);
    freeze.setBounds(start+4*(w+gap),5,w,29);
}
void ModeRow::paint(juce::Graphics&) {}
void ModeRow::timerCallback() {
    const int mode = static_cast<int>(processor.apvts.getRawParameterValue("mode")->load());
    const bool legacy=processor.apvts.getRawParameterValue("legacyEnabled")->load()>=.5f;
    const bool glitch=processor.apvts.getRawParameterValue("nativeRack")->load()>=.5f && processor.apvts.getRawParameterValue("glitchMix")->load()>0.f;
    const int mask=(legacy?(mode==2?3:1<<mode):0)|(glitch?4:0);
    if(mask==displayedMode) return;
    displayedMode=mask;
    for(int i=0;i<3;++i) modes[static_cast<size_t>(i)].setToggleState((mask&(1<<i))!=0,juce::dontSendNotification);
}
