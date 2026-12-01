// SPDX-FileCopyrightText: 2021 XITRIX
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <vector>

#include <aurore/core/application.hpp>
#include <aurore/core/bind.hpp>
#include <aurore/core/box.hpp>
#include <aurore/views/image.hpp>
#include <aurore/views/label.hpp>

namespace aurore
{

// The footer's hints and clock with a larger text (Label::setFontScale):
// drawn at most `max` times their size (1 by default: they keep theirs),
// smaller again when the footer has no room for them.
void setHintsFontScaleMax(float max);
float getHintsFontScaleMax();

class Hint : public Box
{
  public:
    Hint(std::shared_ptr<Action> action, bool allowAButtonTouch = false);
    static std::string getKeyIcon(ControllerButton button, bool ignoreKeysSwap = false);

    // Its width with its key and text at their full size.
    float fullWidth();

    void draw(NVGcontext* vg, float x, float y, float width, float height, Style style, FrameContext* ctx) override;

  private:
    std::shared_ptr<Action> action;

    AURORE_BIND(Label, icon, "icon");
    AURORE_BIND(Label, hint, "hint");
};

class Hints : public Box
{
  public:
    Hints();
    ~Hints();

    void setAddUnableAButtonAction(bool value)
    {
        addUnableAButtonAction = value;
    }

    bool getAddUnableAButtonAction() const
    {
        return addUnableAButtonAction;
    }

    void setAllowAButtonTouch(bool value)
    {
        allowAButtonTouch = value;
    }

    bool getAllowAButtonTouch() const
    {
        return allowAButtonTouch;
    }

    static View* create();

    void onLayout() override;

  private:
    void refillHints(View* focusView);
    float room();
    bool roomUnknown            = false;
    bool addUnableAButtonAction = true;
    bool allowAButtonTouch      = false;
    bool forceShown             = false;

    // What the hints on show were built from (see refillHints).
    std::string hintsKey;

    VoidEvent::Subscription hintSubscription;
};

// Draws the hints as they are once a screen has opened or closed: greyed
// only for an action that is not available, not while the input is blocked
// by the screen's fade. So a screenshot does not depend on when it was taken.
void setHintsSteady(bool steady);

// The actions of `owner` (but A and B) are the footer's optional hints: keys
// that work from any screen, which a screen with its own keys may need the
// room of. When the hints do not all fit at their full size, the optional
// ones are left out, the last one first. nullptr (the default): none.
void setHintsOptionalOwner(View* owner);
View* getHintsOptionalOwner();

// A backdrop under each hint, and under the footer's clock, battery and
// Wi-Fi: the theme's background, a little see-through, in a rounded frame. For an app that draws under the screens
// (Application::getUnderlayDrawEvent), so the hints stay readable over it.
// Off by default; read as each hint is drawn.
void setHintsBackdrop(bool on);
bool getHintsBackdrop();

// The frames of the hints (and of the clock, battery and Wi-Fi while the
// backdrop is on) drawn in the last frame, in layout units (at most 16, none
// while no footer is shown): where an app drawing under the screens
// can keep clear. Application::frame empties the list before the screens
// are drawn, after the underlay. UI thread only.
const std::vector<Rect>& getDrawnHintFrames();
void clearDrawnHintFrames();

// For the footer's views: the backdrop in `frame`, and a frame added to
// getDrawnHintFrames().
void drawFooterBackdrop(NVGcontext* vg, FrameContext* ctx, Rect frame, float alpha);
void recordFooterFrame(Rect frame);

} // namespace aurore
