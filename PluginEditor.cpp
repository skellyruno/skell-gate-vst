#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <array>
#include <cmath>
#include <cstring>

namespace {
class Backplate final : public juce::Component {
public:
    Backplate() { setName("GLITCH_STATIC_BACKPLATE"); setInterceptsMouseClicks(false, false); }
    void paint(juce::Graphics& g) override {
        // Reuse the deterministic chassis raster across editor lifecycles.
        // Keep the same physical pixel transform as JUCE's component cache.
        // The shared cache is message-thread-only and is never accessed by DSP.
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto bounds = getLocalBounds() * scale;
        const auto skin = static_cast<int>(skell::theme::skin());
        if (bounds.isEmpty() || !std::isfinite(scale) || scale <= 0.f) return;
        if (!cached.isValid() || cachedScale != scale || cachedSkin != skin || cached.getBounds() != bounds) {
            // Cache only standard sizes (including common HiDPI multiples).
            // Continuous resizing keeps only the editor's current raster.
            bool standard = false;
            for (const float base : { .5f, .6675f, 1.f, 1.25f })
                for (const float dpi : { 1.f, 1.25f, 1.5f, 2.f })
                    standard |= std::abs(scale - base * dpi) < .001f;
            std::uint32_t bits = 0;
            static_assert(sizeof(bits) == sizeof(scale));
            std::memcpy(&bits, &scale, sizeof(bits));
            const auto key = juce::String("SkellGlitch.backplate.v1.") + juce::String(skin)
                + "." + juce::String(bounds.getWidth()) + "." + juce::String(bounds.getHeight())
                + "." + juce::String(static_cast<juce::int64>(bits));
            const auto hash = key.hashCode64();
            cached = standard && scale <= 2.f ? juce::ImageCache::getFromHashCode(hash) : juce::Image{};
            if (!cached.isValid()) {
                cached = juce::Image(juce::Image::ARGB, bounds.getWidth(), bounds.getHeight(), true,
                                     juce::SoftwareImageType{});
                {
                    juce::Graphics raster(cached);
                    raster.addTransform(juce::AffineTransform::scale(scale));
                    paintMaterial(raster);
                }
                if (standard && scale <= 2.f) juce::ImageCache::addImageToCache(cached, hash);
            }
            cachedSkin = skin;
            cachedScale = scale;
        }
        g.setColour(juce::Colours::black.withAlpha(getAlpha()));
        g.drawImageTransformed(cached, juce::AffineTransform::scale(
            float(getWidth()) / float(bounds.getWidth()), float(getHeight()) / float(bounds.getHeight())), false);
    }
private:
    juce::Image cached;
    int cachedSkin = -1;
    float cachedScale = 0.f;
    void paintMaterial(juce::Graphics& g) {
        using namespace skell::theme;
        const bool ivory = skell::theme::ivory();
        const bool black = skell::theme::matteBlack();
        const auto base = colour(background);
        const auto upper = ivory ? juce::Colour(0xffe9d8c1)
                           : black ? juce::Colour(0xff0d100e) : base.brighter(.12f);
        const auto lower = ivory ? juce::Colour(0xffc8b094)
                           : black ? juce::Colour(0xff030403) : base.darker(.12f);
        g.setGradientFill(juce::ColourGradient(upper,100.f,55.f,lower,870.f,720.f,false));
        g.fillAll();
        // Side and lower vignette reproduce the reference's patinated champagne
        // metal without a bitmap overlay that would hide interactive controls.
        if (ivory || black) {
            g.setGradientFill(juce::ColourGradient(
                juce::Colours::black.withAlpha(ivory ? .075f : .07f),0.f,320.f,
                juce::Colours::black.withAlpha(0.f),480.f,320.f,false));
            g.fillAll();
            g.setGradientFill(juce::ColourGradient(
                juce::Colours::black.withAlpha(0.f),0.f,310.f,
                juce::Colours::black.withAlpha(ivory ? .048f : .15f),0.f,708.f,false));
            g.fillAll();
        }
        // Reproducible horizontal brush strokes: cached offscreen by JUCE,
        // not an expensive texture allocation in the audio process.
        if (ivory || black) {
            juce::uint32 seed=0x1af0405u;
            for(int i=0;i<2200;++i) {
                seed ^= seed<<13; seed ^= seed>>17; seed ^= seed<<5;
                const float x=static_cast<float>(seed%960);
                seed ^= seed<<13; seed ^= seed>>17; seed ^= seed<<5;
                const float y=static_cast<float>(seed%720);
                seed ^= seed<<13; seed ^= seed>>17; seed ^= seed<<5;
                const float len=5.f+static_cast<float>(seed%78);
                g.setColour(((seed&1u)?juce::Colours::white:juce::Colours::black)
                             .withAlpha((black ? .013f : .018f)+static_cast<float>(seed%5u)*(black ? .004f : .005f)));
                g.drawLine(x,y,std::min(955.f,x+len),y,.43f);
            }
        }
        // Chipped graphite paint and directional scratches are all drawn on
        // the cached chassis layer. No bitmap, allocation or rendering from
        // processBlock(), and the scratches remain subtle at the 50% UI size.
        if (black) {
            juce::uint32 grit=0x9f7c4b2du;
            const auto step=[&]() -> juce::uint32 {
                grit ^= grit << 13; grit ^= grit >> 17; grit ^= grit << 5;
                return grit;
            };
            for (int i=0;i<120;++i) {
                const float x=14.f + static_cast<float>(step()%920u);
                const float y=85.f + static_cast<float>(step()%604u);
                const float length=4.f+static_cast<float>(step()%76u);
                const float slope=(static_cast<int>(step()%19u)-9)*.27f;
                const bool metallic=(step()%7u)<2u;
                g.setColour((metallic ? juce::Colour(0xff8ba28c)
                                      : juce::Colours::black)
                                      .withAlpha(metallic ? .032f : .060f));
                g.drawLine(x,y,std::min(943.f,x+length),y+slope,metallic?.52f:.7f);
            }
            // Exposed steel is concentrated on the outer edges and corners,
            // rather than covering the whole plate with distracting grime.
            for (int i=0;i<165;++i) {
                const float along=8.f+static_cast<float>(step()%940u);
                const float jitter=static_cast<float>(step()%14u);
                const bool nearBottom=(step()&1u)!=0;
                const float y=nearBottom ? 700.f-jitter : 63.f+jitter;
                const float len=1.5f+static_cast<float>(step()%17u);
                g.setColour(juce::Colour(0xff8eaa8e).withAlpha(.06f+float(step()%4u)*.021f));
                g.drawLine(along,y,std::min(951.f,along+len),y-.8f,.75f);
            }
            // Edge wear is directional, with occasional exposed brushed
            // metal. This is a small, deterministic paint-only detail rather
            // than a moving/noisy shader over the interactive controls.
            for (int i = 0; i < 42; ++i) {
                const bool right = (step() & 1u) != 0;
                const float x = right ? 782.f + float(step() % 146u)
                                      : 25.f + float(step() % 151u);
                const float y = 170.f + float(step() % 505u);
                const float len = 8.f + float(step() % 39u);
                const float dy = -3.f - float(step() % 13u);
                const auto metal = juce::Colour(0xff769d78);
                g.setColour(metal.withAlpha(.035f + float(step() % 4u)*.011f));
                g.drawLine(x,y,std::min(948.f,x+len),y+dy,.55f);
            }
            for (int i = 0; i < 24; ++i) {
                const float x = 140.f + float(step() % 680u);
                const float y = 677.f + float(step() % 23u);
                const float len = 8.f + float(step() % 62u);
                g.setColour(juce::Colour(0xff91aa88)
                    .withAlpha(.035f + float(step()%3u)*.013f));
                g.drawLine(x,y,std::min(943.f,x+len),y-2.0f,.7f);
            }
            // Engraved status lane, subtle seam and restrained accent.
            const juce::Rectangle<float> status(240.f,650.f,480.f,32.f);
            g.setColour(juce::Colour(0xff0b100d));
            g.fillRoundedRectangle(status,6.f);
            g.setColour(colour(border).withAlpha(.40f));
            g.drawRoundedRectangle(status.reduced(.5f),6.f,.75f);
            g.setColour(colour(neon).withAlpha(.24f));
            g.drawLine(408.f,699.f,552.f,699.f,.8f);
            // Small, flush six-sided socket fasteners. The old bright X
            // heads overlapped the loop buttons, so mount these below the
            // loop section and in the free lower chassis margins.
            for (const auto& loc : {juce::Point<float>{17.f,65.f},
                                    juce::Point<float>{943.f,65.f},
                                    juce::Point<float>{17.f,697.f},
                                    juce::Point<float>{943.f,697.f}}) {
                constexpr float headR = 5.25f;
                g.setColour(juce::Colours::black.withAlpha(.71f));
                g.fillEllipse(loc.x-headR-1.f,loc.y-headR,2.f*(headR+1.f),2.f*(headR+1.f));
                g.setGradientFill(juce::ColourGradient(
                    juce::Colour(0xff728171),loc.x-headR,loc.y-headR,
                    juce::Colour(0xff1c291e),loc.x+headR,loc.y+headR,false));
                g.fillEllipse(loc.x-headR,loc.y-headR,headR*2.f,headR*2.f);
                g.setColour(juce::Colour(0xffa2b4a2).withAlpha(.41f));
                g.drawEllipse(loc.x-headR+.7f,loc.y-headR+.7f,
                              (headR-.7f)*2.f,(headR-.7f)*2.f,.65f);
                juce::Path socket;
                for(int n=0;n<6;++n) {
                    const float angle=juce::MathConstants<float>::twoPi*n/6.f+
                                      juce::MathConstants<float>::pi/6.f;
                    const float x=loc.x+2.55f*std::cos(angle);
                    const float y=loc.y+2.55f*std::sin(angle);
                    if(n==0) socket.startNewSubPath(x,y);
                    else socket.lineTo(x,y);
                }
                socket.closeSubPath();
                g.setColour(juce::Colour(0xff080d08));
                g.fillPath(socket);
                g.setColour(juce::Colour(0xff91a591).withAlpha(.67f));
                g.strokePath(socket,juce::PathStrokeType(.68f));
                g.setColour(juce::Colour(0xff425c45).withAlpha(.62f));
                g.fillEllipse(loc.x-1.f,loc.y-1.f,2.f,2.f);
            }
        }
        auto frame=juce::Rectangle<float>(2,2,956,716);
        g.setColour(juce::Colours::black.withAlpha(.62f));
        g.drawRoundedRectangle(frame,23.f,3.f);
        g.setColour(black ? juce::Colour(0xff687e69) : colour(border).brighter(.22f));
        g.drawRoundedRectangle(frame.reduced(2.f),21.f,2.f);
        g.setColour(juce::Colours::white.withAlpha(ivory ? .62f : black ? .20f : .18f));
        g.drawRoundedRectangle(frame.reduced(4.f),19.f,1.f);
        g.setColour(juce::Colours::black.withAlpha(.18f));
        g.drawRoundedRectangle(frame.reduced(5.5f),18.f,1.f);
        // Continuous thin engraved section rules.
        g.setColour(colour(border).withAlpha(.47f));
        g.drawLine(168,139,431,139,.85f);
        g.drawLine(535,139,792,139,.85f);
        g.drawLine(208,645,752,645,1.1f);
        g.setColour(juce::Colours::white.withAlpha(ivory ? .35f : .11f));
        g.drawLine(208,646,752,646,.75f);
        g.setFont(regular(14));
        g.setColour(colour(gray));
        g.drawText("LOOP LENGTH",425,120,110,24,juce::Justification::centred);
        // Captions follow the actual rotary bounds, including future moves.
        g.setFont(display(15.f));
        const auto caption = [&](const juce::String& label, juce::Rectangle<int> dial) {
            g.setColour(colour(gray));
            g.drawText(label, dial.getCentreX()-50, dial.getBottom()+3,
                       100, 23, juce::Justification::centred);
            const juce::Rectangle<float> valueSeat(static_cast<float>(dial.getCentreX()-42),
                static_cast<float>(dial.getBottom()+29),84.f,20.f);
            g.setColour(colour(tile).darker(.34f));
            g.fillRoundedRectangle(valueSeat,4.f);
            g.setColour(colour(border).withAlpha(.38f));
            g.drawRoundedRectangle(valueSeat.reduced(.5f),4.f,.7f);
        };
        caption("FADE IN", fadeInDial);
        caption("FADE OUT", fadeOutDial);
        caption("SMOOTH", smoothDial);
        caption("MIX", mixDial);
        // The version is engraved alongside the brand in the header.
    }
};

class MomentaryButton final : public juce::TextButton {
public:
    MomentaryButton(juce::AudioProcessorValueTreeState& state, juce::String id, juce::String label)
       : juce::TextButton(label), apvts(state), name(std::move(id)) {}
    void mouseDown(const juce::MouseEvent& e) override { set(1.f, true); juce::TextButton::mouseDown(e); }
    void mouseUp(const juce::MouseEvent& e) override { set(0.f, false); juce::TextButton::mouseUp(e); }
private:
    void set(float v, bool begin) {
        if (auto* p = apvts.getParameter(name)) {
            if (begin) p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(v));
            if (!begin) p->endChangeGesture();
        }
    }
    juce::AudioProcessorValueTreeState& apvts;
    juce::String name;
};
}

class SettingsPanel final : public juce::Component {
public:
    SettingsPanel(SkellGlitchAudioProcessor& p, std::function<void(int)> sizeCallback) : processor(p), resizeEditor(std::move(sizeCallback)),
        trigger(p.apvts, "trigger", "TRIGGER") {
        setAlwaysOnTop(true);
        setVisible(false);
        addAndMakeVisible(close);
        close.setButtonText("X"); close.onClick = [this] { setVisible(false); };
        for (auto param : {"chaos", "reversePitch", "gateAttack", "gateRelease", "gateSwing", "loopMs", "gateSteps"}) {
            auto slider = std::make_unique<juce::Slider>();
            slider->setSliderStyle(juce::Slider::LinearHorizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 19);
            slider->setDoubleClickReturnValue(true, p.apvts.getParameter(param)->convertFrom0to1(p.apvts.getParameter(param)->getDefaultValue()));
            const juce::String key(param);
            const juce::String label=key=="reversePitch"?"PITCH (st)"
                :key=="gateAttack"?"ATTACK (ms)"
                :key=="gateRelease"?"RELEASE (ms)"
                :key=="gateSwing"?"SWING (%)"
                :key=="loopMs"?"FREE LENGTH (ms)"
                :key=="gateSteps"?"STEP COUNT":"CHAOS (%)";
            labels.add(label);
            slider->setName("SETTING_"+key.toUpperCase());
            addAndMakeVisible(*slider);
            sliderAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, param, *slider));
            // APVTS attachments install their own text mapping. Apply the
            // readable whole-number formatter *after* attachment creation,
            // without quantising the actual automatable parameter.
            slider->setNumDecimalPlacesToDisplay(0);
            slider->textFromValueFunction=[](double v) {
                return juce::String(juce::roundToInt(v));
            };
            // The JUCE Label retains its previous string when the value is
            // unchanged. Refresh it explicitly after replacing the formatter.
            slider->updateText();
            sliders.push_back(std::move(slider));
        }
        addCombo("triggerSource", {"Auto", "MIDI", "Sidechain", "Manual"});
        addCombo("latencyMode", {"Live (0 delay)", "Aligned (PDC)"});
        addCombo("gateCurve", {"Linear", "Exponential", "S-Curve"});
        // Advanced rhythm/style controls remain automatable and are now
        // housed here, never deleted or silently disconnected.
        addCombo("reverseStyle", {"Classic", "Tape", "Ping-Pong", "Stutter"});
        addCombo("gateRate", {"1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T"});
        for (const auto& param : {"seedLock", "deltaListen"}) {
            auto t = std::make_unique<juce::TextButton>(juce::String(param)=="seedLock"?"LOCK RANDOM SEED":"LISTEN TO DIFFERENCE");
            t->setClickingTogglesState(true);
            addAndMakeVisible(*t);
            toggleAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, param, *t));
            toggles.push_back(std::move(t));
        }
        addAndMakeVisible(trigger);
        manualCopy.setButtonText("GATE BEFORE REVERSE");
        manualCopy.setClickingTogglesState(true);
        manualCopy.setToggleState(p.gateFirst.load(), juce::dontSendNotification);
        manualCopy.onClick = [this] { processor.gateFirst.store(manualCopy.getToggleState()); };
        addAndMakeVisible(manualCopy);
        jitter.setButtonText("TITLE GLITCH");
        jitter.setClickingTogglesState(true);
        jitter.setToggleState(p.titleJitter.load(), juce::dontSendNotification);
        jitter.onClick = [this] { processor.titleJitter.store(jitter.getToggleState()); };
        addAndMakeVisible(jitter);
        size.addItemList({"XS - 50%", "S - 67%", "M - 100%", "L - 125%"}, 1);
        size.setSelectedId(p.getSavedSize() + 1, juce::dontSendNotification);
        size.onChange = [this] { if (size.getSelectedId() > 0) resizeEditor(size.getSelectedId() - 1); };
        addAndMakeVisible(size);
        randomSeed.setButtonText("NEW SEED");
        randomSeed.onClick = [this] {
            if (auto* p = processor.apvts.getParameter("seed")) {
                const int old = static_cast<int>(processor.apvts.getRawParameterValue("seed")->load());
                const int next = (old * 1664525LL + 1013904223LL) % 1000001;
                p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(next))); p->endChangeGesture();
            }
        };
        addAndMakeVisible(randomSeed);
        // Basic settings expose the existing working band processor, not
        // the still-unintegrated native Love Philter engine.
        for (auto id : {"bandLow","bandHigh"}) {
            auto slider=std::make_unique<juce::Slider>();
            slider->setName(juce::String(id).toUpperCase());
            slider->setSliderStyle(juce::Slider::LinearHorizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,64,22);
            addAndMakeVisible(*slider);
            filterAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,id,*slider));
            slider->setNumDecimalPlacesToDisplay(0);
            slider->textFromValueFunction=[](double v) { return juce::String(juce::roundToInt(v)); };
            slider->updateText();
            filters.push_back(std::move(slider));
        }
        nativePage.setName("SETTINGS_NATIVE"); nativePage.setButtonText("NATIVE DSP");
        nativePage.onClick=[this] { nativeOpen=!nativeOpen; updatePage(); };
        addAndMakeVisible(nativePage);
        nativeSwitch.setName("NATIVE_RACK_SWITCH"); nativeSwitch.setButtonText("NATIVE RACK  /  +47 SAMPLES");
        nativeSwitch.setClickingTogglesState(true); addAndMakeVisible(nativeSwitch);
        nativeAttach=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts,"nativeRack",nativeSwitch);
        for(auto id:{"glitchMix","nativeFilterMix","nativeCutoff","nativeResonance"}) {
            auto slider=std::make_unique<juce::Slider>();
            slider->setName(juce::String(id).toUpperCase());
            slider->setSliderStyle(juce::Slider::LinearHorizontal);
            slider->setTextBoxStyle(juce::Slider::TextBoxRight,false,54,22);
            addAndMakeVisible(*slider);
            nativeSlidersAttach.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,id,*slider));
            slider->setNumDecimalPlacesToDisplay(0); slider->updateText();
            nativeSliders.push_back(std::move(slider));
        }
        advanced.setName("SETTINGS_ADVANCED");
        advanced.setClickingTogglesState(true);
        advanced.setButtonText("ADVANCED");
        advanced.onClick=[this] { nativeOpen=false; updatePage(); };
        addAndMakeVisible(advanced);
        updatePage();
    }
    void syncProjectOptions() {
        manualCopy.setToggleState(processor.gateFirst.load(),juce::dontSendNotification);
        jitter.setToggleState(processor.titleJitter.load(),juce::dontSendNotification);
    }
    void updatePage() {
        syncProjectOptions();
        const bool detail=!nativeOpen&&advanced.getToggleState();
        advanced.setButtonText(detail?"QUICK":"ADVANCED");
        if (getWidth()>0) setSize(getWidth(),detail?602:386);
        advanced.setVisible(!nativeOpen);
        nativePage.setButtonText(nativeOpen?"BACK":"NATIVE DSP");
        nativePage.setVisible(!detail);
        nativeSwitch.setVisible(nativeOpen);
        for(auto& slider:nativeSliders) slider->setVisible(nativeOpen);
        size.setVisible(!nativeOpen);
        for (auto& s : sliders) s->setVisible(detail);
        for (size_t i=0;i<combos.size();++i) combos[i]->setVisible(!nativeOpen&&(detail || i>=3));
        for (auto& t : toggles) t->setVisible(detail);
        for (auto* b : {&manualCopy,&jitter,&randomSeed}) b->setVisible(detail);
        trigger.setVisible(detail);
        for (auto& f : filters) f->setVisible(!detail&&!nativeOpen);
        resized();
        repaint();
    }
    void paint(juce::Graphics& g) override {
        skell::theme::roundTile(g, getLocalBounds().toFloat().reduced(1.f), 13);
        const auto inset=getLocalBounds().toFloat().reduced(6.f);
        g.setColour(skell::theme::colour(skell::theme::background).withAlpha(.42f));
        g.fillRoundedRectangle(inset.withTrimmedTop(36.f),8.f);
        g.setColour(skell::theme::colour(skell::theme::border).withAlpha(.46f));
        g.drawRoundedRectangle(inset.withTrimmedTop(36.f),8.f,.8f);
        g.drawLine(16.f,43.f,float(getWidth()-16),43.f,.8f);
        g.setColour(skell::theme::colour(skell::theme::neon));
        g.setFont(skell::theme::display(19));
        g.drawText("SETTINGS", 16, 12, getWidth()-150, 25, juce::Justification::centredLeft);
        g.setColour(skell::theme::colour(skell::theme::gray));
        g.setFont(skell::theme::regular(12));
        if(nativeOpen) {
            g.drawText("NATIVE EFFECTS",18,49,260,20,juce::Justification::centredLeft);
            const char* names[]={"SKELL BEAT (%)","FILTER MIX (%)","CUTOFF","RESONANCE"};
            for(int i=0;i<4;++i) g.drawText(names[i],18,132+40*i,112,24,juce::Justification::centredLeft);
            g.drawFittedText("1x filter, bounded resonance. Rack adds 47 samples of compensated latency.",16,298,getWidth()-32,28,juce::Justification::centredLeft,2,.85f);
            return;
        }
        if (!advanced.getToggleState()) {
            g.drawText("QUICK SETTINGS",18,49,260,20,juce::Justification::centredLeft);
            g.drawText("REVERSE STYLE",18,82,128,24,juce::Justification::centredLeft);
            g.drawText("GATE RATE",18,120,128,24,juce::Justification::centredLeft);
            g.drawText("LOW CUT (Hz)",18,184,128,24,juce::Justification::centredLeft);
            g.drawText("HIGH CUT (Hz)",18,222,128,24,juce::Justification::centredLeft);
            g.drawText("WINDOW SIZE",18,284,128,24,juce::Justification::centredLeft);
            g.setColour(skell::theme::colour(skell::theme::bone));
            g.drawFittedText("Only frequencies between the cuts receive the effect.",16,251,getWidth()-32,28,juce::Justification::centredLeft,2,.85f);

            return;
        }
        g.drawText("EFFECT CONTROLS",18,45,250,14,juce::Justification::centredLeft);
        g.drawText("TIMING & BEHAVIOUR",18,264,250,15,juce::Justification::centredLeft);
        for (int i = 0; i < labels.size(); ++i)
            g.drawText(labels[i].toUpperCase(), 18, 62 + i * 29, 126, 22, juce::Justification::centredLeft);
        constexpr const char* comboLabels[] = {"TRIGGER SOURCE", "LATENCY", "GATE CURVE",
                                               "REVERSE STYLE", "GATE RATE"};
        for (size_t i = 0; i < 5; ++i)
            g.drawText(comboLabels[i], 18, 282 + static_cast<int>(i) * 30, 129, 24,
                       juce::Justification::centredLeft);
        g.drawText("WINDOW SIZE", 18, 543, 130, 19, juce::Justification::centredLeft);
    }
    void resized() override {
        close.setBounds(getWidth() - 40, 10, 26, 28);
        advanced.setBounds(close.getX()-94,10,86,28);
        nativePage.setBounds(16,340,getWidth()-32,29);
        if(nativeOpen) {
            nativeSwitch.setBounds(16,82,getWidth()-32,30);
            for(size_t i=0;i<nativeSliders.size();++i)
                nativeSliders[i]->setBounds(132,132+40*static_cast<int>(i),getWidth()-148,25);
            return;
        }
        if (!advanced.getToggleState()) {
            if (combos.size()>=5) {
                combos[3]->setBounds(132,82,getWidth()-148,26);
                combos[4]->setBounds(132,120,getWidth()-148,26);
            }
            for (size_t i=0;i<filters.size();++i)
                filters[i]->setBounds(132,184+static_cast<int>(i)*38,getWidth()-148,25);
            size.setBounds(132,284,getWidth()-148,26);
            return;
        }
        for (size_t i = 0; i < sliders.size(); ++i)
            sliders[i]->setBounds(132, 62 + static_cast<int>(i) * 29, getWidth() - 148, 22);
        for (size_t i = 0; i < combos.size(); ++i)
            combos[i]->setBounds(132, 282 + static_cast<int>(i) * 30, getWidth() - 148, 25);
        const int half=(getWidth()-38)/2;
        for (size_t i = 0; i < toggles.size(); ++i)
            toggles[i]->setBounds(15 + static_cast<int>(i)*(half+8), 439, half, 29);
        manualCopy.setBounds(15, 478, half, 29);
        jitter.setBounds(23+half, 478, half, 29);
        trigger.setBounds(15, 512, getWidth()-30, 29);
        size.setBounds(16, 563, getWidth()-124, 26);
        randomSeed.setBounds(getWidth()-100, 563, 84, 26);
    }
private:
    void addCombo(const char* name, juce::StringArray choices) {
        auto c = std::make_unique<juce::ComboBox>();
        c->addItemList(choices, 1);
        c->setName(juce::String(name).toUpperCase());
        addAndMakeVisible(*c);
        comboAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.apvts, name, *c));
        combos.push_back(std::move(c));
    }
    SkellGlitchAudioProcessor& processor;
    std::function<void(int)> resizeEditor;
    juce::TextButton close{"✕"}, manualCopy, jitter, randomSeed, advanced, nativePage, nativeSwitch;
    bool nativeOpen=false;
    std::vector<std::unique_ptr<juce::Slider>> nativeSliders;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> nativeSlidersAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> nativeAttach;
    std::vector<std::unique_ptr<juce::Slider>> filters;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> filterAttachments;
    MomentaryButton trigger;
    juce::ComboBox size;
    juce::StringArray labels;
    std::vector<std::unique_ptr<juce::Slider>> sliders;
    std::vector<std::unique_ptr<juce::ComboBox>> combos;
    std::vector<std::unique_ptr<juce::TextButton>> toggles;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> toggleAttachments;
};

SkellGlitchAudioProcessorEditor::SkellGlitchAudioProcessorEditor(SkellGlitchAudioProcessor& p)
    : juce::AudioProcessorEditor(&p), processor(p), top(p), loops(p), waveform(p), gate(p), modes(p, top.sync), presets(p) {
    setLookAndFeel(&look);
    canvas.setInterceptsMouseClicks(false, true);
    addAndMakeVisible(canvas);
    background = std::make_unique<Backplate>();
    canvas.addAndMakeVisible(*background);
    background->setBounds(0, 0, skell::theme::width, skell::theme::height);
    for (juce::Component* c : std::array<juce::Component*, 10>{&top, &loops, &waveform, &gate, &modes, &presets,
                                                         &fadeIn, &fadeOut, &smooth, &mix}) canvas.addAndMakeVisible(*c);
    previousPattern.setName("STEP_PATTERN_PREVIOUS");
    nextPattern.setName("STEP_PATTERN_NEXT");
    previousPattern.setTooltip("Previous step pattern");
    nextPattern.setTooltip("Next step pattern");
    previousPattern.onClick = [this] {
        const auto name=gate.cyclePattern(-1);
        previousPattern.setTooltip("Pattern: "+name+" (previous)");
        nextPattern.setTooltip("Pattern: "+name+" (next)");
    };
    nextPattern.onClick = [this] {
        const auto name=gate.cyclePattern(1);
        previousPattern.setTooltip("Pattern: "+name+" (previous)");
        nextPattern.setTooltip("Pattern: "+name+" (next)");
    };
    canvas.addAndMakeVisible(previousPattern);
    canvas.addAndMakeVisible(nextPattern);
    previousPattern.setBounds(skell::theme::previousStepPattern);
    nextPattern.setBounds(skell::theme::nextStepPattern);
    top.setBounds(skell::theme::top);
    loops.setBounds(skell::theme::loops);
    waveform.setBounds(skell::theme::wave);
    gate.setBounds(skell::theme::gate);
    modes.setBounds(skell::theme::modes);
    // The preset bar is now a single header control; no third bottom row.
    presets.setBounds(310, 11, 340, 37);
    // Four knobs use the same width, horizontal centres, and mirrored
    // geometry; preserve the hardware metal material and the two dividers.
    fadeIn.setBounds(skell::theme::fadeInDial);
    fadeOut.setBounds(skell::theme::fadeOutDial);
    smooth.setBounds(skell::theme::smoothDial);
    mix.setBounds(skell::theme::mixDial);
    startStatus.setName("LIVE_START_STATUS");
    startStatus.setJustificationType(juce::Justification::centred);
    startStatus.setFont(skell::theme::mono(13.0f));
    startStatus.setColour(juce::Label::textColourId,skell::theme::colour(skell::theme::bone));
    startStatus.setBounds(240, 650, 480, 32);
    startStatus.setInterceptsMouseClicks(false,false);
    canvas.addAndMakeVisible(startStatus);
    for (auto* slider : {&fadeIn, &fadeOut, &smooth, &mix}) slider->setDoubleClickReturnValue(true, slider == &smooth ? 30. : slider == &mix ? 100. : 0.);
    fadeIn.textFromValueFunction = [](double value) { return value < .5 ? "Inst" : juce::String(value, 0) + " ms"; };
    fadeOut.textFromValueFunction = fadeIn.textFromValueFunction;
    smooth.textFromValueFunction = [](double value) { return juce::String(value, 0) + "%"; };
    mix.textFromValueFunction = smooth.textFromValueFunction;
    fadeInAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "fadeIn", fadeIn);
    fadeOutAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "fadeOut", fadeOut);
    smoothAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "smooth", smooth);
    mixAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, "mix", mix);
    const std::array<GlitchKnob*,4> dials{&fadeIn,&fadeOut,&smooth,&mix};
    for (std::size_t i=0;i<dials.size();++i) {
        auto& value=knobValues[i];
        const auto bounds=dials[i]->getBounds();
        value.setName(dials[i]->getName()+" VALUE");
        // Separate the engraved caption from the live numeric readout.
        value.setBounds(bounds.getCentreX()-45,bounds.getBottom()+29,90,20);
        value.setJustificationType(juce::Justification::centred);
        value.setFont(skell::theme::mono(14.f));
        value.setColour(juce::Label::textColourId,skell::theme::colour(skell::theme::bone));
        value.setInterceptsMouseClicks(false,false);
        canvas.addAndMakeVisible(value);
        dials[i]->onValueChange=[this,i] { refreshKnobValue(i); };
        refreshKnobValue(i);
    }
    top.sync.setClickingTogglesState(true); top.power.setClickingTogglesState(true);
    syncAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "sync", top.sync);
    powerAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "power", top.power);
    // Native parameter attachment writes first; mirror the new state on
    // the same UI click instead of waiting for the next status timer.
    top.power.onClick=[this] { timerCallback(); };
    // Settings is not visible on initial open. Avoid constructing its many
    // controls and parameter attachments every time the host opens the editor.
    // Construct on explicit first use, then keep it alive until editor close.
    top.settings.onClick = [this] {
        if (!settings) {
            settings = std::make_unique<SettingsPanel>(processor, [this](int size) { applyWindowSize(size); });
            canvas.addChildComponent(*settings);
            settings->setBounds(600, 73, 332, 386);
        }
        settings->syncProjectOptions();
        settings->setVisible(!settings->isVisible());
        settings->toFront(false);
    };
    // Same skull-click appearance workflow as SkellKey and the SkellCore quickstart.
    top.skull.onClick = [this] {
        // Only the three muted SkellCore skins: charcoal green, purple,
        // and burgundy. The washed-out cream/lime Ivory skin is omitted.
        const auto current=look.skin();
        const auto next=current==skellcore::ui::StudioSkin::Obsidian
            ? skellcore::ui::StudioSkin::Amethyst
            : current==skellcore::ui::StudioSkin::Amethyst
                ? skellcore::ui::StudioSkin::Crimson
                : skellcore::ui::StudioSkin::Obsidian;
        setLookAndFeel(nullptr);
        look.setSkin(next);
        setLookAndFeel(&look);
        (void)skellcore::ui::StudioSkinStore::save(next);
        background->repaint();
        top.repaint(); loops.repaint(); waveform.repaint(); gate.repaint();
        modes.repaint(); presets.repaint(); previousPattern.repaint(); nextPattern.repaint();
        startStatus.setColour(juce::Label::textColourId,skell::theme::colour(skell::theme::bone));
        for (auto* dial : {&fadeIn, &fadeOut, &smooth, &mix}) dial->repaint();
        for (auto& value : knobValues) value.setColour(juce::Label::textColourId,skell::theme::colour(skell::theme::bone));
        if (settings) settings->repaint();
    };
    tooltips = std::make_unique<juce::TooltipWindow>(this, 700);
    setResizable(true, true);
    setResizeLimits(480, 360, 1200, 900);
    getConstrainer()->setFixedAspectRatio(4.0 / 3.0);
    applyWindowSize(p.getSavedSize());
    processor.editorAttached.store(true,std::memory_order_release);
    timerCallback(); // Show Power/Default guidance before the first screenshot.
    startTimerHz(30);
}
SkellGlitchAudioProcessorEditor::~SkellGlitchAudioProcessorEditor() {
    processor.editorAttached.store(false,std::memory_order_release);
    stopTimer();
    setLookAndFeel(nullptr);
    // JUCE removes children automatically; this instance owns the widgets and settings.
}
void SkellGlitchAudioProcessorEditor::applyWindowSize(int index) {
    // Index 1 was 75%: 0.75 * 0.89 = 0.6675, exactly 11% smaller.
    // Preserve index IDs and previous sessions' saved selections.
    constexpr float scales[] = {.5f, .6675f, 1.f, 1.25f};
    uiScale = scales[static_cast<size_t>(std::clamp(index, 0, 3))];
    processor.setSavedSize(index);
    setSize(juce::roundToInt(skell::theme::width * uiScale),
            juce::roundToInt(skell::theme::height * uiScale));
}
void SkellGlitchAudioProcessorEditor::refreshKnobValue(std::size_t index) {
    const std::array<GlitchKnob*,4> dials{&fadeIn,&fadeOut,&smooth,&mix};
    const double v=dials[index]->getValue();
    const auto text=index<2 ? (v<.5 ? juce::String("INST") : juce::String(v,0)+" ms")
                            : juce::String(v,0)+"%";
    knobValues[index].setText(text,juce::dontSendNotification);
}
void SkellGlitchAudioProcessorEditor::resized() {
    uiScale = getWidth() / static_cast<float>(skell::theme::width);
    canvas.setBounds(0, 0, skell::theme::width, skell::theme::height);
    canvas.setTransform(juce::AffineTransform::scale(uiScale));
}
void SkellGlitchAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(skell::theme::colour(skell::theme::background));
}
void SkellGlitchAudioProcessorEditor::timerCallback() {
    // Bypass extinguishes the signal display and decorative motion.
    const bool powerOn = processor.apvts.getRawParameterValue("power")->load() >= .5f;
    if (powerOn) visualPulse.tick();
    top.setTitleGlitchEnabled(processor.titleJitter.load(std::memory_order_relaxed));
    const int pulse = powerOn?visualPulse.intensity():0;
    if (pulse > 0 || lastPulseIntensity > 0) {
        top.setGlitchBurst(pulse, visualPulse.visualSeed());
        gate.setGlitchBurst(pulse, visualPulse.visualSeed());
    }
    lastPulseIntensity = pulse;
    const int activeMode = static_cast<int>(processor.apvts.getRawParameterValue("mode")->load());
    const bool legacy=processor.apvts.getRawParameterValue("legacyEnabled")->load()>=.5f;
    const bool rack=processor.apvts.getRawParameterValue("nativeRack")->load()>=.5f;
    const bool glitch=rack&&processor.apvts.getRawParameterValue("glitchMix")->load()>0.f;
    const bool filter=rack&&processor.apvts.getRawParameterValue("nativeFilterMix")->load()>0.f;
    const int mask=(legacy?(activeMode==2?3:1<<activeMode):0)|(glitch?4:0)|(filter?8:0);
    if (powerOn != lastPower || mask != lastMode) {
        lastPower = powerOn;
        lastMode = mask;
        // Hardware-style bypass: dim the processing surface, not the
        // power/header controls. Keep controls editable while bypassed.
        for (juce::Component* c : std::array<juce::Component*,10>{&loops,&waveform,&gate,&modes,&fadeIn,&fadeOut,&smooth,&mix,&previousPattern,&nextPattern})
            c->setAlpha(powerOn?1.f:.38f);
        for (auto& value : knobValues) value.setAlpha(powerOn?1.f:.50f);
        waveform.repaint();
        juce::StringArray effects;
        if(mask&1) effects.add("REVERSE");
        if(mask&2) effects.add("GATE");
        if(mask&4) effects.add("GLITCH");
        if(mask&8) effects.add("FILTER");
        const auto modeText=effects.isEmpty()?juce::String("DRY"):effects.joinIntoString(" + ");
        startStatus.setText(powerOn ? "ACTIVE  /  "+modeText+"  /  READY"
                                    : "BYPASSED  /  PRESS POWER TO START",
                            juce::dontSendNotification);
        startStatus.setColour(juce::Label::textColourId,
            powerOn ? skell::theme::colour(skell::theme::neon)
                    : skell::theme::colour(skell::theme::gray));
        top.repaint();
    }
    const bool on = processor.apvts.getRawParameterValue("sync")->load() >= .5f;
    const auto label = on ? juce::String("SYNC ON") : juce::String("SYNC OFF");
    if (top.sync.getButtonText() != label) top.sync.setButtonText(label);
    const auto latency = processor.displayLatency.load(std::memory_order_relaxed);
    const auto sampleRate = processor.getSampleRate();
    if (lastHeaderLatency != latency || lastHeaderSampleRate != sampleRate) {
        lastHeaderLatency = latency;
        lastHeaderSampleRate = sampleRate;
        top.repaint();
    }
    const auto current = processor.flipCounter.load(std::memory_order_relaxed);
    if (!powerOn) { lastFlip=current; top.setJitterOffset(0); }
    else if (current != lastFlip) {
        lastFlip = current;
        top.setJitterOffset(processor.titleJitter.load() ? (current & 1U ? 2 : -2) : 0);
    } else top.setJitterOffset(0);
}

juce::AudioProcessorEditor* SkellGlitchAudioProcessor::createEditor() {
    return new SkellGlitchAudioProcessorEditor(*this);
}
