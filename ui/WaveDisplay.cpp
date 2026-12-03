#include "WaveDisplay.h"
#include "../PluginProcessor.h"
#include <algorithm>
#include <cmath>
WaveDisplay::WaveDisplay(SkellGlitchAudioProcessor& p) : processor(p) {
    setName("LIVE_WAVE_DISPLAY");
    for (std::size_t i=0;i<stepStates.size();++i)
        stepStates[i]=processor.apvts.getRawParameterValue("step"+juce::String(static_cast<int>(i)+1)+"_state");
    startTimerHz(45);
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
    setTooltip("Waveform: drag to paint steps; Alt+click cycles the step state; scroll to zoom");
}
void WaveDisplay::timerCallback() {
    if (!isShowing()) return;
    const bool powered=processor.apvts.getRawParameterValue("power")->load()>=.5f;
    bool changed=powered!=lastPowered;
    lastPowered=powered;
    if (!powered) { if (changed) repaint(); return; }
    const auto flip=processor.flipCounter.load(std::memory_order_relaxed);
    const int reverse=processor.displayReverse.load(std::memory_order_relaxed);
    const int step=processor.displayStep.load(std::memory_order_relaxed);
    const float phase=processor.displayPhase.load(std::memory_order_relaxed);
    const bool playing=processor.displayTransport.load(std::memory_order_relaxed)!=0;
    changed=changed || flip!=lastFlip || reverse!=lastReverse || step!=lastStep || playing!=lastPlaying
        || (playing && std::abs(phase-lastPhase)>=.002f);
    lastFlip=flip; lastReverse=reverse; lastStep=step; lastPlaying=playing;
    if (changed) lastPhase=phase;
    // Gate-only input may publish captured samples without a reverse flip.
    for (std::size_t i=0;i<lastPeaks.size();++i) {
        const auto v=processor.waveform[i].load(std::memory_order_relaxed);
        if (v!=lastPeaks[i]) { changed=true; lastPeaks[i]=v; }
    }
    const int mode=static_cast<int>(processor.apvts.getRawParameterValue("mode")->load());
    const int count=std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()),1,32);
    changed=changed || mode!=lastMode || count!=lastCount;
    lastMode=mode; lastCount=count;
    if (mode!=0) for (int i=0;i<count;++i) {
        const auto idx=static_cast<std::size_t>(i);
        const int state=static_cast<int>(stepStates[idx]->load(std::memory_order_relaxed));
        if (state!=lastStates[idx]) { changed=true; lastStates[idx]=state; }
    }
    if (changed) repaint();
}
void WaveDisplay::paintBezel(juce::Graphics& g) const {
    using namespace skell::theme;
    const auto bounds=getLocalBounds().toFloat().reduced(2.f);
    const auto inside=bounds.reduced(4.f);
    // Deep inset glass panel: the outer bezel is machined metal, but the
    // display itself stays nearly black instead of the old washed-out gray.
    const bool black = matteBlack();
    g.setColour(juce::Colours::black.withAlpha(.69f));
    g.fillRoundedRectangle(bounds.translated(0, 4.0f), 18.f);
    if (black) {
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff809b84), bounds.getX(),bounds.getY(),
            juce::Colour(0xff203524),bounds.getRight(),bounds.getBottom(),false));
        g.fillRoundedRectangle(bounds,18.f);
        g.setColour(juce::Colour(0xff070f08));
        g.fillRoundedRectangle(bounds.reduced(3.f),16.f);
        const auto glass=inside.reduced(2.2f);
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff07100b),glass.getCentreX(),glass.getY(),
            juce::Colour(0xff0c1d13),glass.getCentreX(),glass.getBottom(),false));
        g.fillRoundedRectangle(glass,12.f);
        // Shallow upper glass reflection, confined to the bezel interior.
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffb3c8b6).withAlpha(.065f),
            glass.getCentreX(),glass.getY()+2.f,juce::Colours::transparentBlack,
            glass.getCentreX(),glass.getY()+62.f,false));
        g.fillRoundedRectangle(glass.reduced(2.f),10.f);
        g.setColour(colour(neon).withAlpha(.48f));
        g.drawRoundedRectangle(glass.reduced(.7f),12.f,1.2f);
        g.setColour(colour(neon).withAlpha(.07f));
        g.drawRoundedRectangle(glass.reduced(2.f),10.f,3.f);
        g.setColour(juce::Colours::white.withAlpha(.35f));
        g.drawRoundedRectangle(bounds.reduced(1.f),17.f,.8f);
        g.setColour(juce::Colours::white.withAlpha(.09f));
        g.drawLine(glass.getX()+22.f,glass.getY()+3.f,
                   glass.getRight()-22.f,glass.getY()+3.f,1.f);
    } else {
        g.setGradientFill(juce::ColourGradient(colour(tile).brighter(.30f),
            bounds.getX(),bounds.getY(),colour(border).darker(.15f),
            bounds.getRight(),bounds.getBottom(),false));
        g.fillRoundedRectangle(bounds,18.f);
        g.setGradientFill(juce::ColourGradient(colour(deep).darker(.12f),
            inside.getCentreX(),inside.getY(),colour(deep).brighter(.18f),
            inside.getCentreX(),inside.getBottom(),false));
        g.fillRoundedRectangle(inside,14.f);
        g.setColour(colour(border).withAlpha(.6f));
        g.drawRoundedRectangle(inside.reduced(.5f),14.f,1.f);
    }
    g.setColour(juce::Colours::black.withAlpha(.40f));
    g.drawRoundedRectangle(inside.reduced(4.f),10.f,.9f);
}
void WaveDisplay::paint(juce::Graphics& g) {
    using namespace skell::theme;
    const auto inside=getLocalBounds().toFloat().reduced(6.f);
    const bool black=matteBlack();
    const float scale=std::clamp(juce::Component::getApproximateScaleFactorForComponent(this),1.f,2.f);
    const int bw=std::max(1,juce::roundToInt(static_cast<float>(getWidth())*scale));
    const int bh=std::max(1,juce::roundToInt(static_cast<float>(getHeight())*scale));
    const int skinKey=static_cast<int>(skin());
    // Cache the static glass only, not the live signal or state.
    if (!bezel.isValid() || bezel.getWidth()!=bw || bezel.getHeight()!=bh || bezelSkin!=skinKey || bezelScale!=scale) {
        bezel=juce::Image(juce::Image::ARGB,bw,bh,true,juce::SoftwareImageType{});
        juce::Graphics bg(bezel);
        bg.addTransform(juce::AffineTransform::scale(scale));
        paintBezel(bg);
        bezelSkin=skinKey; bezelScale=scale;
    }
    g.drawImage(bezel,getLocalBounds().toFloat());
    if (processor.apvts.getRawParameterValue("power")->load()<.5f) {
        // Powered-down glass: no stale waveform, fake playhead or animation.
        g.setColour(colour(background).darker(.4f));
        g.fillRoundedRectangle(inside.reduced(2.f),12.f);
        g.setFont(regular(15.f));
        g.setColour(colour(gray));
        g.drawText("BYPASSED",getLocalBounds(),juce::Justification::centred);
        return;
    }
    for (int beat=1; beat<8; ++beat) {
        const float x=float(skell::theme::waveInset)+(getWidth()-2.f*skell::theme::waveInset)*beat/8.f;
        g.setColour(black ? colour(neon).withAlpha(beat%2==0?.105f:.045f)
                          : colour(border).withAlpha(.60f));
        g.drawLine(x,31.f,x,getHeight()-24.f,.85f);
    }
    const auto rawPhase=processor.displayPhase.load(std::memory_order_relaxed);
    const float phase=std::isfinite(rawPhase)?std::clamp(rawPhase,0.f,1.f):0.f;
    const bool playing=processor.displayTransport.load(std::memory_order_relaxed)!=0;
    const bool reverse=processor.displayReverse.load(std::memory_order_relaxed)!=0;
    const float playPosition=(reverse?1.f-phase:phase)*zoom;
    const bool showPlayhead=playing && playPosition<=1.f;
    const float playX=float(waveInset)+(static_cast<float>(getWidth())-2.f*waveInset)*std::clamp(playPosition,0.f,1.f);
    bool hasWaveform=false;
    for (const auto& peak:processor.waveform)
        if (peak.load(std::memory_order_relaxed)>.001f) { hasWaveform=true;break; }
    const int visible=std::max(1,static_cast<int>(160/zoom));
    if (hasWaveform) {
        g.setColour(colour(dim).withAlpha(.25f));
        g.drawLine(float(waveInset),getHeight()*.5f,getWidth()-float(waveInset),getHeight()*.5f,.65f);
        for(int bar=0;bar<160;++bar) {
            const auto src=static_cast<size_t>(std::clamp(static_cast<int>(bar*visible/160),0,159));
            const auto index=reverse?159-src:src;
            const float peak=processor.waveform[index].load(std::memory_order_relaxed);
            // Perceptual peak height retains dynamic detail without the old
            // hard visual ceiling at approximately -10.6 dBFS.
            const float amplitude=std::sqrt(std::isfinite(peak)?std::clamp(peak,0.f,1.f):0.f);
            const float x=float(skell::theme::waveInset)+bar*(getWidth()-2.f*skell::theme::waveInset)/160.f;
            const float h=std::max(1.3f,amplitude*(getHeight()-70.f)*.5f);
            const bool played=!playing || (reverse?x>=playX:x<=playX);
            g.setColour(colour(played?neon:dim).withAlpha(played?.89f:.58f));
            g.fillRoundedRectangle(x,getHeight()*.50f-h,2.f,h*2.f,1.f);
            if (played && h>4.f) {
                g.setColour(colour(neon).brighter(.22f).withAlpha(.55f));
                g.drawLine(x+.7f,getHeight()*.50f-h,x+.7f,getHeight()*.50f-h+std::min(h*.3f,3.f),.7f);
            }
        }
        if (showPlayhead) {
            g.setColour(colour(neon).withAlpha(.16f));
            g.drawLine(playX,31.f,playX,static_cast<float>(getHeight())-23.f,4.f);
            g.setColour(colour(neon));
            g.drawLine(playX,31.f,playX,static_cast<float>(getHeight())-23.f,1.5f);
            juce::Path needle;
            needle.addTriangle(playX-3.5f,29.f,playX+3.5f,29.f,playX,34.f);
            g.fillPath(needle);
        }
    } else {
        // Stable idle display: no timer-driven decorative repaint.
        g.setColour(colour(bone).withAlpha(.90f));
        g.setFont(regular(15.0f));
        g.drawText("WAITING FOR INPUT",getLocalBounds().reduced(26),
                   juce::Justification::centred);
        g.setColour(colour(neon).withAlpha(.22f));
        const float centre = getWidth()*.5f;
        g.drawLine(centre-35.f,getHeight()*.50f+24.f,centre+35.f,
                   getHeight()*.50f+24.f,1.35f);
    }
    const int mode=static_cast<int>(processor.apvts.getRawParameterValue("mode")->load());
    if(mode!=0) {
        const int count=std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()),1,32);
        for(int i=0;i<count;++i) {
            const auto* p=stepStates[static_cast<std::size_t>(i)];
            if(p && p->load()<.5f) {
                const float x=float(skell::theme::waveInset)+(getWidth()-2.f*skell::theme::waveInset)*i/count;
                g.setColour(colour(dim).withAlpha(.13f));
                g.fillRect(x,31.f,(getWidth()-2.f*skell::theme::waveInset)/count,static_cast<float>(getHeight()-55));
            }
        }
    }
    g.setColour(colour(bone));
    g.setFont(mono(12.8f));
    g.drawText("LIVE SLICE  /  "+juce::String(juce::roundToInt(zoom*100.f))+"%",17,9,175,18,juce::Justification::centredLeft);
    const juce::String stateText=playing?"PLAYING":hasWaveform?"CAPTURED":"STANDBY";
    g.setColour(colour(playing?neon:gray).withAlpha(.85f));
    g.setFont(mono(10.5f));
    g.drawText(stateText,getWidth()/2-53,9,106,18,juce::Justification::centred);
    g.setFont(mono(12.8f));
    if(reverse) {
        g.setColour(colour(magenta));
        g.drawText("REVERSE",getWidth()-120,9,84,18,juce::Justification::centredRight);
        juce::Path arrow;
        arrow.startNewSubPath(getWidth()-24.f,12.f);
        arrow.lineTo(getWidth()-33.f,18.f);arrow.lineTo(getWidth()-24.f,24.f);
        g.strokePath(arrow,juce::PathStrokeType(1.6f));
    }
}
void WaveDisplay::editAt(const juce::MouseEvent& e) {
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const int index = std::clamp(static_cast<int>((e.position.x - float(skell::theme::waveInset)) / (getWidth() - 2.f*skell::theme::waveInset) * steps), 0, steps - 1);
    if (index == lastEdited) return;
    lastEdited = index;
    const auto key = "step" + juce::String(index + 1) + "_state";
    if (auto* p = processor.apvts.getParameter(key)) {
        const float original = processor.apvts.getRawParameterValue(key)->load();
        const int next = e.mods.isAltDown() ? (static_cast<int>(original) + 1) % 4 : (paintOn ? 1 : 0);
        p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(next))); p->endChangeGesture();
    }
}
void WaveDisplay::mouseDown(const juce::MouseEvent& e) {
    lastEdited = -1;
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const int idx = std::clamp(static_cast<int>((e.position.x - float(skell::theme::waveInset)) / (getWidth() - 2.f*skell::theme::waveInset) * steps), 0, steps - 1);
    const auto key = "step" + juce::String(idx + 1) + "_state";
    paintOn = processor.apvts.getRawParameterValue(key)->load() < .5f;
    editAt(e);
}
void WaveDisplay::mouseDrag(const juce::MouseEvent& e) { editAt(e); }
void WaveDisplay::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& d) {
    zoom = std::clamp(zoom + d.deltaY * .7f, 1.f, 4.f); repaint();
}
