#include "LookAndFeel.h"
#include <cmath>
#include <algorithm>
SkellLookAndFeel::SkellLookAndFeel() : sharedSkin(skellcore::ui::StudioSkinStore::file().existsAsFile()
        ? skellcore::ui::StudioSkinStore::load()
        : skellcore::ui::StudioSkin::Obsidian) {
    // Legacy SkellCore Ivory (cream/bright lime) is not offered by this
    // plugin's skin selector. Keep its global saved file untouched.
    setSkin(sharedSkin.skin()==skellcore::ui::StudioSkin::Ivory
        ? skellcore::ui::StudioSkin::Obsidian : sharedSkin.skin());
}
void SkellLookAndFeel::setSkin(skellcore::ui::StudioSkin chosen) {
    sharedSkin.setSkin(chosen);
    skell::theme::setSkin(chosen);
    const auto fore = skell::theme::colour(skell::theme::bone);
    const auto bg = skell::theme::colour(skell::theme::tile);
    const auto line = skell::theme::colour(skell::theme::border);
    const auto accent = skell::theme::colour(skell::theme::neon);
    setColour(juce::ComboBox::textColourId, fore);
    setColour(juce::ComboBox::backgroundColourId, bg);
    setColour(juce::ComboBox::outlineColourId, line);
    setColour(juce::ComboBox::arrowColourId, accent);
    setColour(juce::PopupMenu::backgroundColourId, bg);
    setColour(juce::PopupMenu::textColourId, fore);
    // A restrained dark hover row is easier to scan than a full neon slab.
    setColour(juce::PopupMenu::highlightedBackgroundColourId, bg.interpolatedWith(accent,.19f));
    setColour(juce::PopupMenu::highlightedTextColourId, fore);
    setColour(juce::Slider::thumbColourId, accent);
    setColour(juce::Slider::rotarySliderFillColourId, accent);
    setColour(juce::Slider::textBoxTextColourId, fore);
    setColour(juce::Slider::textBoxBackgroundColourId, bg.darker(.32f));
    setColour(juce::Slider::textBoxOutlineColourId, line.withAlpha(.65f));
    setColour(juce::TextEditor::textColourId, fore);
    setColour(juce::TextEditor::backgroundColourId, bg);
    setColour(juce::TextEditor::highlightColourId, accent.withAlpha(.35f));
    setColour(juce::TextButton::textColourOffId, fore);
    setColour(juce::TextButton::textColourOnId, fore);
}
void SkellLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down) {
    const auto r = b.getLocalBounds().toFloat().reduced(1.6f, 2.f);
    const bool on = b.getToggleState();
    if (on && !skell::theme::matteBlack()) {
        g.setColour(skell::theme::colour(skell::theme::neon).withAlpha(.20f));
        g.fillRoundedRectangle(r.expanded(2.f), 10.f);
    }
    skell::theme::raised(g, r, std::min(11.f,r.getHeight()*.29f), on, down);
    if (hover && !on) {
        g.setColour(skell::theme::colour(skell::theme::pale).withAlpha(.13f));
        g.fillRoundedRectangle(r.reduced(2.f), 8.f);
    }
}
void SkellLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    if (b.getName()=="PRESET_UNDO" || b.getName()=="PRESET_REDO") {
        juce::Graphics::ScopedSaveState saved(g);
        const bool undo=b.getName()=="PRESET_UNDO";
        const float cx=b.getWidth()*.5f, cy=b.getHeight()*.5f;
        juce::Path arrow;
        // Match the supplied 24 px reference: horizontal stem, open
        // chevron arrowhead, rounded return curve. Mirror exactly for redo.
        arrow.startNewSubPath(cx-5.8f,cy-3.6f);
        arrow.lineTo(cx+1.7f,cy-3.6f);
        arrow.cubicTo(cx+9.5f,cy-3.6f,cx+9.5f,cy+6.5f,cx+1.7f,cy+6.5f);
        arrow.lineTo(cx-1.4f,cy+6.5f);
        arrow.startNewSubPath(cx-1.8f,cy-8.f);
        arrow.lineTo(cx-6.2f,cy-3.6f);
        arrow.lineTo(cx-1.8f,cy+.8f);
        g.setColour(skell::theme::colour(skell::theme::bone).withAlpha(b.isEnabled()?1.f:.33f));
        // Compact glyph, matching the visual weight of adjacent navigation
        // buttons. Retain the full-size hardware face and click target.
        constexpr float glyphScale=.75f;
        arrow.applyTransform(juce::AffineTransform::scale(
            undo?glyphScale:-glyphScale,glyphScale,cx,cy));
        g.strokePath(arrow,juce::PathStrokeType(1.5f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
        return;
    }
    g.setColour(b.getToggleState() && !skell::theme::matteBlack()
                   ? juce::Colour(0xff121910)
                   : skell::theme::colour(skell::theme::bone));
    const float h = static_cast<float>(b.getHeight());
    g.setFont(skell::theme::display(h >= 40.f ? 15.3f : h >= 29.f ? 12.7f : 11.f));
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(3,2),
                     juce::Justification::centred, 1, .75f);
}
void SkellLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h,
                                       float pos, float start, float end, juce::Slider& slider) {
    if (w < 24 || h < 24) return;
    const auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h);
    const auto c = bounds.getCentre();
    const float size = std::min(bounds.getWidth(), bounds.getHeight());
    const float outer = size * .455f;
    const float fraction = std::clamp(std::isfinite(pos) ? pos : 0.f, 0.f, 1.f);
    const float angle = start + fraction * (end - start);
    const auto neon = skell::theme::colour(skell::theme::neon);
    const auto border = skell::theme::colour(skell::theme::border);
    const bool darkSkin = skell::theme::matteBlack();
    const auto bronze = darkSkin
        ? juce::Colour(0xff29372b) : skell::theme::colour(skell::theme::tile);
    juce::ignoreUnused(slider);
    const auto ellipse = [&](float radius) {
        return juce::Rectangle<float>(c.x-radius,c.y-radius,2.f*radius,2.f*radius);
    };
    // A soft cast shadow, not the old hard gray crescent.
    for (int i=5; i>=1; --i) {
        g.setColour(juce::Colours::black.withAlpha(.017f + .009f*(5-i)));
        g.fillEllipse(ellipse(outer + i*.72f).translated(0,3.6f));
    }
    // Secondary cast shadow makes the barrel stand proud of the faceplate.
    if (darkSkin) {
        g.setColour(juce::Colours::black.withAlpha(.36f));
        g.fillEllipse(ellipse(outer+1.1f).translated(.8f,5.f));
        g.setColour(juce::Colour(0xff0a140c));
        g.fillEllipse(ellipse(outer+.8f).translated(.3f,2.f));
    }
    // Multi-depth steel barrel: a dark chassis inset, knurled side grip,
    // machined rim, luminous instrument scale and a high-contrast brushed cap.
    g.setColour(border.darker(.42f));
    g.fillEllipse(ellipse(outer+.6f));
    g.setGradientFill(juce::ColourGradient(
        bronze.brighter(darkSkin ? .16f : .42f),c.x-outer*.74f,c.y-outer*.9f,
        bronze.darker(darkSkin ? .39f : .29f),c.x+outer*.84f,c.y+outer*.92f,false));
    g.fillEllipse(ellipse(outer-.9f));
    // Alternating notches on the barrel make the dial look grippable and
    // physically heavy instead of like a flat gray disc. Keep them outside
    // the green value track so they never obscure the automation marker.
    if (darkSkin) {
        for (int tooth=0;tooth<88;++tooth) {
            const float a=juce::MathConstants<float>::twoPi * float(tooth) / 88.f;
            const auto inner=c.getPointOnCircumference(outer-6.6f,a);
            const auto outerPoint=c.getPointOnCircumference(outer-1.6f,a+.009f);
            const float lit=std::sin(a+1.1f)*.5f+.5f;
            g.setColour((tooth%2 ? juce::Colours::black : juce::Colour(0xffc1d9b7))
                         .withAlpha(tooth%2 ? .50f : .15f+.16f*lit));
            g.drawLine(inner.x,inner.y,outerPoint.x,outerPoint.y,
                       tooth%2 ? 1.6f : .9f);
        }
    }
    g.setColour(juce::Colours::white.withAlpha(skell::theme::ivory() ? .56f : .24f));
    g.drawEllipse(ellipse(outer-2.5f),1.25f);
    if (darkSkin) {
        juce::Path rimHighlight;
        rimHighlight.addCentredArc(c.x,c.y,outer-2.3f,outer-2.3f,0.f,
              juce::MathConstants<float>::pi*1.03f,
              juce::MathConstants<float>::pi*1.79f,true);
        g.setColour(juce::Colour(0xffb1e0ae).withAlpha(.55f));
        g.strokePath(rimHighlight,juce::PathStrokeType(1.25f));
        juce::Path lowRim;
        lowRim.addCentredArc(c.x,c.y,outer-2.9f,outer-2.9f,0.f,
             .25f,2.72f,true);
        g.setColour(juce::Colours::black.withAlpha(.69f));
        g.strokePath(lowRim,juce::PathStrokeType(2.f));
    }
    // A single recessed bronze shoulder gives the knob its machined depth,
    // without the stack of thin 'washer' lines from the earlier renderer.
    g.setColour(darkSkin ? juce::Colour(0xff162319) : border.darker(.32f));
    g.fillEllipse(ellipse(outer-5.2f));
    g.setGradientFill(juce::ColourGradient(
        darkSkin ? juce::Colour(0xff66786a) : bronze.brighter(.34f),
        c.x-outer*.61f, c.y-outer*.71f,
        darkSkin ? juce::Colour(0xff111b14) : bronze.darker(.30f),
        c.x+outer*.69f, c.y+outer*.86f, false));
    g.fillEllipse(ellipse(outer-7.0f));

    // Fine radial machining marks sit inside the outer metal lip, never
    // over the value arc or the knob's centre cap.
    for (int tick = 0; tick < 48; ++tick) {
        const float a = juce::MathConstants<float>::twoPi * static_cast<float>(tick) / 48.f;
        const auto from = c.getPointOnCircumference(outer - 5.6f, a);
        const auto to = c.getPointOnCircumference(outer - 4.1f, a);
        g.setColour(juce::Colours::white.withAlpha(darkSkin ? .13f : .20f));
        g.drawLine(from.x, from.y, to.x, to.y, .65f);
    }
    const float ringRadius = outer * .78f;
    juce::Path track, progress;
    track.addCentredArc(c.x,c.y,ringRadius,ringRadius,0.f,start,end,true);
    progress.addCentredArc(c.x,c.y,ringRadius,ringRadius,0.f,start,angle,true);
    const juce::PathStrokeType roundTrack(5.4f,juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded);
    const juce::PathStrokeType lightTrack(4.4f,juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded);
    // The dark unlit track has the deep olive / bronze treatment in the
    // reference, rather than an oversized gray band.
    g.setColour(darkSkin ? juce::Colour(0xff071308) : border.darker(.67f));
    g.strokePath(track,roundTrack);
    g.setColour(skell::theme::colour(skell::theme::dim).darker(.15f).withAlpha(.82f));
    g.strokePath(track,juce::PathStrokeType(3.5f,juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded));
    // One truthful fill-from-start meter for every dial. At zero only
    // the position marker is lit; no decorative false progress.
    if (fraction > 0.f) {
        g.setColour(neon.darker(.46f).withAlpha(.65f));
        g.strokePath(progress,juce::PathStrokeType(7.f,juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
        g.setColour(neon);
        g.strokePath(progress,lightTrack);
        g.setColour(neon.brighter(.3f).withAlpha(.63f));
        g.strokePath(progress,juce::PathStrokeType(1.15f,juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    // The dial is a raised ceramic-metal cap with an engraved outer groove.
    const float cap = outer*.69f;
    // A pronounced cast shadow under the raised center is the key part of
    // the reference's retro knob: it must look like a cap, not a flat washer.
    g.setColour(juce::Colours::black.withAlpha(darkSkin ? .76f : .33f));
    g.fillEllipse(ellipse(cap+3.f).translated(1.5f,3.7f));
    if (darkSkin) {
        g.setColour(juce::Colour(0xff111e12));
        g.fillEllipse(ellipse(cap+2.0f));
    }
    g.setColour(border.darker(.37f));
    g.fillEllipse(ellipse(cap+1.f));
    // A layered softbox reflection on dark anodised metal. Narrow
    // highlights define the bevel; the broad face remains deep graphite.
    g.setColour(darkSkin ? juce::Colour(0xff65756a) : bronze.brighter(.32f));
    g.fillEllipse(ellipse(cap));
    juce::ColourGradient metal(
        darkSkin ? juce::Colour(0xff788b7c) : bronze.brighter(.48f),
        c.x-cap*.77f,c.y-cap*.86f,
        darkSkin ? juce::Colour(0xff141c17) : bronze.darker(.14f),
        c.x+cap*.74f,c.y+cap*.94f,false);
    if (darkSkin) {
        metal.addColour(.22,juce::Colour(0xff56665b));
        metal.addColour(.50,juce::Colour(0xff303c34));
        metal.addColour(.76,juce::Colour(0xff242e28));
        metal.addColour(.90,juce::Colour(0xff3c4a40));
    }
    g.setGradientFill(metal);
    g.fillEllipse(ellipse(cap-.8f));
    if (darkSkin) {
        // Concentric machining is subtle enough to preserve a clean value
        // readout, but gives the steel cap real radial material complexity.
        for (int groove=0;groove<25;++groove) {
            const float r=cap-3.f-float(groove)*1.15f;
            if (r <= 9.f) break;
            g.setColour((groove%2 ? juce::Colours::black : juce::Colours::white)
                         .withAlpha(groove%2 ? .042f : .033f));
            g.drawEllipse(ellipse(r),.38f);
        }
        // Tiny upper-left specular sweep, not a broad gray fog over the dial.
        g.setColour(juce::Colours::white.withAlpha(.23f));
        juce::Path highlight;
        highlight.addCentredArc(c.x,c.y,cap-1.7f,cap-1.7f,0.f,
             juce::MathConstants<float>::pi*1.04f,
             juce::MathConstants<float>::pi*1.75f,true);
        g.strokePath(highlight,juce::PathStrokeType(1.7f));
        // Soft reflected light rather than a hard oval painted on the cap.
        juce::ColourGradient reflection(juce::Colours::white.withAlpha(.10f),
            c.x-cap*.28f,c.y-cap*.63f,juce::Colours::white.withAlpha(0.f),
            c.x+cap*.20f,c.y-cap*.19f,true);
        g.setGradientFill(reflection);
        g.fillEllipse(ellipse(cap-4.f));
        // Brushed steel light-play is confined to the center cap. The few
        // near-invisible strokes add texture without dulling the value arc.
        g.setColour(juce::Colour(0xfff0f8e9).withAlpha(.045f));
        for (int mark=0;mark<6;++mark) {
            const float yy=c.y-cap*.37f+float(mark)*cap*.14f;
            const float xx=c.x-cap*.47f+float(mark%3)*1.25f;
            g.drawLine(xx,yy,xx+cap*.46f,yy+.25f,.42f);
        }
    }
    g.setColour(juce::Colours::white.withAlpha(skell::theme::ivory() ? .59f : .21f));
    g.drawEllipse(ellipse(cap-2.0f),1.12f);
    g.setColour(border.withAlpha(.15f));
    g.drawEllipse(ellipse(cap-3.3f),.52f);
    if (darkSkin) {
        // Sculpt the cap edge using two short metal reflections, not a
        // second thick neon ring. This preserves the existing weight while
        // adding believable curvature and a recessed lower shoulder.
        juce::Path upperSpecular, lowerShadow;
        upperSpecular.addCentredArc(c.x,c.y,cap-4.2f,cap-4.2f,0.f,
                3.60f,5.16f,true);
        lowerShadow.addCentredArc(c.x,c.y,cap-3.1f,cap-3.1f,0.f,
                .18f,2.28f,true);
        g.setColour(juce::Colour(0xffe5f3d7).withAlpha(.19f));
        g.strokePath(upperSpecular,juce::PathStrokeType(1.05f));
        g.setColour(juce::Colours::black.withAlpha(.37f));
        g.strokePath(lowerShadow,juce::PathStrokeType(1.55f));
    }
    // The inlaid pointer rotates with the actual value. Its direction
    // matches the ring marker, so the dial never appears lopsided or fake.
    const auto pointerStart = c.getPointOnCircumference(cap * .56f, angle);
    const auto pointerEnd = c.getPointOnCircumference(cap * .88f, angle);
    g.setColour(juce::Colours::black.withAlpha(.65f));
    g.drawLine(pointerStart.x + .7f, pointerStart.y + .9f,
               pointerEnd.x + .7f, pointerEnd.y + .9f, 4.f);
    g.setColour(neon.withAlpha(darkSkin ? 1.f : .83f));
    g.drawLine(pointerStart.x, pointerStart.y, pointerEnd.x, pointerEnd.y, 2.1f);
    // Position pin always follows the real parameter, including at the
    // Instant fade setting; it never follows the decorative illumination.
    const auto tip=c.getPointOnCircumference(ringRadius,angle);
    g.setColour(border.darker(.47f));
    g.fillEllipse(tip.x-4.8f,tip.y-3.9f,9.6f,9.6f);
    g.setColour(neon.brighter(.1f));
    g.fillEllipse(tip.x-3.8f,tip.y-3.3f,7.6f,7.6f);
    if (darkSkin) {
        // Sharp pin highlight and a fine circular inset keep the real
        // automation position tactile without increasing halo brightness.
        g.setColour(juce::Colour(0xffe8ffdc).withAlpha(.73f));
        g.fillEllipse(tip.x-1.9f,tip.y-1.8f,2.3f,2.3f);
        g.setColour(juce::Colours::black.withAlpha(.27f));
        g.drawEllipse(tip.x-4.0f,tip.y-3.5f,8.0f,8.0f,.45f);
    }
    // Persistent value readouts sit below the dial.
    // The rotating inlaid pointer and ring remain true to automation.

}
void SkellLookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool isDown,
                                    int, int, int, int, juce::ComboBox& box) {
    const auto bounds = juce::Rectangle<float>(1.f,1.f,float(w-2),float(h-3));
    const bool night = skell::theme::matteBlack();
    if (night && box.getName() == "HEADER_PRESET_SELECTION") {
        g.setColour(juce::Colours::black.withAlpha(.70f));
        g.fillRoundedRectangle(bounds.translated(0,2.f),7.f);
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xff2d4632),0.f,0.f,
            juce::Colour(0xff0d170f),0.f,float(h),false));
        g.fillRoundedRectangle(bounds,7.f);
        g.setColour(skell::theme::colour(skell::theme::border));
        g.drawRoundedRectangle(bounds.reduced(.65f),7.f,1.f);
        g.setColour(juce::Colours::white.withAlpha(.24f));
        g.drawLine(12.f,3.f,float(w)-20.f,3.f,.9f);
    } else {
        skell::theme::raised(g,bounds,7.f,false,isDown);
    }
    const auto accent = skell::theme::colour(skell::theme::neon);
    g.setColour(accent);
    juce::Path triangle;
    triangle.addTriangle(float(w-18),h*.41f,float(w-8),h*.41f,
                         float(w-13),h*.62f);
    g.fillPath(triangle);
}
void SkellLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label) {
    if (dynamic_cast<juce::Slider*>(label.getParentComponent())==nullptr || label.isBeingEdited()) {
        juce::LookAndFeel_V4::drawLabel(g,label);
        return;
    }
    // Keep text entry and accessibility native, but style the resting
    // numeric readout as a recessed, softly rounded instrument window.
    const auto r=label.getLocalBounds().toFloat().reduced(.8f);
    g.setColour(skell::theme::colour(skell::theme::tile).darker(.52f));
    g.fillRoundedRectangle(r,3.f);
    g.setColour(skell::theme::colour(skell::theme::border).withAlpha(.82f));
    g.drawRoundedRectangle(r,3.f,.8f);
    g.setColour(skell::theme::colour(skell::theme::bone));
    g.setFont(skell::theme::mono(12.5f));
    g.drawFittedText(label.getText(),label.getLocalBounds().reduced(3,1),
                     juce::Justification::centred,1);
}
void SkellLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h,
                                     float pos, float lo, float hi,
                                     juce::Slider::SliderStyle style, juce::Slider& slider) {
    if (style!=juce::Slider::LinearHorizontal || w<20 || h<10) {
        juce::LookAndFeel_V4::drawLinearSlider(g,x,y,w,h,pos,lo,hi,style,slider);
        return;
    }
    const float left=float(x)+5.f, right=float(x+w)-5.f, cy=float(y)+float(h)*.5f;
    const float value=std::clamp(pos,left,right);
    const auto accent=skell::theme::colour(skell::theme::neon);
    const auto edge=skell::theme::colour(skell::theme::border);
    const auto body=skell::theme::colour(skell::theme::tile);
    const juce::Rectangle<float> groove(left,cy-3.5f,right-left,7.f);
    g.setColour(juce::Colours::black.withAlpha(.70f));
    g.fillRoundedRectangle(groove,3.5f);
    g.setColour(edge.withAlpha(.75f));
    g.drawRoundedRectangle(groove,3.5f,.75f);
    g.setColour(accent.withAlpha(.72f));
    g.fillRoundedRectangle(left+1.f,cy-2.f,std::max(0.f,value-left-1.f),4.f,2.f);
    const juce::Rectangle<float> handle(value-4.5f,cy-7.f,9.f,14.f);
    g.setGradientFill(juce::ColourGradient(body.brighter(.55f),value,cy-7.f,
                                           body.darker(.38f),value,cy+7.f,false));
    g.fillRoundedRectangle(handle,2.3f);
    g.setColour(edge.brighter(.25f));
    g.drawRoundedRectangle(handle,2.3f,.85f);
    g.setColour(accent);
    g.drawLine(value,cy-3.5f,value,cy+3.5f,1.2f);
}
void SkellLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int w, int h) {
    g.fillAll(skell::theme::colour(skell::theme::tile));
    g.setColour(skell::theme::colour(skell::theme::border));
    g.drawRect(0,0,w,h);
}
juce::Font SkellLookAndFeel::getComboBoxFont(juce::ComboBox&) { return skell::theme::regular(13.f); }
juce::Font SkellLookAndFeel::getPopupMenuFont() { return skell::theme::regular(14.f); }
