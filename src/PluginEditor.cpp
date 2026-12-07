#include "PluginEditor.h"
#include "FactoryPresets.h"
#include "dsp/ReactorTelemetry.h"
#include <BinaryData.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace ocr::rupture {
namespace {
constexpr float W=1672.f,H=1005.f, MAIN_SHIFT=64.f, PI=3.14159265358979323846f;
const auto red=juce::Colour::fromRGB(249,43,35);
const auto hot=juce::Colour::fromRGB(255,97,79);
const auto ivory=juce::Colour::fromRGB(238,232,228);
const auto muted=juce::Colour::fromRGB(172,164,166);
const auto black=juce::Colour::fromRGB(7,8,11);

juce::Image art(const juce::String& name) {
    // Only the original procedurally authored panel/knob/button sprites are embedded.
    const juce::String resource=name.replaceCharacter('-','_').toLowerCase();
    int size=0;
    if(const char* memory=BinaryData::getNamedResource(resource.toRawUTF8(),size))
        return juce::ImageFileFormat::loadFrom(memory,static_cast<size_t>(size));
    return {};
}
void drawNativeText(juce::Graphics& g,juce::String text,juce::Rectangle<float> r,float size,
           juce::Colour ink=ivory,juce::Justification just=juce::Justification::centredLeft,bool bold=false){
    g.setColour(ink);
    g.setFont(juce::Font(juce::FontOptions(size,bold?juce::Font::bold:juce::Font::plain)));
    g.drawFittedText(text,r.toNearestInt(),just,1);
}
void glowLine(juce::Graphics& g,const juce::Path& path){
    g.setColour(red.withAlpha(.18f));g.strokePath(path,juce::PathStrokeType(5.f));
    g.setColour(hot.withAlpha(.97f));g.strokePath(path,juce::PathStrokeType(1.5f));
}
void screen(juce::Graphics& g,juce::Rectangle<float> r){
    // Independent live screen bezel: deep recessed graphite with directional
    // specular reflection and an actual black OLED surface (no baked waveform).
    const auto bezel=r.expanded(3.5f);
    g.setColour(juce::Colours::black.withAlpha(.75f));
    g.fillRoundedRectangle(bezel.translated(1.5f,2.5f),6.5f);
    g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(99,104,114),bezel.getX(),bezel.getY(),
                        juce::Colour::fromRGB(9,10,14),bezel.getRight(),bezel.getBottom(),false));
    g.fillRoundedRectangle(bezel,6.f);
    g.setColour(juce::Colour::fromRGB(3,4,7));g.fillRoundedRectangle(r,3.f);
    g.setColour(juce::Colour::fromRGB(19,21,27));g.drawRoundedRectangle(r,3.f,2.2f);
    g.setColour(juce::Colour::fromRGB(221,221,228).withAlpha(.24f));
    g.drawLine(r.getX()+5,r.getY()+1,r.getRight()-6,r.getY()+1,.9f);
    g.setColour(juce::Colour::fromRGB(220,49,45).withAlpha(.065f));
    for(int i=1;i<6;++i){
        const float x=r.getX()+r.getWidth()*i/6.f;
        g.drawVerticalLine(juce::roundToInt(x),r.getY()+3.f,r.getBottom()-3.f);
    }
    for(int i=1;i<4;++i){
        const float y=r.getY()+r.getHeight()*i/4.f;
        g.drawHorizontalLine(juce::roundToInt(y),r.getX()+3.f,r.getRight()-3.f);
    }
}
void glassSheen(juce::Graphics& g,juce::Rectangle<float> r){
    static const auto glass=art("glass_highlight_png");
    if(glass.isValid())g.drawImage(glass,r,juce::RectanglePlacement::stretchToFit);
}
void curve(juce::Graphics& g,juce::Rectangle<float> r,const std::function<float(float)>& fn){
    screen(g,r);
    juce::Path p;
    for(int j=0;j<=100;++j){
        const float t=j/100.f;
        const float y=r.getCentreY()-fn(t)*r.getHeight()*.43f;
        const float x=r.getX()+5.f+t*(r.getWidth()-10.f);
        if(j==0)p.startNewSubPath(x,y);else p.lineTo(x,y);
    }
    glowLine(g,p);
    glassSheen(g,r);
}
float gaussian(float t,float m,float s){ const float x=(t-m)/s;return std::exp(-x*x*2.7f);}
}

MetalKnob::MetalKnob(Style type,juce::Image bitmap):style(type),face(std::move(bitmap)){
    setSliderStyle(juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setVelocityBasedMode(false);
}
void MetalKnob::paint(juce::Graphics& g){
    if(style==Style::numeric){
        auto r=getLocalBounds().toFloat().reduced(1);
        g.setColour(black);g.fillRoundedRectangle(r,3.f);
        g.setColour(red.withAlpha(.45f));g.drawRoundedRectangle(r,3.f,1.f);
        drawNativeText(g,juce::String(getValue(),getValue()>999?0:1),r.reduced(3,1),juce::jmax(8.f,getHeight()*.47f),ivory,juce::Justification::centred);
        return;
    }
    const float cx=getWidth()*.5f,cy=getHeight()*.5f;
    const float d=juce::jmin(getWidth(),getHeight());
    const float f=juce::jlimit(0.f,1.f,float(valueToProportionOfLength(getValue())));
    if(style==Style::node){
        g.setColour(red.withAlpha(.25f));g.fillEllipse(cx-d*.46f,cy-d*.46f,d*.92f,d*.92f);
        g.setColour(black);g.fillEllipse(cx-d*.32f,cy-d*.32f,d*.64f,d*.64f);
        g.setColour(hot);g.drawEllipse(cx-d*.32f,cy-d*.32f,d*.64f,d*.64f,1.5f);
        g.setColour(ivory);g.fillEllipse(cx-2,cy-2,4,4);
        return;
    }
    const float radius=d*.40f;
    // Rotary halo: actual angular state, not a baked-in neon ring.
    // Physical rotary sweep: 225 degrees (minimum, bottom-left) to
    // 495 degrees (maximum, bottom-right) via top center. The old arc began
    // bottom-right and ended top-right, so zero and the pointer disagreed.
    const float start=PI*1.25f, span=PI*1.50f;
    const float angle=start+span*f;
    juce::Path track;track.addCentredArc(cx,cy,d*.463f,d*.463f,0,start,start+span,true);
    g.setColour(juce::Colour::fromRGB(58,45,49));g.strokePath(track,juce::PathStrokeType(d*.034f));
    juce::Path progress;
    if(f>.002f)progress.addCentredArc(cx,cy,d*.463f,d*.463f,0,start,angle,true);
    g.setColour(red.withAlpha(.23f));g.strokePath(progress,juce::PathStrokeType(d*.116f));
    g.setColour(hot);g.strokePath(progress,juce::PathStrokeType(d*.035f));
    // Independent etched graduations show where the minimum/default travel starts.
    for(int tick=0;tick<=10;++tick){
        const float a=start+span*float(tick)/10.f;
        const float ux=std::sin(a),uy=-std::cos(a);
        const float r0=d*(tick==0||tick==10?.492f:.490f);
        const float r1=d*(tick==0||tick==10?.449f:.464f);
        g.setColour(tick==0?juce::Colour::fromRGB(255,99,71):juce::Colour::fromRGB(128,119,121).withAlpha(.70f));
        g.drawLine(cx+ux*r0,cy+uy*r0,cx+ux*r1,cy+uy*r1,juce::jmax(.8f,d*.012f));
    }
    static const auto mount=art("knob_socket_png");
    if(mount.isValid()){
        g.drawImage(mount,juce::Rectangle<float>(cx-d*.49f,cy-d*.49f,d*.98f,d*.98f),
                    juce::RectanglePlacement::stretchToFit);
    }
    if(face.isValid()){
        const auto region=juce::Rectangle<float>(cx-radius,cy-radius,2*radius,2*radius);
        // Rotate the actual knurled metal surface and its etched pointer.
        // Parameter automation and drag use the exact same rotation value.
        juce::Graphics::ScopedSaveState rotated(g);
        g.addTransform(juce::AffineTransform::rotation((f-.5f)*span,cx,cy));
        g.drawImage(face,region,juce::RectanglePlacement::stretchToFit);
    }else{
        g.setColour(juce::Colour::fromRGB(61,63,68));g.fillEllipse(cx-radius,cy-radius,2*radius,2*radius);
    }
    // High-contrast pointer always indicates the CURRENT host parameter,
    // including zero, preset recall, automation, and initial startup.
    const float ux=std::sin(angle),uy=-std::cos(angle);
    g.setColour(juce::Colours::black.withAlpha(.92f));
    g.drawLine(cx+ux*radius*.33f+1.2f,cy+uy*radius*.33f+1.2f,cx+ux*radius*.91f+1.2f,cy+uy*radius*.91f+1.2f,juce::jmax(3.f,d*.064f));
    g.setColour(juce::Colour::fromRGB(255,80,54).withAlpha(.49f));
    g.drawLine(cx+ux*radius*.48f,cy+uy*radius*.48f,cx+ux*radius*.91f,cy+uy*radius*.91f,juce::jmax(3.f,d*.066f));
    g.setColour(juce::Colour::fromRGB(249,250,255));
    g.drawLine(cx+ux*radius*.35f,cy+uy*radius*.35f,cx+ux*radius*.87f,cy+uy*radius*.87f,juce::jmax(2.f,d*.026f));
    g.setColour(hot);g.fillEllipse(cx+ux*radius*.87f-2.1f,cy+uy*radius*.87f-2.1f,4.2f,4.2f);
    // Fixed studio reflection is separate from the rotary metal surface.
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(.16f),cx-radius*.40f,cy-radius*.96f,
                                          juce::Colours::transparentWhite,cx+radius*.75f,cy+radius*.45f,false));
    g.fillEllipse(cx-radius*.53f,cy-radius*.75f,radius*.73f,radius*.47f);
}
MetalToggle::MetalToggle(juce::Image on,juce::Image off,juce::String text,juce::Image a,juce::Image b)
    :onImage(std::move(on)),offImage(std::move(off)),idle(std::move(a)),pressed(std::move(b)),caption(std::move(text)){
    setClickingTogglesState(true);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}
void MetalToggle::paintButton(juce::Graphics& g,bool hover,bool pressed){
    if(!caption.isEmpty()){
        auto background=getToggleState()?this->pressed:idle;
        if(background.isValid())g.drawImage(background,getLocalBounds().toFloat(),juce::RectanglePlacement::stretchToFit);
        const auto led=getToggleState()?onImage:offImage;
        if(led.isValid()){
            auto area=juce::Rectangle<float>(getWidth()*.5f-11.f,5.f,22.f,20.f);
            g.drawImage(led,area,juce::RectanglePlacement::stretchToFit);
        }
        drawNativeText(g,caption,juce::Rectangle<float>(3.f,getHeight()*.48f,getWidth()-6.f,getHeight()*.4f),
              juce::jmin(12.f,getHeight()*.24f),getToggleState()?ivory:muted,juce::Justification::centred,true);
    }else{
        auto image=getToggleState()?onImage:offImage;
        if(image.isValid())g.drawImage(image,getLocalBounds().toFloat(),juce::RectanglePlacement::stretchToFit);
    }
    if(hover||pressed){g.setColour(hot.withAlpha(pressed?.26f:.10f));g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(3),5.f);}
}
MetalButton::MetalButton(juce::String text,juce::Image a,juce::Image b)
:juce::TextButton(text),idle(std::move(a)),pressed(std::move(b)){
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}
void MetalButton::paintButton(juce::Graphics& g,bool hover,bool down){
    auto image=(hover||down||getToggleState())?pressed:idle;
    if(image.isValid())g.drawImage(image,getLocalBounds().toFloat(),juce::RectanglePlacement::stretchToFit);
    else{g.setColour(juce::Colours::black);g.fillRoundedRectangle(getLocalBounds().toFloat(),4.f);}
    if(hover||down||getToggleState()){
        g.setColour(red.withAlpha(down?.27f:(getToggleState()?.17f:.09f)));
        g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2),4.f);
    }
    drawNativeText(g,getButtonText(),getLocalBounds().toFloat().reduced(4),juce::jlimit(9.f,15.f,getHeight()*.35f),
                   getToggleState()?hot:ivory,juce::Justification::centred,true);
}
void MetalCombo::paint(juce::Graphics& g){
    auto r=getLocalBounds().toFloat().reduced(1);
    g.setColour(black);g.fillRoundedRectangle(r,4.f);
    g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(109,112,126),0,0,
                                         juce::Colour::fromRGB(38,9,14),0,float(getHeight()),false));
    g.drawRoundedRectangle(r,4.f,1.1f);
    g.setColour(red.withAlpha(.14f));g.drawRoundedRectangle(r.reduced(2),3.f,1.f);
    // ComboBox already owns a child Label, responsible for text and accessibility.
    // Drawing getText() again here caused "CUSTOMCUSTOM PATCH" in the compiled GUI.
    // Only paint the metallic surround and red dropdown arrow here.
    juce::Path p;const float x=getWidth()-11.f,y=getHeight()*.5f;
    p.startNewSubPath(x-4,y-2);p.lineTo(x,y+2);p.lineTo(x+4,y-2);
    g.setColour(red);g.strokePath(p,juce::PathStrokeType(1.5f));
}
// Dedicated fully interactive Phase 02 multiband editor. This is a native
// JUCE component, not a decorative expanded screenshot.
class MultibandOverlay final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    MultibandOverlay(RuptureProcessor& p,std::function<void()> close)
        : processor(p),onClose(std::move(close)) {
        setOpaque(true);
        setWantsKeyboardFocus(true);
        setMouseCursor(juce::MouseCursor::NormalCursor);
        addDial("mbXoverLow",{339,79,62,62},"LOW XOVER");
        addDial("mbXoverHigh",{598,79,62,62},"HIGH XOVER");
        addToggle("mbOn",{865,84,92,55},"ACTIVE");
        addButton("CLOSE",{1013,28,127,43},[this]{onClose();});
        addButton("RESET SOLO",{991,90,149,41},[this]{
            if(auto* p=processor.state.getParameter("bandSolo"))
                p->setValueNotifyingHost(p->convertTo0to1(0.f));
        });
        static constexpr const char* names[]={"mbLow","mbMid","mbHigh"};
        static constexpr const char* suffix[]={"Threshold","Ratio","Attack","Release","Knee","Makeup",""};
        static constexpr const char* captions[]={"THRESHOLD","RATIO","ATTACK","RELEASE","KNEE","MAKEUP","TRIM"};
        for(int row=0;row<3;++row){
            const int y=170+row*157;
            const juce::String pfx(names[row]);
            for(int col=0;col<7;++col){
                juce::String id=pfx;
                if(col<6)id+=suffix[col];
                addDial(id,{186+col*114,y+34,66,66},captions[col]);
            }
            addMode(pfx+"Mode",{989,y+35,145,32});
            addToggle(pfx+"Enabled",{28,y+48,76,58},"ON");
            addToggle(pfx+"Mute",{108,y+48,76,58},"MUTE");
        }
        resized();
        startTimerHz(22);
    }
    ~MultibandOverlay() override {stopTimer();}
    void paint(juce::Graphics& g) override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        g.fillAll(juce::Colour::fromRGB(7,8,11));
        juce::Graphics::ScopedSaveState saved(g);
        g.addTransform(juce::AffineTransform::scale(sx,sy));
        const auto border=juce::Rectangle<float>(3,3,1154,644);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(68,70,77),8,8,
                    juce::Colour::fromRGB(13,13,17),1150,645,false));
        g.fillRoundedRectangle(border,12.f);
        g.setColour(juce::Colour::fromRGB(8,9,12));
        g.fillRoundedRectangle(border.reduced(5),9.f);
        g.setColour(red.withAlpha(.75f));
        g.drawRoundedRectangle(border.reduced(3),10.f,1.6f);
        drawNativeText(g,"ANVIL X  /  TRUE MULTIBAND DYNAMICS",{30,15,890,43},26.f,ivory,juce::Justification::centredLeft,true);
        drawNativeText(g,"Stereo-linked detectors   ·   24 dB/oct fourth-order LR filters   ·   3 independent dynamics bands",
                     {30,53,960,21},13.f,muted);
        drawNativeText(g,"CROSSOVERS",{42,103,225,28},17.f,hot,juce::Justification::centredLeft,true);
        const auto* lo=processor.state.getRawParameterValue("mbXoverLow");
        const auto* hi=processor.state.getRawParameterValue("mbXoverHigh");
        const float loHz=lo?lo->load(std::memory_order_relaxed):150.f;
        const float hiHz=hi?hi->load(std::memory_order_relaxed):4000.f;
        drawNativeText(g,"LOW  "+juce::String(loHz,0)+" Hz",{289,104,163,27},14.f,ivory,juce::Justification::centredLeft,true);
        drawNativeText(g,"HIGH  "+juce::String(hiHz,0)+" Hz",{544,104,188,27},14.f,ivory,juce::Justification::centredLeft,true);
        for(int row=0;row<3;++row){
            const int y=167+row*157;
            auto r=juce::Rectangle<float>(20.f,float(y),1120.f,144.f);
            g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(34,35,40),r.getX(),r.getY(),
                                  juce::Colour::fromRGB(12,13,16),r.getRight(),r.getBottom(),false));
            g.fillRoundedRectangle(r,8.f);
            g.setColour(juce::Colour::fromRGB(91,94,101));g.drawRoundedRectangle(r,8.f,1.f);
            g.setColour(red.withAlpha(.78f));g.fillRoundedRectangle(r.getX()+2,r.getY()+4,3,r.getHeight()-8,1.f);
            const char* band=row==0?"LOW":row==1?"MID":"HIGH";
            drawNativeText(g,juce::String(band)+" BAND",{29.f,float(y)+7,157,33},20.f,ivory,juce::Justification::centredLeft,true);
            const char* captions[]={"THRESHOLD","RATIO","ATTACK","RELEASE","KNEE","MAKEUP","TRIM"};
            const char* suffix[]={"Threshold","Ratio","Attack","Release","Knee","Makeup",""};
            const char* prefix[]={"mbLow","mbMid","mbHigh"};
            for(int col=0;col<7;++col){
                const int x=186+col*114;
                drawNativeText(g,captions[col],{float(x)-7,float(y)+8,80,20},11.f,muted,juce::Justification::centred);
                const juce::String id=juce::String(prefix[row])+suffix[col];
                const auto* value=processor.state.getRawParameterValue(id);
                const float v=value?value->load(std::memory_order_relaxed):0.f;
                juce::String displayed;
                if(col==1)displayed=juce::String(v,1)+":1";
                else if(col==2||col==3)displayed=juce::String(v,1)+" ms";
                else displayed=juce::String(v,1)+" dB";
                drawNativeText(g,displayed,{float(x)-8,float(y)+106,85,25},12.f,ivory,juce::Justification::centred,true);
            }
            const float gr=processor.multibandGainReductionDb[static_cast<size_t>(row)].load(std::memory_order_relaxed);
            g.setColour(juce::Colour::fromRGB(2,3,5));g.fillRoundedRectangle(986,float(y)+87,148,32,4.f);
            g.setColour(hot);g.fillRoundedRectangle(992,float(y)+105,std::clamp(gr/24.f,0.f,1.f)*136.f,6.f,2.f);
            drawNativeText(g,"GR  -"+juce::String(gr,1)+" dB",{993,float(y)+85,138,19},12.f,ivory,juce::Justification::centred,true);
        }
    }
    void resized() override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        auto scale=[sx,sy](juce::Rectangle<int> b){return juce::Rectangle<int>(
            juce::roundToInt(b.getX()*sx),juce::roundToInt(b.getY()*sy),
            juce::roundToInt(b.getWidth()*sx),juce::roundToInt(b.getHeight()*sy));};
        for(auto& c:dials)c.widget->setBounds(scale(c.bounds));
        for(auto& c:buttons)c.widget->setBounds(scale(c.bounds));
        for(auto& c:selects)c.widget->setBounds(scale(c.bounds));
        for(auto& c:toggles)c.widget->setBounds(scale(c.bounds));
    }
private:
    struct Dial{juce::Rectangle<int> bounds;std::unique_ptr<MetalKnob> widget;std::unique_ptr<APVTS::SliderAttachment> attachment;};
    struct Button{juce::Rectangle<int> bounds;std::unique_ptr<MetalButton> widget;};
    struct Select{juce::Rectangle<int> bounds;std::unique_ptr<MetalCombo> widget;std::unique_ptr<APVTS::ComboBoxAttachment> attachment;};
    struct Toggle{juce::Rectangle<int> bounds;std::unique_ptr<MetalToggle> widget;std::unique_ptr<APVTS::ButtonAttachment> attachment;};
    void addDial(const juce::String& id,juce::Rectangle<int> b,const char*) {
        Dial d;d.bounds=b;
        d.widget=std::make_unique<MetalKnob>(MetalKnob::Style::small,art("knob_small_png"));
        d.widget->setTooltip(id);
        addAndMakeVisible(*d.widget);
        d.attachment=std::make_unique<APVTS::SliderAttachment>(processor.state,id,*d.widget);
        dials.push_back(std::move(d));
    }
    void addToggle(const juce::String& id,juce::Rectangle<int> b,juce::String caption){
        Toggle t;t.bounds=b;
        t.widget=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),caption,
                                               art("button_idle_png"),art("button_pressed_png"));
        addAndMakeVisible(*t.widget);
        t.attachment=std::make_unique<APVTS::ButtonAttachment>(processor.state,id,*t.widget);
        toggles.push_back(std::move(t));
    }
    void addMode(const juce::String& id,juce::Rectangle<int> b){
        Select s;s.bounds=b;s.widget=std::make_unique<MetalCombo>();
        s.widget->addItemList({"COMPRESS","EXPAND"},1);
        addAndMakeVisible(*s.widget);
        s.attachment=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,id,*s.widget);
        selects.push_back(std::move(s));
    }
    void addButton(juce::String text,juce::Rectangle<int> b,std::function<void()> cb){
        Button action;action.bounds=b;
        action.widget=std::make_unique<MetalButton>(text,art("button_idle_png"),art("button_pressed_png"));
        action.widget->onClick=std::move(cb);
        addAndMakeVisible(*action.widget);buttons.push_back(std::move(action));
    }
    void timerCallback() override {if(isShowing())repaint();}
    RuptureProcessor& processor;
    std::function<void()> onClose;
    std::vector<Dial> dials;
    std::vector<Toggle> toggles;
    std::vector<Button> buttons;
    std::vector<Select> selects;
};

// HIT IQ / Phase 03: read-only analysis visualization plus three real host
// parameters. No audio buffers are read on the message thread; only atomics.
class HitIQOverlay final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    HitIQOverlay(RuptureProcessor& p,std::function<void()> close,std::function<void()> openAdaptive)
       : processor(p), onClose(std::move(close)) {
        openAdaptiveButton=std::make_unique<MetalButton>("ADAPTIVE ENGINE",art("button_idle_png"),art("button_pressed_png"));
        openAdaptiveButton->onClick=std::move(openAdaptive);
        addAndMakeVisible(*openAdaptiveButton);
        setOpaque(true);
        auto addDial=[this](const char* id,int x){
            Dial d;d.bounds={x,89,76,76};
            d.widget=std::make_unique<MetalKnob>(MetalKnob::Style::medium,art("knob_medium_png"));
            d.widget->setTooltip(id);
            addAndMakeVisible(*d.widget);
            d.link=std::make_unique<APVTS::SliderAttachment>(processor.state,id,*d.widget);
            dials.push_back(std::move(d));
        };
        addDial("hitIqSensitivity",740);
        addDial("hitIqConfidence",875);
        enable=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"DETECT",
             art("button_idle_png"),art("button_pressed_png"));
        addAndMakeVisible(*enable);
        enabledAttachment=std::make_unique<APVTS::ButtonAttachment>(processor.state,"hitIqEnabled",*enable);
        closeButton=std::make_unique<MetalButton>("CLOSE",art("button_idle_png"),art("button_pressed_png"));
        closeButton->onClick=[this]{onClose();};
        addAndMakeVisible(*closeButton);
        resized();startTimerHz(20);
    }
    ~HitIQOverlay() override {stopTimer();}
    void resized() override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        const auto scale=[sx,sy](juce::Rectangle<int> r){return juce::Rectangle<int>(
           juce::roundToInt(r.getX()*sx),juce::roundToInt(r.getY()*sy),
           juce::roundToInt(r.getWidth()*sx),juce::roundToInt(r.getHeight()*sy));};
        for(auto& dial:dials)dial.widget->setBounds(scale(dial.bounds));
        enable->setBounds(scale({603,93,106,70}));
        closeButton->setBounds(scale({1015,26,119,42}));
        openAdaptiveButton->setBounds(scale({958,185,175,40}));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(6,7,10));
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        juce::Graphics::ScopedSaveState saved(g);
        g.addTransform(juce::AffineTransform::scale(sx,sy));
        const auto outer=juce::Rectangle<float>(4,4,1152,642);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(53,51,55),4,4,
                            juce::Colour::fromRGB(12,11,16),1150,630,false));
        g.fillRoundedRectangle(outer,11.f);
        g.setColour(juce::Colour::fromRGB(6,8,12));
        g.fillRoundedRectangle(outer.reduced(6),9.f);
        g.setColour(red.withAlpha(.82f));
        g.drawRoundedRectangle(outer.reduced(3),10.f,1.5f);
        drawNativeText(g,"HIT IQ   /   DRUM EVENT RADAR",{28,17,870,41},27.f,ivory,juce::Justification::centredLeft,true);
        drawNativeText(g,"PHASE 03 RADAR  ·  PHASE 04 ADAPTIVE ENGINE AVAILABLE",{30,58,865,24},13.f,muted);
        drawNativeText(g,"DETECTION",{594,169,130,24},12.f,muted,juce::Justification::centred);
        drawNativeText(g,"SENSITIVITY",{712,169,140,24},12.f,muted,juce::Justification::centred);
        drawNativeText(g,"MIN CONFIDENCE",{854,169,132,24},12.f,muted,juce::Justification::centred);
        const auto read=[this](const char* id){auto* v=processor.state.getRawParameterValue(id);
            return v?v->load(std::memory_order_relaxed):0.f;};
        drawNativeText(g,juce::String(read("hitIqSensitivity"),0)+"%",{742,196,77,25},15.f,hot,juce::Justification::centred,true);
        drawNativeText(g,juce::String(read("hitIqConfidence"),0)+"%",{877,196,77,25},15.f,hot,juce::Justification::centred,true);
        const bool on=read("hitIqEnabled")>.5f;
        drawNativeText(g,on?"ANALYZING LIVE INPUT":"DETECTION PAUSED",{30,95,470,31},20.f,on?hot:muted,juce::Justification::centredLeft,true);
        drawNativeText(g,"Heuristic labels, not isolated stems or exact source recognition.",
                       {30,131,555,28},13.f,muted);
        auto panel=[&](juce::Rectangle<float> area){
            g.setColour(juce::Colour::fromRGB(3,6,9));g.fillRoundedRectangle(area,7.f);
            g.setColour(juce::Colour::fromRGB(82,84,91));g.drawRoundedRectangle(area,7.f,1.f);
            g.setColour(red.withAlpha(.25f));g.drawRoundedRectangle(area.reduced(3),5.f,1.f);
        };
        const juce::Rectangle<float> timeline(30,245,1100,294);
        panel(timeline);
        const std::array<const char*,4> captions={"KICK / LOW", "SNARE / MID", "HAT / HIGH", "OTHER"};
        const std::array<juce::Colour,4> colours={hot, juce::Colour::fromRGB(248,151,74),
            juce::Colour::fromRGB(110,206,232),juce::Colour::fromRGB(144,144,154)};
        for(int lane=0;lane<4;++lane){
            const float y=285.f+lane*60.f;
            drawNativeText(g,captions[size_t(lane)],{46,y-8,144,24},13.f,ivory);
            g.setColour(juce::Colour::fromRGB(46,49,57));
            g.drawHorizontalLine(int(y+33),206,1110);
            for(int tick=0;tick<=5;++tick){
                const float x=210.f+tick*179.f;
                g.setColour(juce::Colour::fromRGB(30,34,40));
                g.drawVerticalLine(int(x),269,517);
            }
        }
        const double now=processor.hitIqTimeSeconds.load(std::memory_order_acquire);
        const uint64_t last=processor.hitSequence.load(std::memory_order_acquire);
        std::array<int,4> counts{};
        HitIQ::Event latestEvent{};
        bool latestValid=false;
        const float minimum=read("hitIqConfidence")*.01f;
        for(size_t a=0;a<RuptureProcessor::hitHistorySize&&uint64_t(a)<last;++a){
            HitIQ::Event e{};
            if(!processor.readHit(last-uint64_t(a),e)||e.seconds<now-5.0)continue;
            if(e.confidence<minimum)continue;
            const int lane=juce::jlimit(0,3,int(e.kind));
            ++counts[size_t(lane)];
            if(!latestValid){latestEvent=e;latestValid=true;}
            const float x=float(210.+(e.seconds-(now-5.))*179.);
            if(x<209.f||x>1110.f)continue;
            const float bottom=317.f+lane*60.f;
            const float height=8.f+35.f*juce::jlimit(0.f,1.f,e.confidence);
            g.setColour(colours[size_t(lane)].withAlpha(.12f));
            g.fillRoundedRectangle(x-8,bottom-height-4,16,height+7,3.f);
            g.setColour(colours[size_t(lane)]);
            g.fillRoundedRectangle(x-2,bottom-height,4,height,2.f);
        }
        for(int i=0;i<4;++i){
            const auto v=juce::String(counts[size_t(i)])+" hits";
            drawNativeText(g,v,{45,309.f+i*60.f,115,20},12.f,colours[size_t(i)]);
        }
        drawNativeText(g,"LAST 5 SECONDS  //  CONFIDENCE-FILTERED EVENTS",{34,223,642,23},12.f,muted);
        for(int i=0;i<=5;++i){
            const juce::String seconds=juce::String(5-i)+"s";
            drawNativeText(g,seconds,{203.f+i*179.f,518,36,15},10.f,muted);
        }
        panel({30,552,1100,76});
        if(latestValid){
            const char* kind=latestEvent.kind==HitIQ::Kind::kick?"KICK":
                  latestEvent.kind==HitIQ::Kind::snare?"SNARE":
                  latestEvent.kind==HitIQ::Kind::hat?"HI-HAT":"OTHER";
            drawNativeText(g,juce::String("LATEST:  ")+kind,{47,562,245,33},20.f,hot,juce::Justification::centredLeft,true);
            drawNativeText(g,"CONF  "+juce::String(latestEvent.confidence*100.f,0)+"%",{295,564,180,26},16.f,ivory);
            drawNativeText(g,"ATTACK  "+juce::String(latestEvent.attackMs,1)+" ms",{474,564,220,26},15.f,ivory);
            drawNativeText(g,"DECAY  "+(latestEvent.decayMs>0?juce::String(latestEvent.decayMs,0)+" ms":"N/A"),
                           {704,564,224,26},15.f,ivory);
            drawNativeText(g,"IOI  "+(latestEvent.interOnsetMs>0?juce::String(latestEvent.interOnsetMs,0)+" ms":"FIRST HIT"),
                           {931,562,181,26},14.f,hot);
            drawNativeText(g,"LOW "+juce::String(latestEvent.bands[0]*100.f,0)+"%  |  MID "+
               juce::String(latestEvent.bands[1]*100.f,0)+"%  |  HIGH "+
               juce::String(latestEvent.bands[2]*100.f,0)+"%",{49,601,1010,19},12.f,muted);
        }else drawNativeText(g,"PLAY A DRUM LOOP TO SEE THE DETECTED TRANSIENTS",{48,565,1060,34},18.f,muted);
    }
private:
    void timerCallback() override {if(isShowing())repaint();}
    struct Dial {juce::Rectangle<int> bounds;std::unique_ptr<MetalKnob> widget;
                 std::unique_ptr<APVTS::SliderAttachment> link;};
    RuptureProcessor& processor;
    std::function<void()> onClose;
    std::vector<Dial> dials;
    std::unique_ptr<MetalToggle> enable;
    std::unique_ptr<MetalButton> openAdaptiveButton;
    std::unique_ptr<APVTS::ButtonAttachment> enabledAttachment;
    std::unique_ptr<MetalButton> closeButton;
};


// Phase 04 / Adaptive Processing: a native, host-automatable control page.
// This page is separate from the Phase 03 event radar; it never fakes detection.
class HitIQAdaptiveOverlay final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    HitIQAdaptiveOverlay(RuptureProcessor& p,std::function<void()> close)
      : processor(p), onClose(std::move(close)) {
        setOpaque(true);
        enable=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"ADAPT ON",
            art("button_idle_png"),art("button_pressed_png"));
        addAndMakeVisible(*enable);
        enabledLink=std::make_unique<APVTS::ButtonAttachment>(processor.state,"hitAdaptOn",*enable);
        auto addDial=[this](const char* id,int x){
            Dial item;item.rect={x,157,104,104};
            item.widget=std::make_unique<MetalKnob>(MetalKnob::Style::medium,art("knob_medium_png"));
            item.widget->setTooltip(id);
            addAndMakeVisible(*item.widget);
            item.link=std::make_unique<APVTS::SliderAttachment>(processor.state,id,*item.widget);
            dials.push_back(std::move(item));
        };
        addDial("hitAdaptStrength",334);
        addDial("hitAdaptReaction",550);
        mode=std::make_unique<MetalCombo>();
        const char* modes[]={"AUTO", "KICK", "SNARE", "HAT"};
        for(int i=0;i<4;++i)mode->addItem(modes[i],i+1);
        mode->setColour(juce::ComboBox::textColourId,ivory);
        addAndMakeVisible(*mode);
        modeLink=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,"hitAdaptOverride",*mode);
        radarButton=std::make_unique<MetalButton>("EVENT RADAR",art("button_idle_png"),art("button_pressed_png"));
        radarButton->onClick=[this]{onClose();};
        addAndMakeVisible(*radarButton);
        closeButton=std::make_unique<MetalButton>("CLOSE",art("button_idle_png"),art("button_pressed_png"));
        closeButton->onClick=[this]{onClose();};
        addAndMakeVisible(*closeButton);
        resized();startTimerHz(24);
    }
    ~HitIQAdaptiveOverlay() override {stopTimer();}
    void resized() override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        const auto scale=[sx,sy](juce::Rectangle<int> r){return juce::Rectangle<int>(
            juce::roundToInt(r.getX()*sx),juce::roundToInt(r.getY()*sy),
            juce::roundToInt(r.getWidth()*sx),juce::roundToInt(r.getHeight()*sy));};
        enable->setBounds(scale({108,164,154,82}));
        for(auto& dial:dials)dial.widget->setBounds(scale(dial.rect));
        mode->setBounds(scale({785,190,205,42}));
        radarButton->setBounds(scale({27,26,163,41}));
        closeButton->setBounds(scale({1014,26,118,41}));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(6,7,10));
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        juce::Graphics::ScopedSaveState saved(g);
        g.addTransform(juce::AffineTransform::scale(sx,sy));
        juce::Rectangle<float> frame{4,4,1152,642};
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(58,51,56),4,4,
            juce::Colour::fromRGB(10,12,16),1100,630,false));
        g.fillRoundedRectangle(frame,12.f);
        g.setColour(juce::Colour::fromRGB(5,7,11));g.fillRoundedRectangle(frame.reduced(6),9.f);
        g.setColour(hot.withAlpha(.78f));g.drawRoundedRectangle(frame.reduced(3),10.f,1.5f);
        drawNativeText(g,"HIT IQ   /   ADAPTIVE PROCESSING",{210,24,720,37},29.f,ivory,
            juce::Justification::centred,true);
        drawNativeText(g,"PHASE 04   ·   INPUT-DRIVEN TRANSIENT / BAND CONTROL",{110,91,920,28},16.f,muted,
            juce::Justification::centred,true);
        drawNativeText(g,"ENABLED",{112,273,142,24},13.f,muted,juce::Justification::centred);
        drawNativeText(g,"STRENGTH",{325,275,119,24},13.f,muted,juce::Justification::centred);
        drawNativeText(g,"REACTION",{540,275,119,24},13.f,muted,juce::Justification::centred);
        drawNativeText(g,"MANUAL OVERRIDE",{777,262,219,26},13.f,muted,juce::Justification::centred);
        const auto get=[this](const char* id){auto* p=processor.state.getRawParameterValue(id);
            return p?p->load(std::memory_order_relaxed):0.f;};
        drawNativeText(g,juce::String(get("hitAdaptStrength"),0)+"%",{344,300,90,26},17.f,hot,juce::Justification::centred,true);
        drawNativeText(g,juce::String(get("hitAdaptReaction"),0)+" ms",{546,300,112,26},17.f,hot,juce::Justification::centred,true);
        drawNativeText(g,"AUTO uses HIT IQ confidence; override applies a chosen response, not source separation.",
            {70,346,1030,26},15.f,muted,juce::Justification::centred);
        const bool active=get("hitAdaptOn")>.5f && get("hitAdaptStrength")>0.f;
        drawNativeText(g,active?"ADAPTIVE ENGINE ACTIVE":"ADAPTIVE ENGINE BYPASSED",{90,394,980,35},22.f,
            active?hot:muted,juce::Justification::centred,true);
        const char* names[]={"LOW IMPACT", "MID BODY", "HIGH EDGE"};
        for(int i=0;i<3;++i){
            const float x=75.f+350.f*i;
            const float gain=processor.adaptiveBandGains[size_t(i)].load(std::memory_order_relaxed);
            const auto meter=juce::Rectangle<float>(x,487,302,24);
            g.setColour(juce::Colour::fromRGB(17,20,27));g.fillRoundedRectangle(meter,5.f);
            const float offset=juce::jlimit(-.38f,.48f,gain-1.f);
            const float center=x+151.f;
            g.setColour(juce::Colour::fromRGB(95,102,108));g.fillRect(center-1.f,487.f,2.f,24.f);
            g.setColour(offset<0?juce::Colour::fromRGB(97,172,228):hot);
            const float delta=std::abs(offset)*250.f;
            if(offset<0)g.fillRoundedRectangle(center-delta,491.f,delta,16.f,3.f);
            else g.fillRoundedRectangle(center,491.f,delta,16.f,3.f);
            drawNativeText(g,names[i],{x,454,302,24},16.f,ivory,juce::Justification::centred,true);
            drawNativeText(g,juce::String((gain-1.f)*100.f,1)+"% relative gain",{x,524,302,25},14.f,muted,juce::Justification::centred);
        }
        const int kind=processor.adaptiveLastKind.load(std::memory_order_relaxed);
        const char* labels[]={"KICK", "SNARE", "HI-HAT", "AWAITING HIT"};
        const int index=juce::jlimit(0,3,kind);
        drawNativeText(g,"LAST CONFIRMED: "+juce::String(labels[index]),{75,584,480,29},17.f,hot);
        drawNativeText(g,"APPLIED EVENTS: "+juce::String(processor.adaptiveAcceptedCount.load(std::memory_order_relaxed)),
            {596,584,488,29},17.f,ivory,juce::Justification::centredRight);
    }
private:
    void timerCallback() override {if(isShowing())repaint();}
    struct Dial {juce::Rectangle<int> rect;std::unique_ptr<MetalKnob> widget;
        std::unique_ptr<APVTS::SliderAttachment> link;};
    RuptureProcessor& processor;
    std::function<void()> onClose;
    std::vector<Dial> dials;
    std::unique_ptr<MetalToggle> enable;
    std::unique_ptr<MetalCombo> mode;
    std::unique_ptr<MetalButton> closeButton,radarButton;
    std::unique_ptr<APVTS::ButtonAttachment> enabledLink;
    std::unique_ptr<APVTS::ComboBoxAttachment> modeLink;
};


// Phase 05: SUB FORGE native hardware page. All dials, toggles and selector
// attach to real APVTS parameters; all measurement panels read DSP atomics.
class SubForgeOverlay final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    explicit SubForgeOverlay(RuptureProcessor& p,std::function<void()> close)
        :processor(p),onClose(std::move(close)) {
        setOpaque(true);
        enable=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"SUB ON",
              art("button_idle_png"),art("button_pressed_png"));
        addAndMakeVisible(*enable);
        enableLink=std::make_unique<APVTS::ButtonAttachment>(processor.state,"subForgeOn",*enable);
        mono=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"MONO SUB",
              art("button_idle_png"),art("button_pressed_png"));
        addAndMakeVisible(*mono);
        monoLink=std::make_unique<APVTS::ButtonAttachment>(processor.state,"subForgeMono",*mono);
        key=std::make_unique<MetalCombo>();
        for(int i=0;i<3;++i)key->addItem(i==0?"AUTO":i==1?"SIDECHAIN":"INTERNAL",i+1);
        key->setColour(juce::ComboBox::textColourId,ivory);
        addAndMakeVisible(*key);
        keyLink=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,"subForgeKey",*key);
        struct Spec {const char* parameter;const char* text;int x;int y;};
        for(const auto& def:std::array<Spec,8>{{
            {"subForgeFreq","FOCUS",75,184},
            {"subForgeThreshold","THRESHOLD",292,184},
            {"subForgeDuck","DUCK DEPTH",509,184},
            {"subForgeAttack","ATTACK",726,184},
            {"subForgeRelease","RELEASE",943,184},
            {"subForgeOverlap","OVERLAP",292,343},
            {"subForgeHarmonics","HARMONICS",509,343},
            {"subForgeColor","HARMONIC COLOR",726,343}
        }}) {
            Dial d;d.id=def.parameter;d.caption=def.text;
            d.rect={def.x,def.y,94,94};
            d.control=std::make_unique<MetalKnob>(MetalKnob::Style::medium,art("knob_medium_png"));
            d.control->setTooltip(def.text);
            addAndMakeVisible(*d.control);
            d.link=std::make_unique<APVTS::SliderAttachment>(processor.state,d.id,*d.control);
            dials.push_back(std::move(d));
        }
        closeButton=std::make_unique<MetalButton>("CLOSE",art("button_idle_png"),art("button_pressed_png"));
        closeButton->onClick=[this]{onClose();};
        addAndMakeVisible(*closeButton);
        resized();startTimerHz(24);
    }
    ~SubForgeOverlay() override {stopTimer();}
    void resized() override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        const auto scale=[sx,sy](juce::Rectangle<int> r){return juce::Rectangle<int>{
            juce::roundToInt(r.getX()*sx),juce::roundToInt(r.getY()*sy),
            juce::roundToInt(r.getWidth()*sx),juce::roundToInt(r.getHeight()*sy)};};
        enable->setBounds(scale({72,102,130,64}));
        key->setBounds(scale({282,113,202,40}));
        mono->setBounds(scale({558,102,145,64}));
        for(auto& d:dials)d.control->setBounds(scale(d.rect));
        closeButton->setBounds(scale({1016,25,116,42}));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(4,5,8));
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        juce::Graphics::ScopedSaveState saved(g);
        g.addTransform(juce::AffineTransform::scale(sx,sy));
        const auto outer=juce::Rectangle<float>(5,5,1150,640);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(67,64,73),10,5,
                      juce::Colour::fromRGB(8,9,13),1139,645,false));
        g.fillRoundedRectangle(outer,14.f);
        g.setColour(juce::Colour::fromRGB(7,9,13));
        g.fillRoundedRectangle(outer.reduced(6),10.f);
        g.setColour(hot.withAlpha(.67f));g.drawRoundedRectangle(outer.reduced(3),11.f,1.6f);
        drawNativeText(g,"SUB FORGE   /   KICK + 808 INTERACTION",{211,22,744,40},27.f,ivory,
                       juce::Justification::centred,true);
        drawNativeText(g,"LOW-END SIDECHAIN   //   SPECTRAL FOCUS   //   MONO BASS   //   HARMONIC TRANSLATION",
                       {112,67,932,26},13.f,muted,juce::Justification::centred);
        drawNativeText(g,"ACTIVE",{83,160,112,22},12.f,muted,juce::Justification::centred);
        drawNativeText(g,"KEY SOURCE",{293,159,179,22},12.f,muted,juce::Justification::centred);
        drawNativeText(g,"MONO BELOW FOCUS",{566,159,132,22},12.f,muted,juce::Justification::centred);
        const bool enabled=param("subForgeOn")>.5f;
        const int mode=juce::roundToInt(param("subForgeKey"));
        const auto subTelemetry = processor.readSubForgeTelemetry();
        const bool ext = subTelemetry.externalUsed;
        juce::String source=ext?"EXTERNAL BUS ACTIVE":(mode==1?"NO EXTERNAL BUS":"INTERNAL HIT IQ KEY");
        if(!enabled)source="SUB FORGE BYPASSED";
        drawNativeText(g,source,{763,115,277,34},17.f,enabled?hot:muted,juce::Justification::centred,true);
        for(const auto& d:dials){
            drawNativeText(g,d.caption,{float(d.rect.getX())-9.f,float(d.rect.getY()+101),112.f,21.f},12.f,
                           muted,juce::Justification::centred,true);
            const auto v=param(d.id);
            const juce::String id(d.id);
            const juce::String suffix=(id=="subForgeFreq")?" Hz":
                 (id=="subForgeThreshold"||id=="subForgeDuck")?" dB":
                 (id=="subForgeAttack"||id=="subForgeRelease")?" ms":" %";
            drawNativeText(g,juce::String(v,(v<10.f?1:0))+suffix,
                           {float(d.rect.getX())-9.f,float(d.rect.getY()+124),112.f,22.f},14.f,hot,
                           juce::Justification::centred);
        }
        const auto gr=subTelemetry.reductionDb;
        const auto keyDb=subTelemetry.keyDb;
        const auto bassDb=subTelemetry.bassDb;
        const auto overlap=subTelemetry.overlap;
        const auto phase=subTelemetry.correlation;
        const auto harmonics=subTelemetry.harmonics;
        screen(g,{75,486,1010,113});
        const std::array<const char*,5> labels={"DUCK dB","KICK KEY","808 BASS","OVERLAP","PHASE CORR"};
        const std::array<juce::String,5> values={juce::String(gr,1),juce::String(keyDb,1)+" dB",
                juce::String(bassDb,1)+" dB",juce::String(overlap*100.f,0)+"%",juce::String(phase,2)};
        for(size_t i=0;i<labels.size();++i){
            const float x=92.f+float(i)*201.f;
            drawNativeText(g,labels[i],{x,494,180,23},12.f,muted,juce::Justification::centred,true);
            drawNativeText(g,values[i],{x,522,180,35},25.f,(i==0)?hot:ivory,
                           juce::Justification::centred,true);
        }
        const float span=std::clamp(gr/18.f,0.f,1.f);
        g.setColour(juce::Colour::fromRGB(69,20,22));g.fillRoundedRectangle(95,569,970,12,3.f);
        g.setGradientFill(juce::ColourGradient(hot,95,569,red.darker(.7f),950,580,false));
        g.fillRoundedRectangle(95,569,970*span,12,3.f);
        drawNativeText(g,"HARMONIC ACTIVITY: "+juce::String(harmonics*100.f,1)+"%  •  phase is advisory only",
                       {83,604,989,27},12.f,muted,juce::Justification::centred);
    }
private:
    float param(const char* id) const noexcept {auto* p=processor.state.getRawParameterValue(id);
        return p?p->load(std::memory_order_relaxed):0.f;}
    void timerCallback() override {if(isShowing())repaint();}
    struct Dial{const char* id=nullptr;const char* caption=nullptr;juce::Rectangle<int> rect;
                std::unique_ptr<MetalKnob> control;std::unique_ptr<APVTS::SliderAttachment> link;};
    RuptureProcessor& processor;
    std::function<void()> onClose;
    std::vector<Dial> dials;
    std::unique_ptr<MetalToggle> enable,mono;
    std::unique_ptr<MetalCombo> key;
    std::unique_ptr<MetalButton> closeButton;
    std::unique_ptr<APVTS::ButtonAttachment> enableLink,monoLink;
    std::unique_ptr<APVTS::ComboBoxAttachment> keyLink;
};


// Phase 06: dedicated hardware-styled IMPACT GUARD editor; all widgets use
// APVTS attachments and draw their own state (no bitmap hotspots).
class ImpactGuardOverlay final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    ImpactGuardOverlay(RuptureProcessor& proc,std::function<void()> close)
        :processor(proc),onClose(std::move(close)){
        setOpaque(true);
        enabled=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"GUARD ON",
             art("button_idle_png"),art("button_pressed_png"));
        enabledLink=std::make_unique<APVTS::ButtonAttachment>(processor.state,"impactOn",*enabled);
        addAndMakeVisible(*enabled);
        safety=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"PEAK SAFE",
             art("button_idle_png"),art("button_pressed_png"));
        safetyLink=std::make_unique<APVTS::ButtonAttachment>(processor.state,"impactPeakSafety",*safety);
        addAndMakeVisible(*safety);
        mode=std::make_unique<MetalCombo>();
        mode->addItemList({"SOFT","HARD","HYBRID"},1);
        mode->setColour(juce::ComboBox::textColourId,ivory);
        modeLink=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,"impactShape",*mode);
        addAndMakeVisible(*mode);
        detector=std::make_unique<MetalCombo>();
        detector->addItemList({"2X","4X","8X"},1);
        detector->setColour(juce::ComboBox::textColourId,ivory);
        detectorLink=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,"impactDetector",*detector);
        addAndMakeVisible(*detector);
        struct Spec{const char* id;const char* label;int x;int y;};
        for(const auto& spec:std::array<Spec,6>{{
            {"impactDrive","DRIVE",80,245},
            {"impactSustain","SUSTAIN",248,245},
            {"impactProtect","ATTACK PROTECT",416,245},
            {"impactCeiling","CEILING",584,245},
            {"impactAttack","DETECT ATTACK",752,245},
            {"impactRelease","RECOVERY",920,245}
        }}){
            Dial dial;dial.id=spec.id;dial.label=spec.label;dial.bounds={spec.x, spec.y, 94, 94};
            dial.widget=std::make_unique<MetalKnob>(MetalKnob::Style::medium,art("knob_medium_png"));
            dial.widget->setTooltip(spec.label);
            dial.link=std::make_unique<APVTS::SliderAttachment>(processor.state,dial.id,*dial.widget);
            addAndMakeVisible(*dial.widget);
            dials.push_back(std::move(dial));
        }
        closeButton=std::make_unique<MetalButton>("CLOSE",art("button_idle_png"),art("button_pressed_png"));
        closeButton->onClick=[this]{onClose();};addAndMakeVisible(*closeButton);
        resized();startTimerHz(24);
    }
    ~ImpactGuardOverlay() override {stopTimer();}
    void resized() override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        const auto scale=[sx,sy](juce::Rectangle<int> b){return juce::Rectangle<int>{
            juce::roundToInt(b.getX()*sx),juce::roundToInt(b.getY()*sy),
            juce::roundToInt(b.getWidth()*sx),juce::roundToInt(b.getHeight()*sy)};};
        enabled->setBounds(scale({69,100,149,60}));
        safety->setBounds(scale({237,100,151,60}));
        mode->setBounds(scale({480,113,160,36}));
        detector->setBounds(scale({731,113,157,36}));
        for(auto& d:dials)d.widget->setBounds(scale(d.bounds));
        closeButton->setBounds(scale({1016,24,119,42}));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(black);
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        juce::Graphics::ScopedSaveState saved(g);
        g.addTransform(juce::AffineTransform::scale(sx,sy));
        const auto panel=juce::Rectangle<float>(5,5,1150,640);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(67,63,68),9,7,
                   juce::Colour::fromRGB(8,9,13),1139,645,false));
        g.fillRoundedRectangle(panel,14.f);
        g.setColour(juce::Colour::fromRGB(8,10,14));g.fillRoundedRectangle(panel.reduced(6),10.f);
        g.setColour(red.withAlpha(.7f));g.drawRoundedRectangle(panel.reduced(3),11.f,1.8f);
        drawNativeText(g,"IMPACT GUARD    /    TRANSIENT-AWARE CLIPPING",
            {182,22,808,39},27.f,ivory,juce::Justification::centred,true);
        drawNativeText(g,"ATTACK PRESERVATION   •   SUSTAIN CONTOUR   •   OVERSAMPLED CLIP ENGINE",
            {155,65,850,24},13.f,muted,juce::Justification::centred);
        drawNativeText(g,"CLIP SHAPE",{476,162,169,18},12.f,muted,juce::Justification::centred);
        drawNativeText(g,"PEAK METER RATE",{726,162,166,18},12.f,muted,juce::Justification::centred);
        drawNativeText(g,"EXISTING ENGINE: FIXED 8X OVERSAMPLING / SELECTED RATE CHANGES PEAK METER ONLY",
            {143,181,874,20},10.f,muted,juce::Justification::centred);
        for(const auto& d:dials){
            const float x=float(d.bounds.getX())-10.f;
            const float y=float(d.bounds.getY()+102);
            drawNativeText(g,d.label,{x,y,115,21},11.f,muted,juce::Justification::centred,true);
            const auto v=param(d.id);
            const juce::String id(d.id);
            const juce::String suffix=(id=="impactProtect")?"%":
                (id=="impactAttack"||id=="impactRelease")?"ms":"dB";
            drawNativeText(g,juce::String(v,v<10.f?1:0)+" "+suffix,{x,y+23,115,24},16.f,hot,
                juce::Justification::centred);
        }
        screen(g,{74,409,1012,66});
        const float hitActivity=juce::jlimit(0.f,1.f,
            processor.impactAttackMeter.load(std::memory_order_relaxed));
        drawNativeText(g,"LIVE TRANSIENT ACTIVITY",{96,414,269,22},13.f,muted,
                       juce::Justification::centredLeft,true);
        g.setColour(juce::Colour::fromRGB(60,19,21));
        g.fillRoundedRectangle(371,429,674,12,4.f);
        g.setGradientFill(juce::ColourGradient(red,371,429,hot,1045,441,false));
        g.fillRoundedRectangle(371,429,674*hitActivity,12,4.f);
        drawNativeText(g,"Attack / sustain analysis is driven by the actual stereo-linked detector",
                       {97,445,942,22},12.f,muted,juce::Justification::centred);
        screen(g,{70,494,1016,114});
        const float gr=processor.impactReductionDb.load(std::memory_order_relaxed);
        const float attack=processor.impactAttackMeter.load(std::memory_order_relaxed);
        const float peakInput=processor.impactPeakIn.load(std::memory_order_relaxed);
        const float peakOutput=processor.impactPeakOut.load(std::memory_order_relaxed);
        const auto truePeak=processor.impactTruePeak.load(std::memory_order_relaxed);
        const std::array<juce::String,4> values={
            juce::String(gr,1)+" dB",juce::String(attack*100.f,0)+"%",
            juce::String(juce::Decibels::gainToDecibels(peakOutput,-96.f),1)+" dBFS",
            juce::String(juce::Decibels::gainToDecibels(truePeak,-96.f),1)+" dBTP"};
        const std::array<const char*,4> captions={"CLIP REDUCTION","ATTACK ACTIVITY","8X CLIP OUTPUT PEAK","4X OUTPUT TP EST."};
        for(int i=0;i<4;++i){
            const float x=80.f+i*252.f;
            drawNativeText(g,captions[size_t(i)],{x,504,239,20},12.f,muted,juce::Justification::centred,true);
            drawNativeText(g,values[size_t(i)],{x,526,239,36},24.f,i==0?hot:ivory,juce::Justification::centred,true);
        }
        const float percent=juce::jlimit(0.f,1.f,gr/24.f);
        g.setColour(juce::Colour::fromRGB(63,17,20));g.fillRoundedRectangle(100,579,956,11,3.f);
        g.setGradientFill(juce::ColourGradient(hot,100,579,red.darker(.7f),1000,587,false));
        g.fillRoundedRectangle(100,579,956*percent,11,3.f);
        drawNativeText(g,"4X OUTPUT TRUE-PEAK ESTIMATE IS NOT A CERTIFIED ITU-R BS.1770 METER",
                       {100,608,960,20},10.f,muted,juce::Justification::centred);
        if(param("impactOn")<.5f)
            drawNativeText(g,"IMPACT GUARD IS BYPASSED",{917,117,223,31},16.f,hot,juce::Justification::centred,true);
    }
private:
    float param(const char* id) const noexcept {const auto* p=processor.state.getRawParameterValue(id);
        return p?p->load(std::memory_order_relaxed):0.f;}
    void timerCallback() override {if(isShowing())repaint();}
    struct Dial{const char* id=nullptr;const char* label=nullptr;juce::Rectangle<int> bounds;
       std::unique_ptr<MetalKnob> widget;std::unique_ptr<APVTS::SliderAttachment> link;};
    RuptureProcessor& processor;
    std::function<void()> onClose;
    std::vector<Dial> dials;
    std::unique_ptr<MetalToggle> enabled,safety;
    std::unique_ptr<MetalCombo> mode,detector;
    std::unique_ptr<MetalButton> closeButton;
    std::unique_ptr<APVTS::ButtonAttachment> enabledLink,safetyLink;
    std::unique_ptr<APVTS::ComboBoxAttachment> modeLink,detectorLink;
};


// Phase 07 — a fully native, independent RESONANCE SURGERY control surface.
// All knobs, mode switches and display data are live JUCE components/atomics.
class ResonanceOverlay final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    explicit ResonanceOverlay(RuptureProcessor& owner,std::function<void()> close)
      : processor(owner),onClose(std::move(close)) {
        setOpaque(true);
        enabled=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"SURGERY ON",
                    art("button_idle_png"),art("button_pressed_png"));
        enableAttachment=std::make_unique<APVTS::ButtonAttachment>(processor.state,"resonanceOn",*enabled);
        addAndMakeVisible(*enabled);
        mode=std::make_unique<MetalCombo>();
        mode->addItemList({"AUTO DETECT","TUNED / MANUAL"},1);
        modeAttachment=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,"resonanceMode",*mode);
        addAndMakeVisible(*mode);
        struct Spec {const char* id;const char* name;int x,y;};
        for(const auto& spec:std::array<Spec,9>{{
            {"resonanceAmount","REMOVAL",96,282},
            {"resonanceSensitivity","SENSITIVITY",303,282},
            {"resonanceQ","SELECTIVITY / Q",510,282},
            {"resonanceDecay","RING RECOVERY",717,282},
            {"resonanceProtect","ATTACK PRESERVE",924,282},
            {"resonanceFreq1","FREQUENCY 1",173,420},
            {"resonanceFreq2","FREQUENCY 2",410,420},
            {"resonanceSubSafe","SUB PRESERVE",647,420},
            {"resonanceMix","WET / DRY",884,420}
        }}){
            Dial d;d.id=spec.id;d.label=spec.name;d.bounds={spec.x,spec.y,74,74};
            d.knob=std::make_unique<MetalKnob>(MetalKnob::Style::medium,art("knob_medium_png"));
            d.knob->setTooltip(juce::String(spec.name)+" | double click to restore default");
            d.link=std::make_unique<APVTS::SliderAttachment>(processor.state,d.id,*d.knob);
            addAndMakeVisible(*d.knob);dials.push_back(std::move(d));
        }
        closeButton=std::make_unique<MetalButton>("CLOSE",art("button_idle_png"),art("button_pressed_png"));
        closeButton->onClick=[this]{onClose();};addAndMakeVisible(*closeButton);
        resized();startTimerHz(24);
    }
    ~ResonanceOverlay() override{stopTimer();}
    void resized() override {
        const float sx=getWidth()/1160.f,sy=getHeight()/650.f;
        const auto scale=[sx,sy](juce::Rectangle<int> r){
            return juce::Rectangle<int>{juce::roundToInt(r.getX()*sx),juce::roundToInt(r.getY()*sy),
                                        juce::roundToInt(r.getWidth()*sx),juce::roundToInt(r.getHeight()*sy)};};
        enabled->setBounds(scale({70,105,163,52}));
        mode->setBounds(scale({305,112,190,37}));
        for(auto& d:dials)d.knob->setBounds(scale(d.bounds));
        closeButton->setBounds(scale({1016,26,119,39}));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(6,7,10));
        juce::Graphics::ScopedSaveState transform(g);
        g.addTransform(juce::AffineTransform::scale(float(getWidth())/1160.f,float(getHeight())/650.f));
        const auto chassis=juce::Rectangle<float>(5,5,1150,640);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(63,68,76),7,7,
                           juce::Colour::fromRGB(8,9,13),1150,642,false));
        g.fillRoundedRectangle(chassis,12.f);
        g.setColour(juce::Colour::fromRGB(11,13,18));g.fillRoundedRectangle(chassis.reduced(7),8.f);
        g.setColour(hot.withAlpha(.54f));g.drawRoundedRectangle(chassis.reduced(4),10.f,1.45f);
        // Machined flanges, corner fasteners, and reflected edge accents.
        for(const auto& screw:std::array<juce::Point<float>,4>{{{26,27},{1133,27},{26,626},{1133,626}}}){
            g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(183,185,192),screw.x-4,screw.y-5,
                        juce::Colour::fromRGB(30,33,40),screw.x+7,screw.y+6,false));
            g.fillEllipse(screw.x-5,screw.y-5,10,10);
            g.setColour(juce::Colour::fromRGB(12,13,16));g.drawLine(screw.x-2,screw.y+2,screw.x+2,screw.y-2,1.f);
        }
        drawNativeText(g,"OCR  AUDIO     /     RESONANCE SURGERY",{58,21,960,38},29.f,ivory,
                       juce::Justification::centredLeft,true);
        drawNativeText(g,"TWO ADAPTIVE NOTCHES   /   PROTECTED ATTACKS   /   LIVE SPECTRAL DIAGNOSTICS",
                       {67,67,1010,24},12.f,muted,juce::Justification::centredLeft);
        drawNativeText(g,"DETECTION MODE",{523,118,178,23},13.f,muted,juce::Justification::centredLeft,true);
        const bool active=parameter("resonanceOn")>.5f;
        drawNativeText(g,active?"TRACKING ENABLED":"BYPASSED",{824,110,182,37},15.f,
                       active?hot:muted,juce::Justification::centredRight,true);
        screen(g,{63,177,1030,83});
        // Logarithmic frequency plot. Orange bands are the ACTUAL tracked centers;
        // colored troughs visualize requested dynamic attenuation, not FFT data.
        const auto freq1=processor.resonanceFreq1.load(std::memory_order_relaxed);
        const auto freq2=processor.resonanceFreq2.load(std::memory_order_relaxed);
        const auto gr1=processor.resonanceReduction1.load(std::memory_order_relaxed);
        const auto gr2=processor.resonanceReduction2.load(std::memory_order_relaxed);
        const auto confidence1=processor.resonanceConfidence1.load(std::memory_order_relaxed);
        const auto confidence2=processor.resonanceConfidence2.load(std::memory_order_relaxed);
        const auto mapHz=[](float hz){return 75.f+1010.f*std::log(juce::jlimit(55.f,8000.f,hz)/55.f)/std::log(8000.f/55.f);};
        for(const float tick:std::array<float,7>{60.f,100.f,200.f,500.f,1000.f,3000.f,8000.f}){
            const float x=mapHz(tick);
            g.setColour(juce::Colour::fromRGB(123,43,43).withAlpha(.40f));
            g.drawVerticalLine(juce::roundToInt(x),181.f,254.f);
            drawNativeText(g,juce::String(int(tick))+(tick>=1000.f?" Hz":""),{x-32,239,64,14},10.f,muted,juce::Justification::centred);
        }
        juce::Path response;
        for(int i=0;i<=260;++i){
            const float t=float(i)/260.f;
            const float f=55.f*std::pow(8000.f/55.f,t);
            const auto notch=[&](float center,float reduction){
                const float delta=std::log(f/juce::jmax(center,55.f));
                return reduction*std::exp(-delta*delta*juce::jmax(1.f,parameter("resonanceQ"))*.55f);
            };
            const float depth=notch(juce::jmax(55.f,freq1),gr1)+notch(juce::jmax(55.f,freq2),gr2);
            const float x=75.f+1010.f*t,y=201.f+juce::jlimit(0.f,32.f,depth)*1.42f;
            if(i==0)response.startNewSubPath(x,y);else response.lineTo(x,y);
        }
        glowLine(g,response);
        for(const auto& band:std::array<std::array<float,3>,2>{{{{freq1,gr1,confidence1}},{{freq2,gr2,confidence2}}}}){
            if(band[0]<=0.f)continue;
            const float x=mapHz(band[0]);
            g.setColour(hot.withAlpha(.22f+.57f*juce::jlimit(0.f,1.f,band[2])));
            g.drawVerticalLine(juce::roundToInt(x),187.f,229.f);
            g.fillEllipse(x-3.5f,193.f+juce::jlimit(0.f,18.f,band[1])*1.6f,7.f,7.f);
        }
        for(const auto& d:dials){
            const float x=float(d.bounds.getX())-22.f,y=float(d.bounds.getY()+78);
            drawNativeText(g,d.label,{x,y,120,20},11.f,muted,juce::Justification::centred,true);
            const auto v=parameter(d.id);
            const juce::String suffix=juce::String(d.id).contains("Freq")||juce::String(d.id).contains("Safe")?" Hz":
                juce::String(d.id).contains("Decay")||juce::String(d.id).contains("Protect")?" ms":
                juce::String(d.id)=="resonanceQ"?" Q":" %";
            drawNativeText(g,juce::String(v,(v<10.f?1:0))+suffix,{x,y+20,120,22},14.f,hot,
                            juce::Justification::centred,true);
        }
        screen(g,{65,545,1030,74});
        const auto energy=processor.resonanceEnergyDb.load(std::memory_order_relaxed);
        for(int i=0;i<4;++i){
            const int x=80+i*251;
            const char* title=i==0?"PRIMARY RESONANCE":i==1?"SECONDARY RESONANCE":
                              i==2?"MAXIMUM CUT":"INPUT ENERGY";
            const juce::String value=i==0?juce::String(freq1,0)+" Hz":
               i==1?juce::String(freq2,0)+" Hz":
               i==2?juce::String(juce::jmax(gr1,gr2),1)+" dB":juce::String(energy,1)+" dBFS";
            drawNativeText(g,title,{float(x),551,230,19},12.f,muted,juce::Justification::centred,true);
            drawNativeText(g,value,{float(x),571,230,37},24.f,i==2?hot:ivory,
                            juce::Justification::centred,true);
        }
        drawNativeText(g,"AUTO MODE WORKS ON MIXED AUDIO; TUNED MODE TARGETS FIXED FREQUENCIES",
                       {82,623,999,17},10.f,muted,juce::Justification::centred);
        if(!active)drawNativeText(g,"RES SURGERY IS OFF",{800,74,216,22},12.f,muted,juce::Justification::centredRight);
    }
private:
    float parameter(const char* id) const noexcept{
        const auto* value=processor.state.getRawParameterValue(id);
        return value?value->load(std::memory_order_relaxed):0.f;
    }
    void timerCallback() override {if(isShowing())repaint();}
    struct Dial {const char* id=nullptr;const char* label=nullptr;juce::Rectangle<int> bounds;
        std::unique_ptr<MetalKnob> knob;std::unique_ptr<APVTS::SliderAttachment> link;};
    RuptureProcessor& processor;
    std::function<void()> onClose;
    std::vector<Dial> dials;
    std::unique_ptr<MetalToggle> enabled;
    std::unique_ptr<MetalCombo> mode;
    std::unique_ptr<MetalButton> closeButton;
    std::unique_ptr<APVTS::ButtonAttachment> enableAttachment;
    std::unique_ptr<APVTS::ComboBoxAttachment> modeAttachment;
};

juce::Rectangle<int> RuptureEditor::scaled(juce::Rectangle<int> r,float sx,float sy){
    return {juce::roundToInt(r.getX()*sx),juce::roundToInt(r.getY()*sy),
            juce::roundToInt(r.getWidth()*sx),juce::roundToInt(r.getHeight()*sy)};
}
void RuptureEditor::addPanel(juce::String name,juce::Rectangle<int> bounds){panels.push_back({bounds,art("panel_"+name+"_png")});}
void RuptureEditor::addKnob(const char* id,const char* title,int x,int y,int d,MetalKnob::Style kind){
    Knob item;item.id=id;item.name=title;
    item.bounds=kind==MetalKnob::Style::numeric
                ?juce::Rectangle<int>(x-36,y-10,72,20)
                :juce::Rectangle<int>(x-d/2,y-d/2,d,d);
    const juce::String texture=kind==MetalKnob::Style::large?"knob_large_png":
                              kind==MetalKnob::Style::medium?"knob_medium_png":"knob_small_png";
    item.view=std::make_unique<MetalKnob>(kind,art(texture));
    item.view->setTooltip(juce::String(title)+" | drag up/down, mouse wheel, or double-click to reset");
    if(auto* par=processor.state.getParameter(id))
        item.view->setDoubleClickReturnValue(true,par->convertFrom0to1(par->getDefaultValue()));
    const juce::String parameterName(id); // own the ID; EQ IDs are created dynamically
    item.view->onValueChange=[this,parameterName]{
        // A moving knob must give honest feedback if its processing stage is OFF.
        // v0.6 could appear broken because EQ, multiband, filter and dynamics
        // are intentionally disabled in older factory presets.
        juce::String enable;
        if(parameterName.startsWith("eq"))enable="eqOn";
        else if(parameterName=="hpf"||parameterName=="lpf"||parameterName=="tilt")enable="filterOn";
        else if(parameterName.startsWith("mb"))enable="mbOn";
        else if(parameterName.startsWith("dyn"))enable="dynamicsOn";
        else if(parameterName=="sizzle"||parameterName=="air"||parameterName=="grit")enable="sizzleOn";
        if(enable.isNotEmpty() && getParameter(enable.toRawUTF8())<.5f)
            setMessage(parameterName.toUpperCase()+" SET / MODULE IS OFF - ENABLE ITS RED SWITCH");
        else setMessage(parameterName.toUpperCase()+"  "+juce::String(getParameter(parameterName.toRawUTF8()),1));
    };
    addAndMakeVisible(*item.view);
    item.attachment=std::make_unique<APVTS::SliderAttachment>(processor.state,id,*item.view);
    knobs.push_back(std::move(item));
}
void RuptureEditor::addToggle(const char* id,juce::Rectangle<int> bounds,juce::String caption){
    Toggle item;item.id=id;item.bounds=bounds;
    item.view=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),caption,
                                             art("button_idle_png"),art("button_pressed_png"));
    item.view->setTooltip(juce::String("Toggle ")+id);
    const juce::String toggleName(id);
    item.view->onClick=[this,toggleName]{
        setMessage(toggleName.toUpperCase()+"  "+(getParameter(toggleName.toRawUTF8())>.5f?"ON":"OFF"));
    };
    addAndMakeVisible(*item.view);
    item.attachment=std::make_unique<APVTS::ButtonAttachment>(processor.state,id,*item.view);
    toggles.push_back(std::move(item));
}
void RuptureEditor::addCombo(const char* id,juce::StringArray choices,juce::Rectangle<int> bounds){
    Combo item;item.bounds=bounds;item.view=std::make_unique<MetalCombo>();
    item.view->addItemList(choices,1);
    item.view->setColour(juce::ComboBox::textColourId, ivory);
    item.view->setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    item.view->setTooltip(juce::String("Choose ")+id);
    addAndMakeVisible(*item.view);
    item.attachment=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,id,*item.view);
    combos.push_back(std::move(item));
}
void RuptureEditor::addButton(juce::String name,juce::Rectangle<int> r,std::function<void()> fn){
    Action action;action.bounds=r;
    action.view=std::make_unique<MetalButton>(name,art("button_idle_png"),art("button_pressed_png"));
    action.view->onClick=std::move(fn);
    addAndMakeVisible(*action.view);
    actions.push_back(std::move(action));
}
InteractiveEqGraph::InteractiveEqGraph(juce::AudioProcessorValueTreeState& tree):state(tree){
    setInterceptsMouseClicks(true,false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    // juce::Component does not itself implement TooltipClient. The EQ
    // graph retains its drag cursor and direct host-automation gestures.
}
juce::RangedAudioParameter* InteractiveEqGraph::parameter(const juce::String& id) const {
    return state.getParameter(id);
}
juce::Point<float> InteractiveEqGraph::getNode(int index) const {
    const auto& bounds=getLocalBounds().toFloat().reduced(7.f);
    const juce::String freqId="eqFreq"+juce::String(index+1);
    const juce::String gainId="eq"+juce::String(index+1);
    const float hz=state.getRawParameterValue(freqId)->load(std::memory_order_relaxed);
    const float db=state.getRawParameterValue(gainId)->load(std::memory_order_relaxed);
    const float norm=juce::jlimit(0.f,1.f,std::log10(juce::jmax(20.f,hz)/20.f)/3.f);
    return {bounds.getX()+bounds.getWidth()*norm,
            bounds.getCentreY()-juce::jlimit(-12.f,12.f,db)/12.f*bounds.getHeight()*.49f};
}
void InteractiveEqGraph::setNode(int index,juce::Point<float> position){
    const auto r=getLocalBounds().toFloat().reduced(7.f);
    const float x=juce::jlimit(0.f,1.f,(position.x-r.getX())/r.getWidth());
    const float y=juce::jlimit(-1.f,1.f,(r.getCentreY()-position.y)/(r.getHeight()*.49f));
    const float hz=20.f*std::pow(1000.f,x), gain=12.f*y;
    if(auto* param=parameter("eqFreq"+juce::String(index+1)))
        param->setValueNotifyingHost(param->convertTo0to1(hz));
    if(auto* param=parameter("eq"+juce::String(index+1)))
        param->setValueNotifyingHost(param->convertTo0to1(gain));
    repaint();
}
void InteractiveEqGraph::mouseDown(const juce::MouseEvent& e){
    dragging=-1;
    auto best=std::numeric_limits<float>::max();
    for(int i=0;i<4;++i){
        const auto d=e.position.getDistanceSquaredFrom(getNode(i));
        if(d<best && d<400.f){best=d;dragging=i;}
    }
    if(dragging<0)return;
    if(auto* p=parameter("eqFreq"+juce::String(dragging+1)))p->beginChangeGesture();
    if(auto* p=parameter("eq"+juce::String(dragging+1)))p->beginChangeGesture();
    setNode(dragging,e.position);
}
void InteractiveEqGraph::mouseDrag(const juce::MouseEvent& e){
    if(dragging>=0)setNode(dragging,e.position);
}
void InteractiveEqGraph::mouseUp(const juce::MouseEvent&){
    if(dragging<0)return;
    if(auto* p=parameter("eqFreq"+juce::String(dragging+1)))p->endChangeGesture();
    if(auto* p=parameter("eq"+juce::String(dragging+1)))p->endChangeGesture();
    dragging=-1;
}
void InteractiveEqGraph::paint(juce::Graphics& g){
    for(int i=0;i<4;++i){
        const auto xy=getNode(i);
        g.setColour(juce::Colour::fromRGB(242,43,32).withAlpha(.21f));
        g.fillEllipse(xy.x-14.f,xy.y-14.f,28.f,28.f);
        g.setColour(juce::Colours::black);
        g.fillEllipse(xy.x-9.f,xy.y-9.f,18.f,18.f);
        g.setColour(juce::Colour::fromRGB(255,66,49));
        g.drawEllipse(xy.x-9.f,xy.y-9.f,18.f,18.f,2.f);
        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(11.f,juce::Font::bold)));
        g.drawFittedText(juce::String(i+1),juce::Rectangle<float>(xy.x-6.f,xy.y-7.f,12.f,14.f).toNearestInt(),juce::Justification::centred,1);
    }
}


// Phase 08: the rack is an honest view of the existing fixed-order DSP, with
// live parameter attachments. A draggable/reorderable routing engine belongs
// to the later advanced-routing phase and is intentionally not simulated here.
class FXChainWorkspace final : public juce::Component, private juce::Timer {
public:
    using APVTS=juce::AudioProcessorValueTreeState;
    explicit FXChainWorkspace(RuptureProcessor& p):processor(p){
        setOpaque(true);
        struct Descriptor {const char* title;const char* enabled;const char* value;const char* caption;};
        constexpr Descriptor descriptors[]={
            {"SATURATE","heatOn","heat","DRIVE / dB"},
            {"COMPRESS","dynamicsOn","dynThreshold","THRESHOLD / dB"},
            {"EQUALIZE","eqOn","eq1","BAND 1 / dB"},
            {"EXCITER","exciterOn","air","AIR / %"},
            {"LIMITER","limiterOn","ceiling","CEILING / dB"}
        };
        for(const auto& desc:descriptors){
            Stage stage;
            stage.title=desc.title;stage.caption=desc.caption;stage.value=desc.value;
            stage.on=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),"ON",
                    art("button_idle_png"),art("button_pressed_png"));
            stage.knob=std::make_unique<MetalKnob>(MetalKnob::Style::large,art("knob_large_png"));
            addAndMakeVisible(*stage.on);addAndMakeVisible(*stage.knob);
            stage.enableLink=std::make_unique<APVTS::ButtonAttachment>(processor.state,desc.enabled,*stage.on);
            stage.valueLink=std::make_unique<APVTS::SliderAttachment>(processor.state,desc.value,*stage.knob);
            stages.push_back(std::move(stage));
        }
        startTimerHz(18);
    }
    ~FXChainWorkspace() override {stopTimer();}
    void resized() override {
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        for(size_t i=0;i<stages.size();++i){
            const int x=36+int(i)*222;
            stages[i].on->setBounds(juce::roundToInt((x+65)*sx),juce::roundToInt(238*sy),
                                      juce::roundToInt(75*sx),juce::roundToInt(67*sy));
            stages[i].knob->setBounds(juce::roundToInt((x+49)*sx),juce::roundToInt(334*sy),
                                        juce::roundToInt(104*sx),juce::roundToInt(104*sy));
        }
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(5,7,10));
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::scale(float(getWidth())/1160.f,float(getHeight())/650.f));
        juce::Rectangle<float> frame(3,3,1154,644);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(52,40,43),0.f,0.f,
                            juce::Colour::fromRGB(8,9,13),1150.f,646.f,false));
        g.fillRoundedRectangle(frame,13.f);
        g.setColour(juce::Colour::fromRGB(10,12,16));g.fillRoundedRectangle(frame.reduced(5),10.f);
        g.setColour(red.withAlpha(.64f));g.drawRoundedRectangle(frame.reduced(4),10.f,1.2f);
        drawNativeText(g,"FX CHAIN   /   OCR AUDIO PATCH BAY",{38,27,1060,42},29.f,ivory,juce::Justification::centredLeft,true);
        drawNativeText(g,"LIVE INSERT MODULES   //   EXISTING ROUTING AND AUTOMATION PRESERVED",{40,77,1070,22},13.f,muted);
        for(size_t i=0;i<stages.size();++i){
            const float x=36.f+222.f*float(i);
            juce::Rectangle<float> r(x,150.f,202.f,362.f);
            g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(41,42,47),x,150.f,
                               juce::Colour::fromRGB(13,14,19),x+202.f,512.f,false));
            g.fillRoundedRectangle(r,9.f);
            g.setColour(juce::Colour::fromRGB(104,106,111));g.drawRoundedRectangle(r,9.f,1.3f);
            g.setColour(red.withAlpha(.52f));g.fillRoundedRectangle(x+2,154,4,351,2.f);
            drawNativeText(g,juce::String(int(i)+1)+" / "+stages[i].title,{x+10,165,181,33},19.f,ivory,juce::Justification::centred,true);
            drawNativeText(g,"ACTIVE",{x+51,218,100,17},11.f,muted,juce::Justification::centred);
            drawNativeText(g,stages[i].caption,{x+14,450,174,22},12.f,muted,juce::Justification::centred);
            const auto* a=processor.state.getRawParameterValue(stages[i].value);
            const float value=a?a->load(std::memory_order_relaxed):0.f;
            drawNativeText(g,juce::String(value,1),{x+24,476,152,27},18.f,hot,juce::Justification::centred,true);
            if(i<4){
                g.setColour(red.withAlpha(.75f));g.drawLine(x+204,322,x+221,322,1.8f);
                juce::Path arrow;arrow.addTriangle(x+217,317,x+223,322,x+217,327);
                g.fillPath(arrow);
            }
        }
        screen(g,{37,546,1083,61});
        drawNativeText(g,"Processing order follows the existing DSP signal path. Drag-to-reorder and per-slot routing are reserved for Phase 09.",
            {58,553,1022,28},15.f,ivory,juce::Justification::centred);
        drawNativeText(g,"Switches and knobs above are real APVTS controls; disabled effects remain bypassed.",
            {55,580,1027,20},12.f,muted,juce::Justification::centred);
    }
private:
    void timerCallback() override {if(isShowing())repaint();}
    struct Stage {
        juce::String title,caption,value;
        std::unique_ptr<MetalToggle> on;
        std::unique_ptr<MetalKnob> knob;
        std::unique_ptr<APVTS::ButtonAttachment> enableLink;
        std::unique_ptr<APVTS::SliderAttachment> valueLink;
    };
    RuptureProcessor& processor;
    std::vector<Stage> stages;
};


// SIZZLE LAB is a separate, fully interactive workspace. Existing SIZZLE
// controls are shared through their original APVTS IDs; there are no hotspots.
class GritLabWorkspace final : public juce::Component, private juce::Timer {
public:
    explicit GritLabWorkspace(RuptureProcessor& p):processor(p){
        setOpaque(true);
        const std::array<std::pair<const char*,const char*>,6> controls{{
            {"sizzle","AMOUNT"},{"grit","DRIVE"},{"air","AIR"},
            {"gritTexture","TEXTURE"},{"gritRattle","RATTLE"},{"gritSubProtect","SUB CUT / Hz"}
        }};
        for(const auto& c:controls){
            Dial dial;
            dial.label=c.second;
            dial.param=c.first;
            dial.knob=std::make_unique<MetalKnob>(MetalKnob::Style::large,art("knob_large_png"));
            dial.knob->setTooltip(dial.label+" — host automatable");
            addAndMakeVisible(*dial.knob);
            dial.attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                              processor.state,c.first,*dial.knob);
            dials.push_back(std::move(dial));
        }
        makeCombo(mode,{"GRIT","CRUSH","EXCITER"},"sizzleMode");
        makeCombo(style,{"CLEAN GRIT","TRUNK GRIT"},"gritStyle");
        makeSwitch(enable,"sizzleOn","ENABLE");
        makeSwitch(levelMatch,"gritLevelMatch","LEVEL MATCH");
        makeSwitch(referenceMode,"gritReference","808 GRIT");
        makeSwitch(parallelMode,"sizzleParallel","PARALLEL");
        startTimerHz(18);
    }
    ~GritLabWorkspace() override{stopTimer();}
    void resized() override{
        const float sx=float(getWidth())/1160.f,sy=float(getHeight())/650.f;
        auto bounds=[=](int x,int y,int w,int h){
            return juce::Rectangle<int>(juce::roundToInt(x*sx),juce::roundToInt(y*sy),
                                        juce::roundToInt(w*sx),juce::roundToInt(h*sy));
        };
        enable.view->setBounds(bounds(43,101,112,69));
        levelMatch.view->setBounds(bounds(162,101,132,69));
        referenceMode.view->setBounds(bounds(301,101,114,69));
        parallelMode.view->setBounds(bounds(422,101,128,69));
        mode.view->setBounds(bounds(575,115,213,38));
        style.view->setBounds(bounds(861,115,251,38));
        for(size_t i=0;i<dials.size();++i)
            dials[i].knob->setBounds(bounds(46+int(i)*179,414,104,104));
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(4,6,9));
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::scale(float(getWidth())/1160.f,float(getHeight())/650.f));
        juce::Rectangle<float> frame(3,3,1154,644);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(47,41,47),0,0,
                          juce::Colour::fromRGB(8,9,12),1155,646,false));
        g.fillRoundedRectangle(frame,13.f);
        g.setColour(juce::Colour::fromRGB(7,8,11));g.fillRoundedRectangle(frame.reduced(6),10.f);
        g.setColour(red.withAlpha(.71f));g.drawRoundedRectangle(frame.reduced(4),10.f,1.5f);
        drawNativeText(g,"SIZZLE LAB   //   PARALLEL ENGINE",{37,22,1020,43},29.f,ivory,
                       juce::Justification::centredLeft,true);
        drawNativeText(g,"GRIT: ENVELOPE-FOLLOWED NOISE   |   CRUSH: JITTERED BITCRUSH   |   EXCITER: MULTIBAND 2 KHZ+",
                       {40,65,1070,22},13.f,muted);
        drawNativeText(g,"PROCESSOR",{575,91,205,19},11.f,muted);
        drawNativeText(g,"GRIT CHARACTER",{859,91,251,19},11.f,muted);
        screen(g,{42,193,1073,179});
        for(int k=0;k<32;++k){
            const float x=61+float(k)*32.9f;
            const float f=std::clamp(bins[size_t(k)],0.f,1.f);
            const float h=9.f+f*134.f;
            const float y=350.f-h;
            const auto c=juce::Colour::fromRGB(201+int(49*f),35+int(60*f),28+int(10*f));
            g.setColour(c.withAlpha(.24f));g.fillRoundedRectangle(x-2,y-3,14.f,h+5,2.f);
            g.setColour(c.withAlpha(.86f));g.fillRoundedRectangle(x,y,9.f,h,1.5f);
        }
        drawNativeText(g,"REAL OUTPUT SPECTRUM / 32 LOG BANDS",{56,374,620,21},12.f,muted);
        const float wet=processor.sizzleWetPeak.load(std::memory_order_relaxed);
        const float wetDb=20.f*std::log10(std::max(wet,1.e-6f));
        const float led=std::clamp((wetDb+60.f)/60.f,0.f,1.f);
        g.setColour(juce::Colour::fromRGB(34,11,12));g.fillRoundedRectangle(805,378,120,12,3.f);
        g.setColour(red);g.fillRoundedRectangle(805,378,120*led,12,3.f);
        drawNativeText(g,"WET "+juce::String(wetDb,1)+" dB",{932,374,161,20},11.f,hot,juce::Justification::centredRight);
        for(size_t i=0;i<dials.size();++i){
            const float x=48.f+179.f*float(i);
            const auto selectedMode=processor.state.getRawParameterValue("sizzleMode")->load(std::memory_order_relaxed);
            static const char* modeLabels[3][6]={
                {"AMOUNT","DRIVE","AIR","BODY","TRANSIENT","SUB CUT / Hz"},
                {"AMOUNT","RATE","AIR","BITS","CLOCK JITTER","SUB CUT / Hz"},
                {"AMOUNT","DRIVE","TOP BAND","EVEN / ODD","LOW BAND","SUB CUT / Hz"}};
            const int labelMode=std::clamp(int(selectedMode),0,2);
            const juce::String dialLabel=i<6?juce::String(modeLabels[labelMode][i]):dials[i].label;
            drawNativeText(g,dialLabel,{x-13,400,139,20},13.f,ivory,
                           juce::Justification::centred,true);
            const auto* a=processor.state.getRawParameterValue(dials[i].param);
            const float val=a?a->load(std::memory_order_relaxed):0.f;
            drawNativeText(g,juce::String(val,(i==5)?0:1)+(i==5?" Hz":" %"),
                           {x-10,524,141,29},16.f,hot,juce::Justification::centred,true);
        }
        screen(g,{42,570,1073,44});
        const auto* m=processor.state.getRawParameterValue("sizzleMode");
        const auto* st=processor.state.getRawParameterValue("gritStyle");
        const int selected=m?int(m->load(std::memory_order_relaxed)):0;
        const int character=st?int(st->load(std::memory_order_relaxed)):0;
        const auto* ref=processor.state.getRawParameterValue("gritReference");
        const bool refActive=ref&&ref->load(std::memory_order_relaxed)>.5f;
        const bool parallelActive=processor.state.getRawParameterValue("sizzleParallel")->load()>.5f;
        const bool enabled=processor.state.getRawParameterValue("sizzleOn")->load()>.5f;
        const bool bypass=processor.state.getRawParameterValue("bypass")->load()>.5f;
        const float mix=processor.state.getRawParameterValue("mix")->load();
        const float amount=processor.state.getRawParameterValue("sizzle")->load();
        juce::String message;
        if(bypass) message="MASTER BYPASS IS ON — SIZZLE IS NOT AUDIBLE";
        else if(!enabled) message="SIZZLE IS OFF — ENABLE THE MODULE";
        else if(mix<.01f || amount<.01f) message="NO WET SIGNAL — TURN UP AMOUNT AND MASTER MIX";
        else if(selected==0 && refActive) message="808 GRIT: PITCHED LOW HARMONICS / OPTIONAL CREATIVE MODE";
        else if(!parallelActive) message="LEGACY SIZZLE ALGORITHM — ENABLE PARALLEL FOR NEW ENGINE";
        else if(selected==1) message="CRUSH: JITTERED SAMPLE-RATE + BIT REDUCTION / SUB-SAFE RETURN";
        else if(selected==2) message="EXCITER: 3-BAND HARMONIC EXCITER ABOVE 2 KHZ";
        else message=character==0?"GRIT: PROGRAM-DEPENDENT FILTERED NOISE / NO DISTORTION":"TRUNK GRIT: NOISE LOCKED TO THE WAVEFORM / SUB RETAINED";
        drawNativeText(g,message,{58,577,1039,28},15.f,ivory,juce::Justification::centred);
    }
private:
    using APVTS=juce::AudioProcessorValueTreeState;
    struct Dial {
        juce::String label,param;
        std::unique_ptr<MetalKnob> knob;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };
    struct ModeControl{
        std::unique_ptr<MetalCombo> view;
        std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    };
    struct SwitchControl{
        std::unique_ptr<MetalToggle> view;
        std::unique_ptr<APVTS::ButtonAttachment> attachment;
    };
    void makeCombo(ModeControl& c,juce::StringArray choices,const char* id){
        c.view=std::make_unique<MetalCombo>();
        c.view->setColour(juce::ComboBox::textColourId,ivory);
        c.view->setColour(juce::ComboBox::backgroundColourId,juce::Colours::black);
        for(int i=0;i<choices.size();++i)c.view->addItem(choices[i],i+1);
        addAndMakeVisible(*c.view);
        c.attachment=std::make_unique<APVTS::ComboBoxAttachment>(processor.state,id,*c.view);
    }
    void makeSwitch(SwitchControl& t,const char* id,juce::String title){
        t.view=std::make_unique<MetalToggle>(art("led_on_png"),art("led_off_png"),title,
                       art("button_idle_png"),art("button_pressed_png"));
        addAndMakeVisible(*t.view);
        t.attachment=std::make_unique<APVTS::ButtonAttachment>(processor.state,id,*t.view);
    }
    void timerCallback() override{
        if(!isShowing())return;
        const uint32_t write=processor.spectrumWrite.load(std::memory_order_acquire);
        std::array<float,2048> capture{};
        for(size_t i=0;i<1024;++i){
            const auto sample=processor.spectrumCapture[(write+uint32_t(i))%RuptureProcessor::spectrumSize]
                                          .load(std::memory_order_relaxed);
            capture[i]=sample*(.5f-.5f*std::cos(6.2831853f*float(i)/1023.f));
        }
        fft.performFrequencyOnlyForwardTransform(capture.data());
        const float sr=float(processor.getSampleRate()>0?processor.getSampleRate():48000.0);
        for(size_t i=0;i<bins.size();++i){
            const float hz=60.f*std::pow(10000.f/60.f,float(i)/31.f);
            const int idx=juce::jlimit(0,511,int(hz*1024.f/sr));
            const float v=std::max(capture[size_t(idx)]/180.f,1.e-8f);
            const float normalized=juce::jlimit(0.f,1.f,(20.f*std::log10(v)+72.f)/72.f);
            bins[i]=std::max(normalized,bins[i]*.79f);
        }
        repaint();
    }
    RuptureProcessor& processor;
    std::vector<Dial> dials;
    ModeControl mode,style;
    SwitchControl enable,levelMatch,referenceMode,parallelMode;
    juce::dsp::FFT fft{10};
    std::array<float,32> bins{};
};

class MonitorWorkspace final : public juce::Component,private juce::Timer {
public:
    explicit MonitorWorkspace(RuptureProcessor& p):processor(p) {
        setOpaque(true);startTimerHz(18);
    }
    ~MonitorWorkspace() override {stopTimer();}
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour::fromRGB(5,6,10));
        juce::Graphics::ScopedSaveState save(g);
        g.addTransform(juce::AffineTransform::scale(float(getWidth())/1160.f,float(getHeight())/650.f));
        juce::Rectangle<float> frame(3,3,1154,644);
        g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(49,40,44),4,4,
                        juce::Colour::fromRGB(7,10,14),1151,640,false));
        g.fillRoundedRectangle(frame,12.f);
        g.setColour(juce::Colour::fromRGB(10,12,17));g.fillRoundedRectangle(frame.reduced(5),9.f);
        g.setColour(red.withAlpha(.7f));g.drawRoundedRectangle(frame.reduced(3),11.f,1.5f);
        drawNativeText(g,"MASTER PROOF   /   OUTPUT MONITOR",{38,22,1070,39},29.f,ivory,juce::Justification::centredLeft,true);
        drawNativeText(g,"ACTUAL DSP TELEMETRY   //   PEAKS   //   RMS   //   CREST FACTOR   //   CORRELATION",{41,68,1060,21},12.f,muted);
        screen(g,{46,120,1065,279});
        const float baseY=383.f;
        juce::Path spectrum;
        for(size_t i=0;i<bins.size();++i){
            const float x=54.f+(float(i)/float(bins.size()-1))*1048.f;
            const float y=baseY-juce::jlimit(0.f,1.f,bins[i])*244.f;
            if(i==0)spectrum.startNewSubPath(x,y);else spectrum.lineTo(x,y);
        }
        glowLine(g,spectrum);
        drawNativeText(g,"OUTPUT SPECTRUM  /  2048-POINT FFT",{59,124,490,24},13.f,hot,juce::Justification::centredLeft,true);
        for(int i=0;i<6;++i){
            const char* ticks[]={"40 Hz","100 Hz","300 Hz","1 kHz","5 kHz","15 kHz"};
            drawNativeText(g,ticks[i],{66.f+float(i)*200.f,369,93,15},10.f,muted);
        }
        struct Metric {const char* title;float value;const char* suffix;};
        const auto peakToDb=[](float v){return 20.f*std::log10(std::max(1.e-7f,v));};
        const Metric metrics[]={
            {"INPUT PEAK",peakToDb(processor.inputPeak.load(std::memory_order_relaxed))," dBFS"},
            {"OUTPUT PEAK",peakToDb(processor.outputPeak.load(std::memory_order_relaxed))," dBFS"},
            {"INPUT RMS",peakToDb(processor.inputRms.load(std::memory_order_relaxed))," dBFS"},
            {"OUTPUT RMS",peakToDb(processor.outputRms.load(std::memory_order_relaxed))," dBFS"},
            {"CREST FACTOR",processor.outputCrestDb.load(std::memory_order_relaxed)," dB"},
            {"STEREO CORR",processor.stereoCorrelation.load(std::memory_order_relaxed),""},
        };
        for(size_t i=0;i<6;++i){
            const float x=44.f+float(i%3)*365.f;
            const float y=421.f+float(i/3)*91.f;
            screen(g,{x,y,338.f,78.f});
            drawNativeText(g,metrics[i].title,{x+16,y+6,305,19},12.f,muted,juce::Justification::centredLeft,true);
            drawNativeText(g,juce::String(metrics[i].value,i==5?3:1)+metrics[i].suffix,{x+16,y+25,305,42},24.f,i==1?hot:ivory,
                           juce::Justification::centredLeft,true);
        }
        drawNativeText(g,"Sample-peak and block-RMS measurements, not calibrated LUFS or certified intersample true peak.",
                       {42,608,1070,27},12.f,muted,juce::Justification::centred);
    }
private:
    void timerCallback() override {
        if(!isShowing())return;
        const auto write=processor.spectrumWrite.load(std::memory_order_relaxed);
        for(size_t i=0;i<2048;++i){
            const float phase=float(i)/2047.f;
            const float window=.5f-.5f*std::cos(2.f*PI*phase);
            fftBuffer[i]=processor.spectrumCapture[(write+uint32_t(i))%RuptureProcessor::spectrumSize]
                           .load(std::memory_order_relaxed)*window;
        }
        std::fill(fftBuffer.begin()+2048,fftBuffer.end(),0.f);
        fft.performFrequencyOnlyForwardTransform(fftBuffer.data());
        const float sr=float(processor.getSampleRate()>0?processor.getSampleRate():48000.);
        for(size_t i=0;i<bins.size();++i){
            const float t=float(i)/float(bins.size()-1);
            const float hz=30.f*std::pow(20000.f/30.f,t);
            const int bin=juce::jlimit(0,1023,int(std::round(hz*2048.f/sr)));
            const float mag=std::max(fftBuffer[size_t(bin)]/520.f,1.e-9f);
            const float normalized=juce::jlimit(0.f,1.f,(20.f*std::log10(mag)+70.f)/70.f);
            bins[i]=std::max(normalized,bins[i]*.83f);
        }
        repaint();
    }
    RuptureProcessor& processor;
    juce::dsp::FFT fft{11};
    std::array<float,4096> fftBuffer{};
    std::array<float,192> bins{};
};

RuptureEditor::RuptureEditor(RuptureProcessor& p):AudioProcessorEditor(&p),processor(p){
    addPanel("header",{0,0,1672,72});
    addPanel("punch",{18,78,568,130});addPanel("body",{18,214,568,130});addPanel("boost",{18,350,568,130});
    addPanel("reactorbay",{600,74,462,408});
    addPanel("heat",{1070,78,584,130});addPanel("sizzle",{1070,214,584,130});addPanel("clip",{1070,350,584,130});
    addPanel("width",{18,490,550,119});addPanel("spectrum",{578,490,546,119});addPanel("filter",{1133,490,521,119});
    addPanel("eq",{18,616,678,168});addPanel("multiband",{706,616,419,168});addPanel("dynamics",{1135,616,519,168});
    addPanel("footer",{18,789,1636,142});
    reactor=art("reactor_hero_png");
    setOpaque(true);
    setResizable(true,true);
    setResizeLimits(1050,631,2000,1203);
    if(auto* c=getConstrainer())c->setFixedAspectRatio(double(W/H));
    setSize(1500,902);
    using K=MetalKnob::Style;
    // Large and small controls are independently rendered and independently automatable.
    addKnob("lowPunch","Punch",316,138,90,K::large);
    addKnob("punchAttack","Attack",433,152,55,K::small);
    addKnob("punchRelease","Release",520,152,55,K::small);
    addKnob("body","Body",316,273,90,K::large);
    addKnob("bodyHold","Hold",433,287,55,K::small);
    addKnob("bodyDecay","Decay",520,287,55,K::small);
    addKnob("boost","Boost",316,408,90,K::large);
    addKnob("boostFreq","Frequency",433,422,55,K::small);
    addKnob("boostQ","Q",520,422,55,K::small);
    addKnob("heat","Heat",1317,138,90,K::large);
    addKnob("sizzle","Sizzle",1317,273,90,K::large);
    addKnob("air","Air",1416,282,52,K::small);
    addKnob("grit","Sizzle Drive",1495,282,52,K::small);
    addKnob("clipDrive","Clip Drive",1317,408,90,K::large);
    addKnob("width","Spread",242,548,67,K::medium);
    addKnob("tilt","Tilt",1296,563,46,K::small);
    addKnob("hpf","HPF",1370,545,62,K::medium);
    addKnob("lpf","LPF",1464,545,62,K::medium);
    addKnob("dynThreshold","Threshold",1203,706,60,K::medium);
    addKnob("dynRatio","Ratio",1298,706,60,K::medium);
    addKnob("dynAttack","Attack",1391,706,60,K::medium);
    addKnob("dynRelease","Release",1486,706,60,K::medium);
    addKnob("mix","Dry / wet",898,851,96,K::large);
    addKnob("input","Input gain",758,849,55,K::small);
    addKnob("output","Output gain",1052,849,55,K::small);
    // EQ nodes are two-axis draggable frequency/gain controls, not fixed decoration.
    eqGraph=std::make_unique<InteractiveEqGraph>(processor.state);
    addAndMakeVisible(*eqGraph);
    for(int k=0;k<4;++k){
        const auto id=(juce::String("eq")+juce::String(k+1));
        const auto freq=(juce::String("eqFreq")+juce::String(k+1));
        addKnob(freq.toRawUTF8(),freq.toRawUTF8(),530,661+k*27,52,K::numeric);
    }
    addKnob("mbLow","Low band",784,720,52,K::small);
    addKnob("mbMid","Mid band",896,720,52,K::small);
    addKnob("mbHigh","High band",1010,720,52,K::small);
    // All stage switches are real parameter attachments; FX chain mirrors their state.
    for(const auto& sw:std::array<std::pair<const char*,juce::Rectangle<int>>,12>{{
        {"punchOn",{43,93,31,31}},{"bodyOn",{43,228,31,31}},{"boostOn",{43,364,31,31}},
        {"heatOn",{1092,93,31,31}},{"sizzleOn",{1092,228,31,31}},{"clipOn",{1092,364,31,31}},
        {"widthOn",{42,505,31,31}},{"filterOn",{1154,505,31,31}},
        {"eqOn",{42,627,31,31}},{"mbOn",{728,627,31,31}},{"dynamicsOn",{1157,627,31,31}},
        {"subLock",{1115,831,29,29}}
    }})addToggle(sw.first,sw.second);
    addToggle("heatOn",{200,817,70,73},"SAT");addToggle("dynamicsOn",{289,817,70,73},"COMP");
    addToggle("eqOn",{378,817,70,73},"EQ");addToggle("exciterOn",{467,817,70,73},"EXCITER");
    addToggle("limiterOn",{556,817,70,73},"LIMIT");
    // Bypass is controlled by the header's full-size button; no redundant LED hotspot.
    addCombo("heatMode",{"CLEAN","WARM","GRIT","FOLD"},{1390,139,139,32});
    addCombo("sizzleMode",{"GRIT","CRUSH","EXCITER"},{1136,294,132,31});
    addCombo("boostMode",{"KICK 1","KICK 2","SNARE","RESONATOR"},{82,397,138,27});
    addCombo("clipMode",{"HARD","SOFT"},{1390,403,139,32});
    initPresets();
    addButton("<",{692,12,52,41},[this]{currentPreset=currentPreset<=1?int(factoryPresets.size()):currentPreset-1;presetList->setSelectedId(currentPreset,juce::sendNotificationSync);});
    addButton(">",{1014,12,52,41},[this]{currentPreset=currentPreset>=int(factoryPresets.size())?1:currentPreset+1;presetList->setSelectedId(currentPreset,juce::sendNotificationSync);});
    addButton("SAVE",{1081,12,66,41},[this]{savePatch();});
    addButton("WAV",{1150,12,66,41},[this]{openAuditionFile();});
    addButton("MENU",{1219,12,64,41},[this]{showMenu();});
    addButton("DEMO",{1288,12,90,41},[this]{
        processor.setAuditionEnabled(!processor.isAuditionEnabled());
        setMessage(processor.isAuditionEnabled()?"AUDITION ON: internal drums / selected WAV":"AUDITION OFF: live DAW audio");
    });
    addButton("BYPASS",{1391,12,92,41},[this]{putParameter("bypass",getParameter("bypass")>.5f?0.f:1.f);});
    addButton("ALL",{1108,881,72,35},[this]{putParameter("bandSolo",0.f);});
    addButton("LOW",{1194,881,82,35},[this]{putParameter("bandSolo",1.f);});
    addButton("MID",{1284,881,82,35},[this]{putParameter("bandSolo",2.f);});
    addButton("HIGH",{1374,881,82,35},[this]{putParameter("bandSolo",3.f);});
    addButton("EXTRA",{1510,879,111,39},[this]{showMenu();});
    addButton("MB EDIT",{1018,624,100,34},[this]{showMultibandEditor();});
    // HIT IQ is accessible from the persistent navigation strip.
    // SUB FORGE is a full tab; do not place a duplicate button beyond the header width.
    addButton("IMPACT",{1538,363,116,35},[this]{showImpactGuardEditor();});
    addButton("RESONANCE",{961,565,154,35},[this]{showResonanceEditor();});
    mbOverlay=std::make_unique<MultibandOverlay>(processor,[this]{
        selectWorkspace(Workspace::main);
    });
    addAndMakeVisible(*mbOverlay);
    mbOverlay->setVisible(false);
    hitOverlay=std::make_unique<HitIQOverlay>(processor,[this]{selectWorkspace(Workspace::main);},
        [this]{showAdaptiveEditor();});
    addAndMakeVisible(*hitOverlay);
    hitOverlay->setVisible(false);
    adaptiveOverlay=std::make_unique<HitIQAdaptiveOverlay>(processor,[this]{
        showHitIQEditor();
    });
    addAndMakeVisible(*adaptiveOverlay);
    adaptiveOverlay->setVisible(false);
    subForgeOverlay=std::make_unique<SubForgeOverlay>(processor,[this]{
        selectWorkspace(Workspace::main);
    });
    addAndMakeVisible(*subForgeOverlay);
    subForgeOverlay->setVisible(false);
    impactOverlay=std::make_unique<ImpactGuardOverlay>(processor,[this]{
        selectWorkspace(Workspace::main);
    });
    addAndMakeVisible(*impactOverlay);
    impactOverlay->setVisible(false);
    resonanceOverlay=std::make_unique<ResonanceOverlay>(processor,[this]{
        selectWorkspace(Workspace::main);
    });
    addAndMakeVisible(*resonanceOverlay);
    resonanceOverlay->setVisible(false);
    fxChainWorkspace=std::make_unique<FXChainWorkspace>(processor);
    addAndMakeVisible(*fxChainWorkspace);fxChainWorkspace->setVisible(false);
    monitorWorkspace=std::make_unique<MonitorWorkspace>(processor);
    addAndMakeVisible(*monitorWorkspace);monitorWorkspace->setVisible(false);
    gritLabWorkspace=std::make_unique<GritLabWorkspace>(processor);
    addAndMakeVisible(*gritLabWorkspace);gritLabWorkspace->setVisible(false);
    constexpr const char* labels[]={"MAIN","HIT IQ","ADAPTIVE","SUB FORGE","IMPACT GUARD",
                                    "RESONANCE","MULTIBAND","FX CHAIN","MONITOR","SIZZLE LAB"};
    for(size_t i=0;i<workspaceTabs.size();++i){
        workspaceTabs[i]=std::make_unique<MetalButton>(labels[i],art("button_idle_png"),art("button_pressed_png"));
        workspaceTabs[i]->setTooltip(juce::String("Open ")+labels[i]+" workspace");
        workspaceTabs[i]->onClick=[this,i]{selectWorkspace(static_cast<Workspace>(i));};
        addAndMakeVisible(*workspaceTabs[i]);
    }
    // CRITICAL: the editor was sized before the children were created.
    // Force their actual bounds now; otherwise buttons/knobs have zero-size hit regions.
    resized();
    selectWorkspace(Workspace::main);
    startTimerHz(30);
}
RuptureEditor::~RuptureEditor(){stopTimer();}
void RuptureEditor::selectWorkspace(Workspace page){
    activeWorkspace=page;
    const bool main=page==Workspace::main;
    // MAIN contains the original DAW-automatable controls. All workspace
    // overlays reuse the original attachments; no invisible hotspots.
    for(auto& item:knobs)item.view->setVisible(main);
    for(auto& item:toggles)item.view->setVisible(main);
    for(auto& item:combos)item.view->setVisible(main);
    for(auto& item:actions)item.view->setVisible(main||item.bounds.getY()<72);
    if(eqGraph)eqGraph->setVisible(main);
    if(mbOverlay)mbOverlay->setVisible(page==Workspace::multiband);
    if(hitOverlay)hitOverlay->setVisible(page==Workspace::hitIQ);
    if(adaptiveOverlay)adaptiveOverlay->setVisible(page==Workspace::adaptive);
    if(subForgeOverlay)subForgeOverlay->setVisible(page==Workspace::subForge);
    if(impactOverlay)impactOverlay->setVisible(page==Workspace::impact);
    if(resonanceOverlay)resonanceOverlay->setVisible(page==Workspace::resonance);
    if(fxChainWorkspace)fxChainWorkspace->setVisible(page==Workspace::fxChain);
    if(monitorWorkspace)monitorWorkspace->setVisible(page==Workspace::monitor);
    if(gritLabWorkspace)gritLabWorkspace->setVisible(page==Workspace::gritLab);
    for(size_t i=0;i<workspaceTabs.size();++i){
        if(workspaceTabs[i]){
            workspaceTabs[i]->setToggleState(int(i)==static_cast<int>(page),juce::dontSendNotification);
            workspaceTabs[i]->toFront(false);
        }
    }
    repaint();
}
void RuptureEditor::showResonanceEditor(){selectWorkspace(Workspace::resonance);}
void RuptureEditor::showImpactGuardEditor(){selectWorkspace(Workspace::impact);}
void RuptureEditor::showSubForgeEditor(){selectWorkspace(Workspace::subForge);}
void RuptureEditor::showHitIQEditor(){selectWorkspace(Workspace::hitIQ);}
void RuptureEditor::showAdaptiveEditor(){selectWorkspace(Workspace::adaptive);}
void RuptureEditor::showMultibandEditor(){selectWorkspace(Workspace::multiband);}
void RuptureEditor::initPresets(){
    presetList=std::make_unique<MetalCombo>();
    presetList->setColour(juce::ComboBox::textColourId, ivory);
    presetList->setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    for(int i=0;i<int(factoryPresets.size());++i)presetList->addItem(factoryPresets[size_t(i)].name,i+1);
    // Start on the actual preset used in the reference, not a frozen draw label.
    const auto stateName=processor.state.state.getProperty("presetName",juce::String("CUSTOM PATCH")).toString();
    currentTitle=stateName;
    int match=0;
    for(int i=0;i<int(factoryPresets.size());++i)
        if(stateName==factoryPresets[size_t(i)].name)match=i+1;
    if(match>0){currentPreset=match;presetList->setSelectedId(match,juce::dontSendNotification);}
    else presetList->setText(stateName,juce::dontSendNotification);
    presetList->onChange=[this]{
        const int id=presetList->getSelectedId();
        if(id>0&&id<=int(factoryPresets.size())){
            currentPreset=id;processor.loadFactoryPreset(id-1);
            currentTitle=factoryPresets[size_t(id-1)].name;
            setMessage("PRESET   "+currentTitle);
        }
    };
    addAndMakeVisible(*presetList);
}
void RuptureEditor::setMessage(juce::String m){status=std::move(m);statusChanged=juce::Time::getMillisecondCounter();repaint();}
void RuptureEditor::putParameter(const char* id,float value){
    if(auto* p=processor.state.getParameter(id))p->setValueNotifyingHost(p->convertTo0to1(value));
}
float RuptureEditor::getParameter(const char* id) const{
    if(const auto* a=processor.state.getRawParameterValue(id))return a->load(std::memory_order_relaxed);
    return 0;
}
void RuptureEditor::savePatch(){
    chooser=std::make_unique<juce::FileChooser>("Save ANVIL X preset",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("ANVIL X.anvilpreset"),"*.anvilpreset");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles,
        [safe=juce::Component::SafePointer<RuptureEditor>(this)](const juce::FileChooser& fc){
            if(safe.getComponent()==nullptr)return;
            const auto file=fc.getResult();if(file==juce::File())return;
            juce::MemoryBlock data;safe->processor.getStateInformation(data);
            if(!file.replaceWithData(data.getData(),data.getSize()))safe->setMessage("ERROR: preset not saved");
            else safe->setMessage("SAVED   "+file.getFileName());
        });
}
void RuptureEditor::openPatch(){
    chooser=std::make_unique<juce::FileChooser>("Load ANVIL X preset",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),"*.anvilpreset");
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [safe=juce::Component::SafePointer<RuptureEditor>(this)](const juce::FileChooser& fc){
            if(safe.getComponent()==nullptr)return;
            const auto f=fc.getResult();if(f==juce::File())return;
            if(f.getSize()>1000000LL){safe->setMessage("INVALID PRESET FILE");return;}
            juce::MemoryBlock data;
            if(!f.loadFileAsData(data)){safe->setMessage("PRESET READ FAILED");return;}
            safe->processor.setStateInformation(data.getData(),int(data.getSize()));
            safe->currentTitle=f.getFileNameWithoutExtension();
            safe->presetList->setText(safe->currentTitle,juce::dontSendNotification);
            safe->setMessage("LOADED   "+safe->currentTitle);
        });
}
void RuptureEditor::openAuditionFile(){
    chooser=std::make_unique<juce::FileChooser>("Open a WAV or AIFF to audition",juce::File::getSpecialLocation(juce::File::userMusicDirectory),"*.wav;*.aif;*.aiff");
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
        [safe=juce::Component::SafePointer<RuptureEditor>(this)](const juce::FileChooser& fc){
            if(safe.getComponent()==nullptr)return;
            const auto f=fc.getResult();if(f==juce::File())return;
            if(safe->processor.loadAuditionAudio(f)){
                safe->processor.setAuditionEnabled(true);
                safe->setMessage("AUDITION WAV: "+f.getFileName());
            }else safe->setMessage("WAV LOAD FAILED / MAXIMUM 90 SECONDS");
        });
}
void RuptureEditor::showMenu(){
    juce::PopupMenu menu;
    menu.addSectionHeader("ANVIL X / TOOLS");
    menu.addItem(1,"Open preset...");menu.addItem(2,"Save preset...");
    menu.addItem(3,"Audition WAV / AIFF...");
    menu.addSeparator();menu.addItem(4,"Reset to Clean Punch");
    menu.addItem(5,"Random factory preset");
    menu.addItem(6,"Clear band solo");
    menu.addItem(7,"Stop audition");
    menu.addItem(8,"Open multiband dynamics editor...");
    menu.addItem(9,"Open HIT IQ event radar...");
    menu.addItem(10,"Open HIT IQ adaptive processing...");
    menu.addItem(11,"Open SUB FORGE kick + 808 processor...");
    menu.addItem(12,"Open IMPACT GUARD transient clipper...");
    menu.addItem(13,"Open RESONANCE SURGERY ring controller...");
    menu.addItem(14,"Open FX CHAIN workspace...");
    menu.addItem(15,"Open MONITOR / MASTER PROOF...");
    menu.showMenuAsync(juce::PopupMenu::Options(),[safe=juce::Component::SafePointer<RuptureEditor>(this)](int selected){
        if(safe.getComponent()==nullptr)return;
        switch(selected){
        case 1:safe->openPatch();break;
        case 2:safe->savePatch();break;
        case 3:safe->openAuditionFile();break;
        case 4:safe->currentPreset=2;safe->presetList->setSelectedId(2,juce::sendNotificationSync);break;
        case 5:safe->currentPreset=1+juce::Random::getSystemRandom().nextInt(int(factoryPresets.size()));safe->presetList->setSelectedId(safe->currentPreset,juce::sendNotificationSync);break;
        case 6:safe->putParameter("bandSolo",0);break;
        case 7:safe->processor.setAuditionEnabled(false);safe->setMessage("AUDITION OFF");break;
        case 8:safe->showMultibandEditor();break;
        case 9:safe->showHitIQEditor();break;
        case 10:safe->showAdaptiveEditor();break;
        case 11:safe->showSubForgeEditor();break;
        case 12:safe->showImpactGuardEditor();break;
        case 13:safe->showResonanceEditor();break;
        case 14:safe->selectWorkspace(Workspace::fxChain);break;
        case 15:safe->selectWorkspace(Workspace::monitor);break;
        }
    });
}
void RuptureEditor::paintHeadings(juce::Graphics& g,bool header){
    if(header){
    // Live typography. Nothing here is baked into a bitmap.
    // OCR Audio has independent vector crown branding, not screenshot typography.
    juce::Path crown;
    crown.startNewSubPath(70.f,38.f);crown.lineTo(65.f,14.f);
    crown.lineTo(78.f,23.f);crown.lineTo(84.f,8.f);
    crown.lineTo(91.f,23.f);crown.lineTo(105.f,13.f);
    crown.lineTo(99.f,39.f);
    g.setColour(red.withAlpha(.26f));g.strokePath(crown,juce::PathStrokeType(6.f));
    g.setColour(hot);g.strokePath(crown,juce::PathStrokeType(2.f));
    g.drawLine(70.f,43.f,99.f,43.f,2.f);
    drawNativeText(g,"OCR",{106,7,196,33},37.f,ivory,juce::Justification::centred,true);
    drawNativeText(g,"A U D I O",{114,43,177,20},13.f,muted,juce::Justification::centred);
    g.setColour(red);g.fillRoundedRectangle(349,15,3,39,1.f);
    drawNativeText(g,"ANVIL",{367,4,205,42},42.f,ivory,juce::Justification::centred,true);
    drawNativeText(g,"X",{572,7,46,39},43.f,hot,juce::Justification::centred,true);
    drawNativeText(g,"DRUM ENHANCER   //   TRANSIENT   //   SATURATION   //   DYNAMICS",{372,46,295,18},11.f,muted);
    drawNativeText(g,"8× OVS",{1542,9,111,22},18.f,hot,juce::Justification::centred,true);
    drawNativeText(g,"48 dB / oct oversampling",{1527,35,139,18},10.f,muted,juce::Justification::centred);

    }
    if(header)return;
    struct Title {const char* title;const char* subtitle;float x,y;};
    constexpr Title titles[]={
      {"PUNCH","TRANSIENT SHAPER",82,95},{"BODY","SUSTAIN / WEIGHT",82,231},
      {"BOOST","FOCUS / RESONANCE",82,367},{"HEAT","SATURATION",1132,95},
      {"SIZZLE","HIGH END ENHANCER",1132,231},{"CLIP","PEAK LIMITER",1132,367},
      {"WIDTH","STEREO IMAGE",79,507},{"FILTER","HIGH / LOW PASS",1190,507},
      {"EQ","4-BAND PARAMETRIC",82,632},{"MULTIBAND","3-BAND DYNAMICS",764,632},
      {"DYNAMICS","COMPRESSION / GLUE",1195,632}
    };
    for(const auto& t:titles){
        drawNativeText(g,t.title,{t.x,t.y,239,28},25.f,ivory,juce::Justification::centredLeft,true);
        if(t.y<620.f && juce::String(t.title)!="BOOST" && juce::String(t.title)!="FILTER") drawNativeText(g,t.subtitle,{t.x,t.y+27,260,15},10.5f,muted);
        // Lower panels reserve their entire area below the heading for live graphs.
        // Prior subtitles were physically drawn over EQ/dynamics content.
    }
    drawNativeText(g,"ANVIL X",{724,83,223,40},30.f,hot,juce::Justification::centred,true);
    drawNativeText(g,"CORE ENGINE",{746,442,183,16},12.f,muted,juce::Justification::centred);
    drawNativeText(g,"SPECTRUM / REALTIME FFT",{592,496,270,15},10.f,muted);
    drawNativeText(g,"STEREO",{398,502,128,17},11.f,muted,juce::Justification::centred);
    drawNativeText(g,"FX CHAIN",{76,810,140,26},19.f,ivory,juce::Justification::centredLeft,true);
    drawNativeText(g,"LIVE POST PROCESSING",{75,835,134,16},10.f,muted);
    // These captions are separate from their LED on/off indicators.
    drawNativeText(g,"INPUT",{713,796,100,17},13.f,ivory,juce::Justification::centred,true);
    drawNativeText(g,"MIX",{846,790,106,21},17.f,ivory,juce::Justification::centred,true);
    drawNativeText(g,"OUTPUT",{1007,796,98,17},13.f,ivory,juce::Justification::centred,true);
    drawNativeText(g,"BAND SOLO",{1120,802,320,17},13.f,ivory,juce::Justification::centred);
    drawNativeText(g,"SUB LOCK",{1092,860,107,14},10.f,muted,juce::Justification::centred);
    drawNativeText(g,processor.isAuditionEnabled()?"AUDITION ACTIVE":"AUDIO EFFECT   //   INSERT ON DRUM TRACK",{1170,926,410,13},10.f,
        processor.isAuditionEnabled()?hot:muted,juce::Justification::centredRight);
    // Small labels above the small physical knobs.
    auto sub=[&](const char* t,float x,float y){drawNativeText(g,t,{x-41,y,82,14},12.f,ivory,juce::Justification::centred);};
    sub("ATTACK",433,122);sub("RELEASE",520,122);
    sub("HOLD",433,257);sub("DECAY",520,257);
    sub("FREQ",433,393);sub("Q",520,393);
    sub("AIR",1416,251);sub("DRIVE",1495,251);
    drawNativeText(g,"CHARACTER",{1139,276,129,15},11.f,muted,juce::Justification::centred);
    sub("SPREAD",242,515);
    sub("TILT",1296,524);sub("HPF",1370,519);sub("LPF",1464,519);
    sub("THRESHOLD",1203,664);sub("RATIO",1298,664);sub("ATTACK",1391,664);sub("RELEASE",1486,664);
}
void RuptureEditor::paintReadouts(juce::Graphics& g){
    auto readout=[&](const char* id,float x,float y,float w,int decimals,const char* unit){
        auto r=juce::Rectangle<float>(x,y,w,19.f);
        g.setColour(juce::Colour::fromRGB(4,5,8));g.fillRoundedRectangle(r,2.f);
        g.setColour(red.withAlpha(.36f));g.drawRoundedRectangle(r,2.f,.8f);
        drawNativeText(g,juce::String(getParameter(id),decimals)+unit,r.reduced(3),11.5f,ivory,juce::Justification::centred);
    };
    readout("lowPunch",276,188,83,1," %");readout("punchAttack",400,187,66,1," ms");readout("punchRelease",488,187,67,0," ms");
    readout("body",276,322,83,1," %");readout("bodyHold",400,322,66,0," ms");readout("bodyDecay",488,322,67,0," ms");
    readout("boost",276,458,83,1," %");readout("boostFreq",398,458,67,0," Hz");readout("boostQ",489,458,65,2,"");
    readout("heat",1277,188,80,1," dB");
    readout("sizzle",1277,322,80,1," %");readout("air",1384,320,65,0," %");readout("grit",1460,320,65,0," %");
    readout("clipDrive",1277,458,80,1," dB");
    readout("width",202,587,80,0," %");readout("tilt",1262,587,66,1," dB");readout("hpf",1333,587,76,0," Hz");readout("lpf",1423,587,83,0," Hz");
    readout("dynThreshold",1165,744,75,1," dB");readout("dynRatio",1260,744,75,1,":1");
    readout("dynAttack",1354,744,75,0," ms");readout("dynRelease",1447,744,76,0," ms");
    readout("mix",862,910,73,0," %");readout("input",721,884,75,1," dB");readout("output",1015,884,75,1," dB");
    for(int j=0;j<4;++j){
        const auto id=juce::String("eq")+juce::String(j+1);
        drawNativeText(g,juce::String(j+1),{466.f,651.f+j*27.f,22,18},10.f,hot,juce::Justification::centred,true);
        readout(id.toRawUTF8(),578,651+j*27.f,72,1," dB");
    }
    for(int j=0;j<3;++j){
        const char* id=j==0?"mbLow":j==1?"mbMid":"mbHigh";
        drawNativeText(g,j==0?"LOW":j==1?"MID":"HIGH",{735.f+114*j,761,101,16},11.5f,muted,juce::Justification::centred);
        readout(id,756.f+113*j,742,60,1," dB");
    }
    if(!status.isEmpty()&&(juce::Time::getMillisecondCounter()-statusChanged)<3200U){
        g.setColour(black.withAlpha(.95f));g.fillRoundedRectangle(615,452,445,25,4.f);
        drawNativeText(g,status,{623,454,427,21},13.f,hot,juce::Justification::centred,true);
    }
}
void RuptureEditor::paintReactor(juce::Graphics& g){
    // Machined X-speaker assemblies: a shaped perforated plate and a
    // separate red-emissive cavity BEHIND it. The foreground diagonal braces
    // are rendered after the reactor's optical pass in paintOverChildren.
    static const auto grilleL=art("mesh_left_png");
    static const auto grilleR=art("mesh_right_png");
    static const auto glowL=art("speaker_underglow_left_png");
    static const auto glowR=art("speaker_underglow_right_png");
    const float energy=juce::jlimit(0.f,1.f,reactorLevel);
    const float brightness=.42f+.58f*energy;
    auto grille=[&](const juce::Image& metal,const juce::Image& illumination,juce::Rectangle<float> r){
        if(illumination.isValid()){
            juce::Graphics::ScopedSaveState light(g);
            g.setOpacity(brightness);
            g.drawImage(illumination,r,juce::RectanglePlacement::stretchToFit);
        }
        if(metal.isValid())g.drawImage(metal,r,juce::RectanglePlacement::stretchToFit);
    };
    grille(grilleL,glowL,{607.f,126.f,152.f,332.f});
    grille(grilleR,glowR,{899.f,126.f,152.f,332.f});
    // The glowing vacuum tube is a separate optical/mechanical asset. Its
    // brightness follows the actual HEAT enable and gain parameters.
    {
        static const auto tube=art("tube_lamp_png");
        if(tube.isValid()){
            const float powered=getParameter("heatOn")>.5f?1.f:0.f;
            const float intensity=powered*(.35f+.65f*juce::jlimit(0.f,1.f,getParameter("heat")/24.f));
            juce::Graphics::ScopedSaveState lit(g);
            g.setOpacity(.25f+intensity*.75f);
            g.drawImage(tube,juce::Rectangle<float>(1539,88,112,116),juce::RectanglePlacement::stretchToFit);
            if(intensity>.01f){
                g.setColour(hot.withAlpha(intensity*.11f));
                g.fillEllipse(1570,125,50,61);
            }
        }
    }
    const auto r=juce::Rectangle<float>(632,100,394,385);
    if(reactor.isValid())g.drawImage(reactor,r,juce::RectanglePlacement::stretchToFit);
    g.setColour(juce::Colours::white.withAlpha(.09f));
    juce::Path domeHighlight;
    domeHighlight.addCentredArc(833.f,276.f,139.f,125.f,0.f,PI*1.10f,PI*1.75f,true);
    g.strokePath(domeHighlight,juce::PathStrokeType(3.5f));
    const float level=juce::jlimit(.24f,1.f,.24f+peakOut*.76f);
    // A premium piece of hardware has visible idle illumination; signal
    // amplitude increases its intensity but silence does not black it out.
    if(level>.001f){
        g.setColour(red.withAlpha(level*.13f));
        g.fillEllipse(734,206,200,192);
        g.setColour(hot.withAlpha(level*.42f));
        g.drawEllipse(705,176,264,254,2.f);
        // Independent luminous trident tracer (never covered by the grille).
        juce::Path tracer;
        tracer.startNewSubPath(775.f,232.f);
        tracer.lineTo(810.f,258.f);tracer.lineTo(833.f,221.f);
        tracer.lineTo(856.f,258.f);tracer.lineTo(892.f,232.f);
        tracer.lineTo(833.f,389.f);tracer.closeSubPath();
        g.setColour(red.withAlpha(.06f+.23f*level));
        g.strokePath(tracer,juce::PathStrokeType(7.f));
        g.setColour(hot.withAlpha(.18f+.49f*level));
        g.strokePath(tracer,juce::PathStrokeType(1.45f));
    }
}
// A foreground optical pass. The hero bitmap was previously painted only in
// Component::paint(), so children and a low-contrast glass layer could visually
// bury the illuminated core. This pass runs AFTER child components and clips
// the emissive art to the reactor's inner glass, never over its metal clamps.
void RuptureEditor::paintReactorEmission(juce::Graphics& g){
    static const auto front=art("reactor_foreground_png");
    static const auto bloom=art("reactor_bloom_png");
    constexpr float cx=829.f,cy=292.5f;
    const juce::Rectangle<float> artwork{632.f,100.f,394.f,385.f};
    const float level=juce::jlimit(0.f,1.f,reactorLevel);
    if(bloom.isValid()){
        juce::Graphics::ScopedSaveState glow(g);
        g.setOpacity(.22f+level*.70f);
        g.drawImage(bloom,artwork,juce::RectanglePlacement::stretchToFit);
    }
    if(front.isValid()){
        juce::Graphics::ScopedSaveState lit(g);
        g.setOpacity(.78f+level*.22f); // vivid at idle; energetic at high levels
        g.drawImage(front,artwork,juce::RectanglePlacement::stretchToFit);
    }
    // A live RADIAL SPECTROGRAM. Each spoke represents a logarithmic output
    // FFT band; concentric rows show previous frames (the inner row is newest).
    // Frequency bins and their temporal trails are computed from actual audio.
    constexpr float twoPi=2.f*PI;
    for(size_t age=reactorTrailFrames;age-- > 0;){
        const auto historyIndex=(reactorTrailHead+reactorTrailFrames-1-age)%reactorTrailFrames;
        const auto& spectrum=reactorTrail[historyIndex];
        for(size_t i=0;i<reactorBins;++i){
            const float value=spectrum[i];
            if(value<.045f)continue;
            const float angle=-PI*.5f+twoPi*(float(i)/float(reactorBins));
            const float ux=std::cos(angle),uy=std::sin(angle);
            const float r=140.f+float(age)*2.5f;
            const float len=1.9f+value*(age==0?7.5f:3.f);
            const float strength=(.10f+level*.90f)*value*(1.f-float(age)/float(reactorTrailFrames)*.78f);
            const auto tone=juce::Colour::fromRGB(255,70+juce::uint8(68.f*value),28);
            g.setColour(tone.withAlpha(juce::jlimit(0.f,.88f,strength)));
            g.drawLine(cx+ux*r,cy+uy*r,cx+ux*(r+len),cy+uy*(r+len),1.2f+(age==0?value*1.5f:0.f));
        }
    }
    // Fast onset / slower release: a real kick or snare flashes the core's
    // circular lens, rather than simply turning on a static animated GIF.
    if(level>.01f){
        const auto pulse=juce::Colour::fromRGB(255,48,25);
        g.setColour(pulse.withAlpha(.08f+.31f*level));
        g.drawEllipse(cx-137.f,cy-134.f,274.f,268.f,1.4f+2.1f*level);
        g.setColour(juce::Colour::fromRGB(255,174,104).withAlpha(.11f+.41f*level));
        g.drawEllipse(cx-124.f,cy-121.f,248.f,242.f,.65f+1.3f*level);
    }
}
void RuptureEditor::paintOverChildren(juce::Graphics& g){
    if(activeWorkspace!=Workspace::main)return;
    juce::Graphics::ScopedSaveState saved(g);
    g.addTransform(juce::AffineTransform::scale(getWidth()/W,getHeight()/H));
    g.addTransform(juce::AffineTransform::translation(0.f,MAIN_SHIFT));
    paintReactorEmission(g);
    // Foreground optical/mechanical layer: diagonal steel braces are drawn
    // OVER the outer reactor ring, leaving the glowing lens unobscured.
    static const auto braceL=art("speaker_brace_left_png");
    static const auto braceR=art("speaker_brace_right_png");
    if(braceL.isValid())g.drawImage(braceL,juce::Rectangle<float>{607.f,126.f,152.f,332.f},juce::RectanglePlacement::stretchToFit);
    if(braceR.isValid())g.drawImage(braceR,juce::Rectangle<float>{899.f,126.f,152.f,332.f},juce::RectanglePlacement::stretchToFit);
}
void RuptureEditor::paintDisplays(juce::Graphics& g){
    curve(g,{73,148,163,45},[&](float t){
        const float a=.035f+getParameter("punchAttack")/260.f;
        const float decay=.1f+getParameter("punchRelease")/730.f;
        return t<a?t/a:std::exp(-(t-a)/decay);
    });
    curve(g,{73,284,163,45},[&](float t){return (getParameter("body")*.01f)*gaussian(t,.42f,getParameter("bodyDecay")/2500.f+.25f);});
    curve(g,{73,430,163,36},[&](float t){
        const float hz=getParameter("boostFreq");
        return getParameter("boost")*.01f*gaussian(t,std::log(hz/25.f)/std::log(1500.f/25.f),.1f/getParameter("boostQ")+.055f);
    });
    // Actual branch peak instead of the previous decorative response curve.
    screen(g,{1546,262,78,64});
    const float sizzling=processor.sizzleWetPeak.load(std::memory_order_relaxed);
    const float sizzleDb=20.f*std::log10(std::max(sizzling,1.e-6f));
    const float sizzleLevel=std::clamp((sizzleDb+60.f)/60.f,0.f,1.f);
    g.setColour(juce::Colour::fromRGB(40,8,9));g.fillRoundedRectangle(1553,271,62,22,3.f);
    g.setColour(red);g.fillRoundedRectangle(1553,271,62*sizzleLevel,22,3.f);
    drawNativeText(g,"WET",{1547,295,78,13},10.f,muted,juce::Justification::centred);
    drawNativeText(g,juce::String(sizzleDb,0)+" dB",{1547,308,78,15},11.f,hot,juce::Justification::centred);
    curve(g,{1546,406,78,57},[&](float t){
        const auto write=processor.spectrumWrite.load(std::memory_order_acquire);
        const auto idx=(write-RuptureProcessor::spectrumSize+uint32_t(t*(RuptureProcessor::spectrumSize-1)))%RuptureProcessor::spectrumSize;
        return juce::jlimit(-1.f,1.f,processor.spectrumCapture[idx].load(std::memory_order_relaxed));
    });
    curve(g,{1544,540,80,58},[&](float t){
        const float hz=20.f*std::pow(1000.f,t);
        const float hp=getParameter("hpf"),lp=getParameter("lpf");
        return 1.8f/(1.f+std::pow(hp/juce::jmax(1.f,hz),2.f))/(1.f+std::pow(hz/juce::jmax(1.f,lp),2.f))-0.9f;
    });
    // EQ is responsive to all four gain and frequency parameters; never a static picture.
    curve(g,{55,663,405,91},[&](float t){
        const float hz=20.f*std::pow(1000.f,t);
        float y=0;
        for(int j=1;j<=4;++j){
            const auto id=juce::String("eq")+juce::String(j);
            const auto fr=juce::String("eqFreq")+juce::String(j);
            const float shift=std::log(hz/juce::jmax(20.f,getParameter(fr.toRawUTF8())));
            y+=getParameter(id.toRawUTF8())*std::exp(-shift*shift*1.7f)/14.f;
        }
        return std::tanh(y);
    });
    curve(g,{730,664,371,42},[&](float t){
        const float hz=30.f*std::pow(650.f,t);
        const float lo=getParameter("mbXoverLow"),hi=getParameter("mbXoverHigh");
        const float a=std::log(hz/juce::jmax(45.f,lo));
        const float b=std::log(hz/juce::jmax(1200.f,hi));
        return .18f*std::tanh(a*3.f)-.18f*std::tanh(b*3.f)
               -(processor.multibandGainReductionDb[0].load(std::memory_order_relaxed)/30.f)*(1.f-t)
               -(processor.multibandGainReductionDb[2].load(std::memory_order_relaxed)/30.f)*t;
    });
    // TRUE input/output FFT captured in the audio callback, zeros remain flat when silent.
    const auto r=juce::Rectangle<float>(602,507,498,90);
    screen(g,r);
    if(peakOut>.0001f){
        constexpr size_t n=RuptureProcessor::spectrumSize;
        std::array<float,n*2> fftData{};
        const auto write=processor.spectrumWrite.load(std::memory_order_acquire);
        for(size_t j=0;j<n;++j){
            const uint32_t idx=(write-uint32_t(n)+uint32_t(j))%n;
            const float window=.5f-.5f*std::cos(2.f*PI*float(j)/float(n-1));
            fftData[j]=processor.spectrumCapture[idx].load(std::memory_order_relaxed)*window;
        }
        fft.performFrequencyOnlyForwardTransform(fftData.data());
        juce::Path p;
        const float sr=float(juce::jmax(8000.0,processor.getSampleRate()));
        for(int j=0;j<180;++j){
            const float t=j/179.f,hz=20.f*std::pow(1000.f,t);
            const int idx=juce::jlimit(1,int(n/2-2),int(hz*n/sr));
            const float mag=std::max({fftData[size_t(idx)],fftData[size_t(idx+1)],fftData[size_t(idx+2)],1.e-8f})/(n*.5f);
            const float db=juce::Decibels::gainToDecibels(mag,-100.f);
            const float y=r.getBottom()-juce::jlimit(0.f,1.f,(db+75.f)/75.f)*r.getHeight();
            if(j==0)p.startNewSubPath(r.getX(),y);else p.lineTo(r.getX()+t*r.getWidth(),y);
        }
        glowLine(g,p);
    }else drawNativeText(g,"NO INPUT  /  CLICK DEMO TO HEAR PROCESSING  /  WAV TO AUDITION",r.reduced(7),11.f,muted,juce::Justification::centred);
    glassSheen(g,r);
    // Live stereo scope from the lock-free audio ring.
    const auto scope=juce::Rectangle<float>(420,519,94,79);
    screen(g,scope);
    const auto wr=processor.scopeWrite.load(std::memory_order_acquire);
    g.setColour(red.withAlpha(.25f));g.drawLine(scope.getCentreX(),scope.getY()+3,scope.getCentreX(),scope.getBottom()-3,.8f);
    g.drawLine(scope.getX()+3,scope.getCentreY(),scope.getRight()-3,scope.getCentreY(),.8f);
    for(uint32_t i=0;i<170;i++){
        const uint32_t idx=(wr-1U-i*2U)%RuptureProcessor::scopeSize;
        const float l=processor.scopeLeft[idx].load(std::memory_order_relaxed);
        const float rt=processor.scopeRight[idx].load(std::memory_order_relaxed);
        const float side=(l-rt)*.5f,mid=(l+rt)*.5f;
        const float x=scope.getCentreX()+juce::jlimit(-1.f,1.f,side)*scope.getWidth()*.44f;
        const float y=scope.getCentreY()-juce::jlimit(-1.f,1.f,mid)*scope.getHeight()*.44f;
        g.setColour(hot.withAlpha(.12f));g.fillEllipse(x-1.2f,y-1.2f,2.4f,2.4f);
    }
    glassSheen(g,scope);
    for(const auto& indicator:std::array<std::pair<const char*,juce::Rectangle<float>>,3>{{
        {"eqOn",{244,720,115,18}},{"mbOn",{886,695,115,18}},
        {"dynamicsOn",{1293,697,115,18}}
    }}){
        if(getParameter(indicator.first)<.5f){
            g.setColour(juce::Colour::fromRGB(4,5,8).withAlpha(.84f));
            g.fillRoundedRectangle(indicator.second,3.f);
            drawNativeText(g,"MODULE BYPASSED",indicator.second,9.f,muted,juce::Justification::centred);
        }
    }
}
void RuptureEditor::paintMeters(juce::Graphics& g){
    const auto meter=[&](juce::Rectangle<float> r,float peak){
        screen(g,r);
        const float db=juce::Decibels::gainToDecibels(peak,-72.f);
        const float pct=juce::jlimit(0.f,1.f,(db+60.f)/60.f);
        const int segments=int((r.getHeight()-8)/6.f);
        for(int j=0;j<segments*pct;++j){
            const float y=r.getBottom()-6-6.f*j;
            g.setColour(j>segments*.82f?hot:red);
            g.fillRect(r.getX()+4,y,r.getWidth()-8,4.f);
        }
    };
    meter({696,820,24,64},peakIn);meter({990,820,24,64},peakOut);
    const float gr=processor.gainReductionDb.load(std::memory_order_relaxed);
    meter({1590,662,22,90},juce::jlimit(0.f,1.f,gr/24.f));
    const float corr=processor.stereoCorrelation.load(std::memory_order_relaxed);
    const auto r=juce::Rectangle<float>(332,546,65,16);
    screen(g,r);
    g.setColour(red.withAlpha(.95f));g.fillRect(r.getX()+3,r.getY()+4,(r.getWidth()-6)*juce::jlimit(0.f,1.f,(corr+1.f)*.5f),8.f);
    drawNativeText(g,juce::String(corr,2),{344,570,54,17},10.f,muted,juce::Justification::centred);
}
void RuptureEditor::paintWorkspaceBackdrop(juce::Graphics& g){
    juce::Rectangle<float> r{19.f,76.f,1633.f,854.f};
    g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(38,32,37),19.f,76.f,
        juce::Colour::fromRGB(6,8,12),1653.f,925.f,false));
    g.fillRoundedRectangle(r,13.f);
    g.setColour(juce::Colour::fromRGB(82,87,96));g.drawRoundedRectangle(r,13.f,1.3f);
    g.setColour(red.withAlpha(.26f));g.drawRoundedRectangle(r.reduced(5),10.f,1.f);
    drawNativeText(g,"OCR AUDIO  /  ANVIL X",{55,92,560,33},22.f,ivory,juce::Justification::centredLeft,true);
    drawNativeText(g,"DEEP WORKSPACE  ·  LIVE PARAMETER CONTROL",{1040,99,546,20},12.f,muted,juce::Justification::centredRight);
}
void RuptureEditor::paint(juce::Graphics& g){
    g.fillAll(juce::Colour::fromRGB(4,5,8));
    juce::Graphics::ScopedSaveState outer(g);
    g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(48,6,7),0.f,getHeight()*.86f,
                      juce::Colour::fromRGB(5,6,9),0.f,getHeight()*.24f,false));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2),12.f);
    juce::Graphics::ScopedSaveState logical(g);
    g.addTransform(juce::AffineTransform::scale(getWidth()/W,getHeight()/H));
    // Fixed original 72px preset/header plane. No more overlapping toolbar buttons.
    for(const auto& panel:panels)if(panel.coords.getY()==0 && panel.image.isValid())
        g.drawImage(panel.image,panel.coords.toFloat(),juce::RectanglePlacement::stretchToFit);
    paintHeadings(g,true);
    // Tabs live in their own 64px strip; MAIN artwork and controls move together.
    const auto strip=juce::Rectangle<float>(18.f,75.f,1636.f,54.f);
    g.setGradientFill(juce::ColourGradient(juce::Colour::fromRGB(39,41,48),18.f,75.f,
        juce::Colour::fromRGB(10,11,15),1654.f,129.f,false));
    g.fillRoundedRectangle(strip,6.f);
    g.setColour(juce::Colour::fromRGB(104,109,119));g.drawRoundedRectangle(strip,6.f,1.f);
    g.setColour(red.withAlpha(.42f));g.drawLine(22.f,128.f,1650.f,128.f,1.f);
    {
        juce::Graphics::ScopedSaveState moved(g);
        g.addTransform(juce::AffineTransform::translation(0.f,MAIN_SHIFT));
        if(activeWorkspace==Workspace::main){
            for(const auto& panel:panels)if(panel.coords.getY()!=0 && panel.image.isValid())
                g.drawImage(panel.image,panel.coords.toFloat(),juce::RectanglePlacement::stretchToFit);
            paintReactor(g);paintHeadings(g,false);paintDisplays(g);paintMeters(g);paintReadouts(g);
        } else paintWorkspaceBackdrop(g);
    }
}
void RuptureEditor::resized(){
    const float sx=getWidth()/W,sy=getHeight()/H;
    const auto shift=[](juce::Rectangle<int> r){
        return r.getY()<72?r:r.translated(0,juce::roundToInt(MAIN_SHIFT));
    };
    for(auto& control:knobs)control.view->setBounds(scaled(shift(control.bounds),sx,sy));
    for(auto& control:toggles)control.view->setBounds(scaled(shift(control.bounds),sx,sy));
    for(auto& control:combos)control.view->setBounds(scaled(shift(control.bounds),sx,sy));
    for(auto& control:actions)control.view->setBounds(scaled(shift(control.bounds),sx,sy));
    if(presetList)presetList->setBounds(scaled({755,12,256,41},sx,sy));
    if(eqGraph)eqGraph->setBounds(scaled({55,663+int(MAIN_SHIFT),405,91},sx,sy));
    const auto pageBounds=scaled({258,138+int(MAIN_SHIFT),1160,650},sx,sy);
    if(mbOverlay)mbOverlay->setBounds(pageBounds);
    if(hitOverlay)hitOverlay->setBounds(pageBounds);
    if(adaptiveOverlay)adaptiveOverlay->setBounds(pageBounds);
    if(subForgeOverlay)subForgeOverlay->setBounds(pageBounds);
    if(impactOverlay)impactOverlay->setBounds(pageBounds);
    if(resonanceOverlay)resonanceOverlay->setBounds(pageBounds);
    if(fxChainWorkspace)fxChainWorkspace->setBounds(pageBounds);
    if(monitorWorkspace)monitorWorkspace->setBounds(pageBounds);
    if(gritLabWorkspace)gritLabWorkspace->setBounds(pageBounds);
    for(size_t i=0;i<workspaceTabs.size();++i)
        if(workspaceTabs[i])workspaceTabs[i]->setBounds(scaled({20+int(i)*164,81,158,41},sx,sy));
}
void RuptureEditor::timerCallback(){
    // Phase 08.1: optical audio response from the same lock-free output ring
    // captured by the MONITOR screen. No changes to DAW audio routing.
    const uint32_t currentWrite=processor.spectrumWrite.load(std::memory_order_acquire);
    const bool freshAudio=currentWrite!=lastReactorWrite;
    lastReactorWrite=currentWrite;
    const float rms=freshAudio?processor.outputRms.load(std::memory_order_relaxed):0.f;
    const float desiredLevel=reactor_visual::levelFromRms(rms);
    reactorLevel=reactor_visual::smooth(reactorLevel,desiredLevel,.66f,.11f);
    if(freshAudio){
        constexpr size_t count=RuptureProcessor::spectrumSize;
        std::fill(reactorFftBuffer.begin(),reactorFftBuffer.end(),0.f);
        for(size_t j=0;j<count;++j){
            const auto slot=(currentWrite-uint32_t(count)+uint32_t(j))%uint32_t(count);
            const float window=.5f-.5f*std::cos(2.f*PI*float(j)/float(count-1));
            reactorFftBuffer[j]=processor.spectrumCapture[slot].load(std::memory_order_relaxed)*window;
        }
        fft.performFrequencyOnlyForwardTransform(reactorFftBuffer.data());
        const float sr=float(juce::jmax(8000.0,processor.getSampleRate()));
        for(size_t j=0;j<reactorBins;++j){
            const float hz=reactor_visual::bandFrequency(j,reactorBins,sr);
            const size_t bin=reactor_visual::binIndex(hz,sr,count);
            const float mag=std::max({reactorFftBuffer[bin],reactorFftBuffer[bin+1],reactorFftBuffer[bin+2],1.e-8f})/float(count*.5f);
            const float strength=reactor_visual::spectralStrength(mag);
            reactorSpectrum[j]=reactor_visual::smooth(reactorSpectrum[j],strength,.78f,.16f);
        }
    }else{
        for(auto& value:reactorSpectrum)value*=.84f;
    }
    reactorTrail[reactorTrailHead]=reactorSpectrum;
    reactorTrailHead=(reactorTrailHead+1)%reactorTrailFrames;
    peakIn=juce::jmax(processor.inputPeak.load(std::memory_order_relaxed),peakIn*.78f);
    peakOut=juce::jmax(processor.outputPeak.load(std::memory_order_relaxed),peakOut*.78f);
    for(auto& act:actions){
        const auto name=act.view->getButtonText();
        if(name=="DEMO"||name=="STOP"){
            const auto text=processor.isAuditionEnabled()?"STOP":"DEMO";
            if(name!=text)act.view->setButtonText(text);
            act.view->setToggleState(processor.isAuditionEnabled(),juce::dontSendNotification);
        } else if(name=="IMPACT"){
            act.view->setToggleState(getParameter("impactOn")>.5f,juce::dontSendNotification);
        } else if(name=="BYPASS"){
            act.view->setToggleState(getParameter("bypass")>.5f,juce::dontSendNotification);
        } else if(name=="ALL"||name=="LOW"||name=="MID"||name=="HIGH"){
            const int wanted=name=="ALL"?0:name=="LOW"?1:name=="MID"?2:3;
            act.view->setToggleState(juce::roundToInt(getParameter("bandSolo"))==wanted,juce::dontSendNotification);
        }
    }
    if(eqGraph)eqGraph->repaint();
    repaint();
}
} // namespace ocr::rupture
