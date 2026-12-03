#include "GateGrid.h"
#include "../PluginProcessor.h"
#include "../dsp/GlitchRandomizer.h"
#include <cmath>

namespace {
constexpr const char* patternNames[] = {
    "Straight", "Offbeat", "Trap Hats", "Triplet Stutter", "Half-Time",
    "Glitch 1", "Glitch 2", "Glitch 3", "Glitch 4",
    "Glitch 5", "Glitch 6", "Glitch 7", "Glitch 8"
};
}

GateGrid::GateGrid(SkellGlitchAudioProcessor& p) : processor(p) {
    setName("SEQUENCER_GRID");
    // No permanent command row: the full edit/pattern library opens on
    // right click anywhere on the step lane.
    setTooltip("Click/drag steps to paint. Right-click for edit and pattern library. Shift-drag edits probability.");
    for (int i = 0; i < 32; ++i) {
        const auto name = "step" + juce::String(i + 1);
        stateValues[static_cast<size_t>(i)] = processor.apvts.getRawParameterValue(name + "_state");
        probabilityValues[static_cast<size_t>(i)] = processor.apvts.getRawParameterValue(name + "_prob");
    }
    lastStates.fill(-1.f);
    lastProbabilities.fill(-1.f);
    startTimerHz(30);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}
void GateGrid::timerCallback() {
    if (!isShowing()) return;
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const int active = processor.displayStep.load(std::memory_order_relaxed);
    bool changed = steps != lastStepCount || active != lastPaintedStep;
    lastStepCount = steps;
    lastPaintedStep = active;
    for (int i = 0; i < steps; ++i) {
        const auto idx = static_cast<size_t>(i);
        const float state = stateValues[idx]->load(std::memory_order_relaxed);
        const float chance = probabilityValues[idx]->load(std::memory_order_relaxed);
        if (state != lastStates[idx] || chance != lastProbabilities[idx]) changed = true;
        lastStates[idx] = state;
        lastProbabilities[idx] = chance;
    }
    if (changed || processor.displayTransport.load(std::memory_order_relaxed) != 0)
        repaint();
}
void GateGrid::resized() {
    // Step cells occupy the complete 545px lane; menus are contextual.
}
void GateGrid::paint(juce::Graphics& g) {
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const float cell = static_cast<float>(getWidth()) / steps;
    const int active = processor.displayStep.load();
    const bool playing = processor.displayTransport.load(std::memory_order_relaxed) != 0;
    const float glow = playing ? .66f+.34f*std::sin(
        float(juce::Time::getMillisecondCounterHiRes()*.008)) : .4f;
    for (int i = 0; i < steps; ++i) {
        const auto idx = static_cast<size_t>(i);
        const int state = static_cast<int>(stateValues[idx]->load(std::memory_order_relaxed));
        const float probability = probabilityValues[idx]->load(std::memory_order_relaxed);
        const float x = i * cell + 2.f;
        const float w = cell - 4.f;
        const auto fill = state == 3 ? skell::theme::magenta :
                         state == 2 ? skell::theme::pale :
                         state == 1 ? skell::theme::neon : skell::theme::tile;
        const auto colour = skell::theme::colour(fill);
        const float y = state == 2 ? 0.f : 4.f;
        const float h = state == 2 ? 40.f : 36.f;
        g.setColour(juce::Colours::black.withAlpha(.26f));
        g.fillRoundedRectangle(x, y+3.f, w, h, 4.f);
        juce::ColourGradient keyLight(colour.brighter(state==0?.08f:.12f),
              x+w*.5f,y,colour.darker(state==0?.42f:.34f),x+w*.5f,y+h,false);
        keyLight.addColour(.18,colour);
        keyLight.addColour(.80,colour.darker(state==0?.24f:.17f));
        g.setGradientFill(keyLight);
        g.fillRoundedRectangle(x,y,w,h,4.f);
        g.setColour(juce::Colours::black.withAlpha(.25f));
        g.drawLine(x+3.f,y+h-2.f,x+w-3.f,y+h-2.f,1.f);
        g.setColour(skell::theme::colour(skell::theme::border).withAlpha(.88f));
        g.drawRoundedRectangle(x+.45f,y+.45f,w-.9f,h-.9f,4.f,1.f);
        g.setColour(juce::Colours::white.withAlpha(state==0?.12f:.32f));
        g.drawLine(x+4.f,y+2.f,x+w-4.f,y+2.f,.75f);
        // State cues remain distinguishable without relying on hue alone.
        if (w>10.f && state>=2) {
            const float cx=x+w*.5f;
            g.setColour(juce::Colour(0xff142019).withAlpha(.86f));
            juce::Path mark;
            if (state==2) {
                mark.addTriangle(cx,9.f,cx-3.5f,15.f,cx+3.5f,15.f);
                g.fillPath(mark);
            } else {
                mark.startNewSubPath(cx+3.f,10.f);
                mark.lineTo(cx-3.f,13.f);
                mark.lineTo(cx+3.f,16.f);
                g.strokePath(mark,juce::PathStrokeType(1.35f));
            }
        }
        if (i == active && playing) {
            g.setColour(skell::theme::colour(skell::theme::neon).withAlpha(.18f+.17f*glow));
            g.drawRoundedRectangle(x-.9f, 0.f, w+1.8f, 41.f, 4.4f, 3.0f);
        }
        if (i == active || i == hoveredStep) {
            g.setColour(skell::theme::colour(i == active ? skell::theme::bone : skell::theme::dim));
            g.drawRoundedRectangle(x, 0.f, w, 41.f, 4.f, i == active ? 1.6f : 1.f);
        }
        if ((i % 4 == 0 || i == hoveredStep) && w > 21.f) {
            g.setColour(state == 0 ? skell::theme::colour(skell::theme::bone).withAlpha(.86f)
                                   : juce::Colour(0xff0a190c));
            g.setFont(skell::theme::mono(10.f));
            g.drawText(juce::String(i + 1), static_cast<int>(x), 27,
                       static_cast<int>(w), 12, juce::Justification::centred);
        }
        g.setColour(skell::theme::colour(skell::theme::border).darker(.3f));
        g.fillRoundedRectangle(x, 44.f, w, 4.f, 2.f);
        if (probability > 0.f) {
            g.setColour(skell::theme::colour(skell::theme::neon).darker(.11f));
            g.fillRoundedRectangle(x, 44.f, w * probability * .01f, 4.f, 2.f);
        }
    }
    if (glitchIntensity > 0 && skell::theme::matteBlack()) {
        // Rare short green scan breaks across the existing sequencer cells.
        // Never modify step parameters, probabilities, timing or automation.
        std::uint32_t bits=glitchVariant ^ 0xab75f147u;
        const auto neon=skell::theme::colour(skell::theme::neon);
        for (int i=0;i<3+glitchIntensity*2;++i) {
            bits ^= bits<<13; bits ^= bits>>17; bits ^= bits<<5;
            const float x=6.f+float(bits%static_cast<std::uint32_t>(
                std::max(1,getWidth()-18)));
            const float y=5.f+float((bits>>7)%39u);
            const float length=3.f+float((bits>>15)%20u);
            g.setColour(juce::Colours::black.withAlpha(.62f));
            g.fillRect(x,y,length+2.f,2.3f);
            g.setColour(neon.withAlpha(.37f+.12f*glitchIntensity));
            g.fillRect(x+1.f,y+.7f,length,.9f);
        }
    }
    g.setColour(skell::theme::colour(skell::theme::gray).withAlpha(.75f));
    g.setFont(skell::theme::mono(11.5f));
    g.drawText("RIGHT-CLICK TO EDIT STEPS", 0, 57, getWidth(), 14,
               juce::Justification::centred);
}
void GateGrid::setStep(int index, int value) {
    // A manually touched pattern is no longer a factory step pattern.
    if (processor.apvts.state.getProperty("patternName") != "Custom")
        processor.apvts.state.setProperty("patternName", "Custom", nullptr);
    const auto key = "step" + juce::String(index + 1) + "_state";
    if (auto* p = processor.apvts.getParameter(key)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(value)));
        p->endChangeGesture();
        repaint();
    }
}
void GateGrid::edit(const juce::MouseEvent& e) {
    if (e.position.y >= 52.f) return;
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const int idx = std::clamp(static_cast<int>(e.position.x / (getWidth() / static_cast<float>(steps))), 0, steps - 1);
    if (idx == edited && !probabilityMode) return;
    edited = idx;
    if (probabilityMode) {
        const auto key = "step" + juce::String(idx + 1) + "_prob";
        // Holding Shift over the full-height step edits 0-100% instead of
        // instantly pegging at 100%; the small strip keeps its own fine zone.
        const float probability = std::clamp(
            (probabilityOnBody ? (39.f - e.position.y) / 39.f
                               : (52.f - e.position.y) / 13.f) * 100.f, 0.f, 100.f);
        if (idx != activeProbabilityStep) {
            finishProbabilityGesture();
            if (auto* p = processor.apvts.getParameter(key)) {
                p->beginChangeGesture();
                activeProbabilityStep = idx;
            }
        }
        if (auto* p = processor.apvts.getParameter(key)) {
            const float old = processor.apvts.getRawParameterValue(key)->load();
            if (std::abs(old - probability) >= .5f) {
                p->setValueNotifyingHost(p->convertTo0to1(probability));
                repaint();
            }
        }
    } else setStep(idx, drawValue);
}
void GateGrid::mouseDown(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu()) {
        showSequencerMenu();
        return;
    }
    if (e.position.y >= 52) return;
    edited = -1;
    finishProbabilityGesture();
    probabilityMode = e.position.y > 39 || e.mods.isShiftDown();
    probabilityOnBody = e.mods.isShiftDown() && e.position.y <= 39;
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const int idx = std::clamp(static_cast<int>(e.position.x / (getWidth() / static_cast<float>(steps))), 0, steps - 1);
    const auto key = "step" + juce::String(idx + 1) + (probabilityMode ? "_prob" : "_state");
    drawValue = e.mods.isAltDown() ? 3 : (static_cast<int>(processor.apvts.getRawParameterValue("step" + juce::String(idx + 1) + "_state")->load()) + 1) % 4;
    edit(e);
}
void GateGrid::mouseDrag(const juce::MouseEvent& e) { edit(e); }
void GateGrid::finishProbabilityGesture() {
    if (activeProbabilityStep < 0) return;
    const auto key = "step" + juce::String(activeProbabilityStep + 1) + "_prob";
    if (auto* p = processor.apvts.getParameter(key)) p->endChangeGesture();
    activeProbabilityStep = -1;
}
void GateGrid::mouseUp(const juce::MouseEvent&) {
    finishProbabilityGesture();
    edited = -1;
    probabilityMode = false;
}
void GateGrid::mouseMove(const juce::MouseEvent& e) {
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    const int next = e.position.y < 52.f
        ? std::clamp(static_cast<int>(e.position.x * steps / getWidth()), 0, steps - 1) : -1;
    if (next != hoveredStep) { hoveredStep = next; repaint(); }
}
void GateGrid::mouseExit(const juce::MouseEvent&) {
    if (hoveredStep != -1) { hoveredStep = -1; repaint(); }
}
void GateGrid::showSequencerMenu() {
    juce::Component::SafePointer<GateGrid> safe(this);
    // Separate non-overlapping command ID ranges prevent a pattern from
    // accidentally executing an edit command.
    juce::PopupMenu routed;
    routed.addSectionHeader("STEP SEQUENCER");
    juce::PopupMenu patternsRouted;
    const juce::StringArray edits{"Randomize steps", "Shift left",
                                  "Shift right", "Invert steps", "Clear steps"};
    for (int i = 0; i < 13; ++i)
        patternsRouted.addItem(201 + i, patternNames[i]);
    routed.addSubMenu("Load pattern", patternsRouted);
    routed.addSeparator();
    routed.addSectionHeader("EDIT PATTERN");
    for (int i=0; i<edits.size(); ++i) routed.addItem(101+i,edits[i]);
    routed.setLookAndFeel(&getLookAndFeel());
    routed.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMinimumWidth(200).withStandardItemHeight(28),
        [safe](int choice) {
            if (safe == nullptr) return;
            if (choice >= 101 && choice <= 105) safe->applyPattern(choice - 101);
            else if (choice >= 201 && choice <= 213) safe->loadPattern(choice - 201);
        });
}
void GateGrid::applyPattern(int op) {
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    std::array<int, 32> values{};
    for (int i = 0; i < steps; ++i) values[static_cast<size_t>(i)] = static_cast<int>(processor.apvts.getRawParameterValue("step" + juce::String(i + 1) + "_state")->load());
    if (op == 0) {
        const int seed = static_cast<int>(processor.apvts.getRawParameterValue("seed")->load());
        for (int i = 0; i < steps; ++i) values[static_cast<size_t>(i)] = static_cast<int>(skell::dsp::GlitchRandomizer::hash(static_cast<uint32_t>(seed + i)) % 4);
    } else if (op == 1 || op == 2) {
        const auto old = values;
        for (int i = 0; i < steps; ++i) values[static_cast<size_t>(i)] = old[static_cast<size_t>((i + (op == 1 ? 1 : steps - 1)) % steps)];
    } else if (op == 3) {
        for (int i = 0; i < steps; ++i) values[static_cast<size_t>(i)] = values[static_cast<size_t>(i)] == 0 ? 1 : 0;
    } else values.fill(0);
    for (int i = 0; i < steps; ++i) {
        const auto key = "step" + juce::String(i + 1) + "_state";
        if (auto* p = processor.apvts.getParameter(key)) {
            setStep(i, values[static_cast<size_t>(i)]);
        }
    }
    repaint();
}

juce::String GateGrid::cyclePattern(int direction) {
    const auto selected=processor.apvts.state.getProperty("patternName", "Custom").toString();
    int current=-1;
    for(int i=0;i<13;++i)
        if(selected==patternNames[i]) { current=i; break; }
    const int next=current<0 ? (direction>=0 ? 0 : 12)
        : (current+(direction>=0 ? 1 : 12))%13;
    loadPattern(next);
    return juce::String(patternNames[next]);
}
void GateGrid::loadPattern(int index) {
    const int steps = std::clamp(static_cast<int>(processor.apvts.getRawParameterValue("gateSteps")->load()), 1, 32);
    index = std::clamp(index, 0, 12);
    const auto name = juce::String(patternNames[index]);
    for (int i = 0; i < steps; ++i) {
        int value = 1;
        switch (index) {
        case 0: value = 1; break;
        case 1: value = i % 2 ? 1 : 0; break;
        case 2: value = i % 4 == 0 ? 2 : (i % 2 ? 0 : 1); break;
        case 3: value = i % 3 == 0 ? 3 : (i % 3 == 1 ? 1 : 0); break;
        case 4: value = i < steps / 2 ? 1 : 0; break;
        default: value = static_cast<int>(skell::dsp::GlitchRandomizer::hash(
            static_cast<uint32_t>((index + 1) * 719 + i * 1567)) % 4); break;
        }
        setStep(i, value);
    }
    processor.apvts.state.setProperty("patternName", name, nullptr);
    repaint();
}
