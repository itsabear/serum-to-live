#include "PluginEditor.h"

namespace {
// B Slab front panel, millimetres (same numbers as mr1_parts.py)
constexpr float kPanelW = 213.9f, kPanelH = 112.0f, kRadius = 7.0f;   // sized from the measured glass
constexpr float kWinX = 10.41f, kWinY = 13.575f, kWinW = 193.08f, kWinH = 62.4f;   // lit area 191.08 x 60.40 + 1 mm
constexpr float kRowY = 95.65f, kKey = 9.5f;   // 9.5 mm LED buttons, no printed caps
constexpr float kKeyX[MR_KEY_COUNT] = {66.31f, 86.63f, 106.95f, 127.27f, 147.59f};   // centred under the screen
constexpr const char* kKeyName[MR_KEY_COUNT] = {"A", "B", "WIDE", "HOLD", "RESET"};
constexpr float kKnobX = 191.9f, kKnobR = 11.0f;
constexpr float kMargin = 10.0f;   // stage around the panel, mm

const juce::Colour cStage(0xff1d1d1d), cBody(0xffd7d7d2), cBodyShade(0xff9d9d97), cKey(0xffecece8),
    cEdge(0xffbebeb8), cUnlit(0xffa4a49e), cOrange(0xffff4400), cLegend(0xff8f8f89), cInk(0xff4a4a47);
}  // namespace

MR1Editor::MR1Editor(MR1Processor& p)
    : AudioProcessorEditor(&p), proc(p), rgb(static_cast<size_t>(MR_W * MR_H * 3)),
      screen(juce::Image::RGB, MR_W, MR_H, true) {
    setResizable(true, true);
    const double ratio = (kPanelW + 2 * kMargin) / (kPanelH + 2 * kMargin + 8.0f);
    if (auto* c = getConstrainer()) {
        c->setFixedAspectRatio(ratio);
        c->setSizeLimits(620, static_cast<int>(620 / ratio), 2000, static_cast<int>(2000 / ratio));
    }
    setSize(1000, static_cast<int>(1000 / ratio));
    setWantsKeyboardFocus(true);
    lastMs = juce::Time::getMillisecondCounterHiRes();
    startTimerHz(60);
}

MR1Editor::~MR1Editor() { stopTimer(); }

// ------------------------------------------------------------------ geometry
float MR1Editor::scale() const { return getWidth() / (kPanelW + 2 * kMargin); }
juce::Point<float> MR1Editor::origin() const { return {kMargin * scale(), kMargin * scale()}; }
juce::Rectangle<float> MR1Editor::mm(float x, float y, float w, float h) const {
    const float s = scale();
    const auto o = origin();
    return {o.x + x * s, o.y + y * s, w * s, h * s};
}
juce::Rectangle<float> MR1Editor::keyRect(int k) const { return mm(kKeyX[k] - kKey / 2, kRowY - kKey / 2, kKey, kKey); }
juce::Point<float> MR1Editor::knobCentre() const { return mm(kKnobX, kRowY, 0, 0).getPosition(); }
float MR1Editor::knobRadius() const { return kKnobR * scale(); }
int MR1Editor::keyAt(juce::Point<float> p) const {
    for (int k = 0; k < MR_KEY_COUNT; ++k)
        if (keyRect(k).expanded(2).contains(p)) return k;
    return -1;
}
bool MR1Editor::onKnob(juce::Point<float> p) const { return p.getDistanceFrom(knobCentre()) <= knobRadius() + 3; }

// ------------------------------------------------------------------ frame loop
void MR1Editor::handle(int action) {
    if (action == MR_ACT_RESET_INTEGRATED) proc.meter.requestReset();
}

void MR1Editor::timerCallback() {
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float dt = static_cast<float>(juce::jlimit(0.0, 0.25, (now - lastMs) / 1000.0));
    lastMs = now;

    // demo mode with no audio callback running: drive the meter from here (48 kHz, 1/60 s)
    if (proc.demo && now - proc.lastAudioMs.load() > 250.0) proc.demoTick(800);

    mr_frame_t f;
    const mr_frame_t* fresh = nullptr;
    if (proc.meter.latest(f) && f.seq != lastSeq) {
        lastSeq = f.seq;
        fresh = &f;
    }
    // keyboard RESET release (the R key)
    if (resetKeyDown && !juce::KeyPress::isKeyCurrentlyDown('r') && !juce::KeyPress::isKeyCurrentlyDown('R')) {
        resetKeyDown = false;
        mr_ui_event(&proc.ui, MR_EV_KEY_UP, MR_KEY_RESET);
    }
    handle(mr_ui_tick(&proc.ui, fresh, dt));
    mr_render(&proc.ui, rgb.data());

    {
        juce::Image::BitmapData bd(screen, juce::Image::BitmapData::writeOnly);
        const uint8_t* src = rgb.data();
        for (int y = 0; y < MR_H; ++y) {
            uint8_t* line = bd.getLinePointer(y);
            for (int x = 0; x < MR_W; ++x, src += 3)
                reinterpret_cast<juce::PixelRGB*>(line + x * bd.pixelStride)->setARGB(255, src[0], src[1], src[2]);
        }
    }
    mr_ui_leds(&proc.ui, leds.data());
    repaint();
}

// ------------------------------------------------------------------ painting
void MR1Editor::paint(juce::Graphics& g) {
    const float s = scale();
    g.fillAll(cStage);

    // body with a soft drop shadow and the PR-1 style bottom edge
    const auto body = mm(0, 0, kPanelW, kPanelH);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(body.translated(0, 3.0f * s).expanded(1.0f * s), kRadius * s);
    g.setColour(cBodyShade);
    g.fillRoundedRectangle(body.translated(0, 1.4f * s), kRadius * s);
    g.setColour(cBody);
    g.fillRoundedRectangle(body, kRadius * s);

    // window: the real renderer output, letterboxed into the lit area
    const auto win = mm(kWinX, kWinY, kWinW, kWinH);
    g.setColour(juce::Colour(0xff050505));
    g.fillRoundedRectangle(win, 1.5f * s);
    const auto lit = win.reduced(1.0f * s).withSizeKeepingCentre(win.getWidth() - 2 * s, (win.getWidth() - 2 * s) * MR_H / MR_W);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(screen, lit);

    // nameplate
    g.setColour(juce::Colour(0xff5d5d58));
    g.setFont(juce::FontOptions(4.4f * s, juce::Font::bold));
    g.drawText("studiobehr", mm(9, kRowY - 6.5f, 50, 6), juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff7a7a74));
    g.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 3.6f * s, juce::Font::bold));
    g.drawText("mr-1", mm(9, kRowY, 30, 5), juce::Justification::centredLeft);

    // keys: 9.5 mm LED buttons; the whole cap glows orange when its function is on
    for (int k = 0; k < MR_KEY_COUNT; ++k) {
        auto r = keyRect(k);
        const bool down = pressedKey == k;
        const bool keyLit = leds[static_cast<size_t>(k)] != 0;
        g.setColour(juce::Colour(0xff6b6b66));
        g.fillRoundedRectangle(r.expanded(0.25f * s), 0.8f * s);            // the 10 mm hole
        r = r.translated(0, down ? 0.3f * s : 0.0f);
        if (keyLit) {
            g.setColour(cOrange.withAlpha(0.35f));
            g.fillRoundedRectangle(r.expanded(1.6f * s), 2.0f * s);
            juce::ColourGradient glow(juce::Colour(0xffffb07f), r.getCentreX(), r.getCentreY(),
                                      juce::Colour(0xffff5a14), r.getRight(), r.getBottom(), true);
            g.setGradientFill(glow);
        } else {
            g.setColour(juce::Colour(0xffecebe4));
        }
        g.fillRoundedRectangle(r, 0.6f * s);
        g.setColour(keyLit ? juce::Colour(0xffe04000) : juce::Colour(0xffc4c3bb));
        g.drawRoundedRectangle(r, 0.6f * s, 0.25f * s);
        g.setColour(cLegend);
        g.setFont(juce::FontOptions(2.6f * s, juce::Font::bold));
        g.drawText(kKeyName[k], mm(kKeyX[k] - 10, kRowY + 6.2f, 20, 4), juce::Justification::centred);
    }

    // knob
    const auto c = knobCentre();
    const float R = knobRadius();
    g.setColour(cEdge);
    g.fillEllipse(juce::Rectangle<float>(2 * R, 2 * R).withCentre(c.translated(0, 1.2f * s)));
    juce::ColourGradient grad(juce::Colour(0xfffbfbf8), c.x - R * 0.3f, c.y - R * 0.4f, juce::Colour(0xffcfcfc9), c.x + R, c.y + R, true);
    g.setGradientFill(grad);
    g.fillEllipse(juce::Rectangle<float>(2 * R, 2 * R).withCentre(c));
    g.setColour(cEdge);
    g.drawEllipse(juce::Rectangle<float>(2 * R, 2 * R).withCentre(c), 0.3f * s);
    g.setColour(cInk);
    const auto tip = c.getPointOnCircumference(R - 2.0f * s, knobAngle);
    const auto base = c.getPointOnCircumference(R - 6.0f * s, knobAngle);
    g.drawLine({base, tip}, 1.2f * s);

    // how to drive it
    g.setColour(juce::Colour(0xff8a8a85));
    g.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 2.9f * s, juce::Font::plain));
    g.drawText("KEYS: CLICK  *  RESET: HOLD 1/2 S  *  KNOB: DRAG OR SCROLL = MODE, CLICK = TARGET  *  KEYBOARD: A B W H R, ARROWS, ENTER",
               mm(0, kPanelH + 3.0f, kPanelW, 5), juce::Justification::centred);
}

// ------------------------------------------------------------------ input
void MR1Editor::mouseDown(const juce::MouseEvent& e) {
    const auto p = e.position;
    if (onKnob(p)) {
        knobDrag = true;
        knobMoved = false;
        dragSteps = 0;
        return;
    }
    pressedKey = keyAt(p);
    if (pressedKey >= 0) handle(mr_ui_event(&proc.ui, MR_EV_KEY_DOWN, pressedKey));
}

void MR1Editor::mouseDrag(const juce::MouseEvent& e) {
    if (!knobDrag) return;
    if (e.getDistanceFromDragStart() > 3) knobMoved = true;
    const int target = -e.getDistanceFromDragStartY() / 24;   // one detent per 24 px of vertical drag
    while (dragSteps != target) {
        const int dir = target > dragSteps ? 1 : -1;
        handle(mr_ui_event(&proc.ui, MR_EV_TURN, dir));
        knobAngle += dir * juce::MathConstants<float>::pi / 6;
        dragSteps += dir;
    }
}

void MR1Editor::mouseUp(const juce::MouseEvent&) {
    if (knobDrag) {
        if (!knobMoved) handle(mr_ui_event(&proc.ui, MR_EV_PUSH, 0));
        knobDrag = false;
        return;
    }
    if (pressedKey >= 0) handle(mr_ui_event(&proc.ui, MR_EV_KEY_UP, pressedKey));
    pressedKey = -1;
}

void MR1Editor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (!onKnob(e.position) || std::abs(w.deltaY) < 1.0e-6f) return;
    const int dir = w.deltaY > 0 ? 1 : -1;
    handle(mr_ui_event(&proc.ui, MR_EV_TURN, dir));
    knobAngle += dir * juce::MathConstants<float>::pi / 6;
}

bool MR1Editor::keyPressed(const juce::KeyPress& k) {
    const int c = juce::CharacterFunctions::toUpperCase(k.getTextCharacter());
    int key = -1;
    if (c == 'A' || c == '1') key = MR_KEY_A;
    else if (c == 'B' || c == '2') key = MR_KEY_B;
    else if (c == 'W') key = MR_KEY_WIDE;
    else if (c == 'H') key = MR_KEY_HOLD;
    else if (c == 'R') {
        if (!resetKeyDown) {
            resetKeyDown = true;
            handle(mr_ui_event(&proc.ui, MR_EV_KEY_DOWN, MR_KEY_RESET));
        }
        return true;
    }
    if (key >= 0) {
        handle(mr_ui_event(&proc.ui, MR_EV_KEY_DOWN, key));
        handle(mr_ui_event(&proc.ui, MR_EV_KEY_UP, key));
        return true;
    }
    if (k.getKeyCode() == juce::KeyPress::rightKey || k.getKeyCode() == juce::KeyPress::upKey) {
        handle(mr_ui_event(&proc.ui, MR_EV_TURN, 1));
        knobAngle += juce::MathConstants<float>::pi / 6;
        return true;
    }
    if (k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::downKey) {
        handle(mr_ui_event(&proc.ui, MR_EV_TURN, -1));
        knobAngle -= juce::MathConstants<float>::pi / 6;
        return true;
    }
    if (k.getKeyCode() == juce::KeyPress::returnKey) {
        handle(mr_ui_event(&proc.ui, MR_EV_PUSH, 0));
        return true;
    }
    return false;
}

bool MR1Editor::keyStateChanged(bool) { return false; }
