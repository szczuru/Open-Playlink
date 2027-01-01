// Plays by itself on a console or in an emulator, against tests/fake_console.cpp: touches whatever a player would touch.
#pragma once
#include "ui_probe.hpp"

#include <malloc.h>

static void robot(kip::App& app, double now) {
    using namespace kip;
    using P = UiProbe;
    static size_t least = SIZE_MAX;
    const size_t left = envGetHeapSize() - mallinfo().uordblks;
    if (left + (1u << 20) < least) { least = left; app.link.log("memory left, MB: " + std::to_string(left / 1048576.) + ", for pictures: " + std::to_string(linearSpaceFree() / 1048576.)); }
    static double next = 0, pressed = 0;
    static float x = 0, y = 0, tx = 0, ty = 0;
    static bool down = false, held = false, menu = false;
    if (down) {
        const float k = (float)std::min(1., (now - pressed) / 0.35);
        app.ui.move(7, x + (tx - x) * k, y + (ty - y) * k);
        if (now - pressed < (held ? 2.5 : 0.4)) return;
        app.ui.up(7, tx, ty);
        down = false;
        next = now + 0.8;
    }
    if (now < next) return;
    next = now + 0.4;
    const auto& s = app.client.state();
    auto press = [&](P::What what, int i = -1, float dx = 0, float dy = 0) {
        if (!P::find(app.ui, what, i, x, y)) return false;
        tx = x + dx; ty = y + dy;
        app.ui.down(7, x, y);
        down = true; held = what == P::Start;
        pressed = now;
        return true;
    };
    if (s.popup.open) { if (!press(P::PopupClose)) press(P::Reconnect); return; }
    switch (s.screen) {
    case Screen::Initial: {
        static double since = now;
        if (now - since < 3 || app.playing()) return;
        if (!menu && press(P::OpenMenu)) { menu = true; next = now + 3; return; }
        if (menu && press(P::MenuCancel)) return;
        press(P::Join);
        since = now + 4;
        return;
    }
    case Screen::NameEntry: if (!press(P::NameNext)) app.client.submitName("Żółwik"); return;
    case Screen::Avatar: if (!press(P::CharacterNext)) press(P::Character, 4); return;
    case Screen::Portrait: {
        static double since = now;
        if (now - since < 5) return;
        if (!press(P::PhotoNext) && !press(P::Shoot)) press(P::NoPhoto);
        return;
    }
    case Screen::ConfirmProfile: press(P::Confirm); return;
    case Screen::Guesstimate: {
        static int moved = 0;
        if (moved++ % 4 < 3) press(P::Slider, -1, moved % 2 ? 260.f : -120.f); else press(P::GuessConfirm);
        return;
    }
    case Screen::Sorting: { static int way = 0; press(P::SortCard, -1, way++ % 2 ? 360.f : -360.f); return; }
    case Screen::Linking: {
        float ax, ay, bx, by;
        for (int i = 0; i < 6; i += 2)
            if (P::find(app.ui, P::LinkCard, i, ax, ay) && P::find(app.ui, P::LinkCard, i + 1, bx, by)) { press(P::LinkCard, i, bx - ax, by - ay); return; }
        return;
    }
    default: break;
    }
    if (press(P::Bomb) || press(P::Start) || press(P::Unroll) || press(P::AbilityConfirm) || press(P::Target) || press(P::Ability, 1) || press(P::Door, 2) || press(P::PowerPick)) return;
    static int answer = 0;
    ++answer;
    press(P::Answer, answer % 4, answer % 3 ? 0.f : 500.f, answer % 3 ? 0.f : 300.f);
}
