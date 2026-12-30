// Turning the instrument off: it asks first, then the picture falls in like on
// an old tube, and the Pi shuts down. The Pi lets its user do that after
// bench/10-from-the-screen.sh.

#pragma once

#include "app.hpp"

static constexpr double FALL = 0.45, CLOSE = 0.3;      // to a line, and to a point

inline void App::askOff() {
    if (leaving != STAYING) { if (leaving == ASKING) stay(); return; }
    skipAnimation();
    showSheet(false);
    if (trial) takeTrial();
    if (dirtyKnob) runKnob();
    save();
    menu.items.clear();
    grip = {};
    offered.all.clear();
    finger.ours = false;
    pulling = false;
    square = 0;
    mayLeave = answerOf("busctl --timeout=2 call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager CanPowerOff").find("\"yes\"") != string::npos;
    leaving = ASKING;
    screen.uncover();
}

inline void App::stay() {
    leaving = STAYING;
    screen.uncover();
    follow = true;
}

inline void App::leave() {
    if (!mayLeave) return;
    if (errand.valid()) { say(U"it is still busy with the stick"); stay(); return; }
    stopAll();
    changed = changed ? changed : now();
    save();
    leaving = GOING;
    leftAt = now();
    const double from = leftAt;
    const int wide = screen.wide() / Screen::DOT, tall = screen.tall() / Screen::DOT;
    screen.cast([this, from, wide, tall](int i, int j) -> uint32_t {
        const double fall = soft(part(drawn, from, FALL)), shut = soft(part(drawn, from + FALL, CLOSE));
        const double high = tall / 2.0 * (1 - fall), far = wide / 2.0 * (1 - shut);
        const double y = std::abs(j + .5 - tall / 2.0), x = std::abs(i + .5 - wide / 2.0);
        if (y > high + .5 || x > far) return BACK;
        return high < 1.5 ? PALETTE[BRIGHT] : y > high - 1 - 5 * fall ? blend(PALETTE[AMBER], PALETTE[BRIGHT], fall) : dither(i, j) < fall * fall ? PALETTE[AMBER] : Screen::OLD;
    });
    turnUntil = from + FALL + CLOSE;
}

// The picture is gone, now the rest goes.
inline void App::goOff() {
    if (leaving != GOING || now() < leftAt + FALL + CLOSE + .3) return;
    leaving = GONE;
    draw();
    screen.flush(false);
    screen.present(false);
    const string said = answerOf("systemctl poweroff");
    if (said.empty()) return;
    fprintf(stderr, "%s", said.c_str());
    stay();
    say(U"it could not turn itself off");
}

// True when it was for this page.
inline bool App::leaveKey(int code) {
    if (leaving == STAYING) return false;
    if (leaving != ASKING) return true;
    if (code == KeyPress::ENTER || code == KeyPress::PAD_ENTER) { if (mayLeave) leave(); else stay(); }
    else if (code) stay();
    return true;
}

static constexpr int OFF_Y = 700, OFF_H = 84, OFF_W = 330;

inline bool App::leaveFinger() {
    if (leaving == STAYING) return false;
    if (!finger.down || !finger.fresh || leaving != ASKING) return true;
    finger.fresh = finger.ours = false;
    if (mayLeave && finger.x >= 60 && finger.x < 60 + OFF_W && finger.y >= OFF_Y && finger.y < OFF_Y + OFF_H) leave();
    else stay();                               // anywhere else
    return true;
}

inline void App::drawLeaving() {
    screen.clear();
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    auto middle = [&](int y, const string& s, uint32_t c, bool bold) { for (size_t i = 0; i < s.size(); i++) screen.letter((screen.wide() - int(s.size()) * screen.cw) / 2 + int(i) * screen.cw, y, char32_t(static_cast<unsigned char>(s[i])), c, bold); };
    if (leaving == ASKING) {
        drawHeader();
        drawButtons("");
        powerSign(fill, 400, 420, 58, 9, PALETTE[AMBER]);
        middle(530, mayLeave ? "turn it off?" : "it can't turn itself off yet", PALETTE[BRIGHT], true);
        middle(574, mayLeave ? decode(piece) == U"" ? "everything is saved" : piece + " is saved" : "Run this once on the Pi:", PALETTE[AMBER], false);
        if (!mayLeave) middle(608, "sudo bash slop2/bench/10-from-the-screen.sh", PALETTE[AMBER], false);
        const string names[] = {"turn off", mayLeave ? "stay" : "all right"}, keys[] = {"ENTER", "ESC"};
        for (int k = !mayLeave; k < 2; k++) {
            const int x = mayLeave ? 60 + k * (OFF_W + 20) : 400 - OFF_W / 2;
            if (!k) { fill(x, OFF_Y, OFF_W, OFF_H, PALETTE[AMBER]); for (int j = 0; j < 14; j++) fill(x + OFF_W - 14 + j, OFF_Y + OFF_H - j - 1, 14 - j, 1, BACK); }
            else { fill(x, OFF_Y, OFF_W, 2, PALETTE[AMBER]); fill(x, OFF_Y + OFF_H - 2, OFF_W, 2, PALETTE[AMBER]); fill(x, OFF_Y, 2, OFF_H, PALETTE[AMBER]); fill(x + OFF_W - 2, OFF_Y, 2, OFF_H, PALETTE[AMBER]); }
            for (size_t i = 0; i < names[k].size(); i++) screen.letter(x + 24 + int(i) * screen.cw, OFF_Y + 28, char32_t(names[k][i]), k ? PALETTE[AMBER] : BACK, true);
            screen.small(x + OFF_W - 30 - 8 * int(keys[k].size()), OFF_Y + 34, keys[k], k ? PALETTE[DIM] : BACK, true);
        }
        return;
    }
    // Nothing is left but this
    header.fill(0, 0, header.width, header.height, BACK);
    footer.fill(0, 0, footer.width, footer.height, BACK);
    screen.strip(header, 0);
    screen.strip(footer, screen.tall() - footer.height);
    if (leaving == GONE) middle(626, "You can unplug it when its light is red", PALETTE[DIM], false);
}
