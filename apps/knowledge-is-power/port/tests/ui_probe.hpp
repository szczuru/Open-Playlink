// Lets a test touch what the interface shows, without knowing where it is.
#pragma once
#include "../core/ui.hpp"

#include <algorithm>
#include <cstdio>

namespace kip {
struct UiProbe {        // finds what can be touched, like a player who looks at the screen
    enum What { Join, EnterIp, EditName, NameNext, Character, CharacterNext, Confirm, Start, Fact, Answer, Slider, GuessConfirm, SortCard, LinkCard, Door, Ability,
                AbilityBack, Target, AbilityConfirm, PowerPick, OpenMenu, OpenHelp, OpenAddress, OpenConsoles, PageBack, Language, LanguageMenu, Shoot, Retake, PhotoNext,
                NoPhoto, PopupClose, Unroll, MenuCancel, Reconnect, Bomb };
    static int kind(What w) {
        static const int kinds[] = {Ui::Join, Ui::EnterIp, Ui::EditName, Ui::NameNext, Ui::Character, Ui::CharacterNext, Ui::Confirm, Ui::Start, Ui::Fact, Ui::AnswerButton,
            Ui::Slider, Ui::GuessConfirm, Ui::SortCard, Ui::LinkCard, Ui::CategoryDoor, Ui::AbilityCard, Ui::AbilityBack, Ui::Target, Ui::AbilityConfirm, Ui::PowerPick,
            Ui::OpenMenu, Ui::OpenHelp, Ui::OpenAddress, Ui::OpenConsoles, Ui::PageBack, Ui::Language, Ui::LanguageMenu, Ui::Shoot, Ui::Retake, Ui::PhotoNext,
            Ui::NoPhoto, Ui::PopupClose, Ui::Unroll, Ui::MenuCancel, Ui::Reconnect, Ui::BombTouch};
        return kinds[w];
    }
    static bool find(Ui& ui, What w, int index, float& x, float& y) {
        for (size_t i = ui.regions_.size(); i-- > 0;) {
            const auto& r = ui.regions_[i];
            if (r.kind != kind(w) || (index >= 0 && r.index != index)) continue;
            x = r.r.x + r.r.w / 2; y = r.r.y + r.r.h / 2;
            const auto* top = ui.hit(x, y);
            return top && top->kind == r.kind && top->index == r.index;
        }
        return false;
    }
    // Everything that reacts must be on the screen and large enough for a finger or the stylus.
    static int awkward(Ui& ui, const char* name) {
        int bad = 0;
        for (const auto& r : ui.regions_) {
            if (r.r.w >= 1900) continue;
            const float x0 = std::max(0.f, r.r.x), y0 = std::max(0.f, r.r.y), x1 = std::min(1440.f, r.r.x + r.r.w), y1 = std::min(1080.f, r.r.y + r.r.h);
            if (x1 - x0 >= 110 && y1 - y0 >= 90 && (x1 - x0) * (y1 - y0) >= 0.8f * r.r.w * r.r.h) continue;
            printf("awkward on %s: kind %d/%d at %.0f %.0f, %.0f x %.0f\n", name, (int)r.kind, r.index, r.r.x, r.r.y, r.r.w, r.r.h);
            ++bad;
        }
        return bad;
    }
};
}
