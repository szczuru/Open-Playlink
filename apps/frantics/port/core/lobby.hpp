// From the start of the program to the first minigame (ServerSelect): looking for a PS4, its address by hand, connecting.
#pragma once
#include "client.hpp"
#include "../../../knowledge-is-power/port/core/discovery.hpp"

namespace frantics {

class Lobby : public Widget {
public:
    Lobby(World& w, kip::Discovery& finder);
    ~Lobby() override;
    void tick(float dt);
    bool back();
    bool step(int dx, int dy);
    void closed(int reason);                                // the connection was not made or has ended while this was seen
    void level(bool loaded);                                // the PS4 has said which minigame is on; loaded: it can be shown
    void open();                                            // the list, after a game that was left
    void type();                                            // the keyboard for the address
    void join(const std::string& address);
    void wake() { if (panel_ == List || panel_ == Teaching) { finder_.stop(); finder_.start(); } }
    bool seen() const { return panel_ != Gone; }
    bool typing() const { return panel_ == Custom || panel_ == Opening || panel_ == List || panel_ == Failed; }        // type() does something
    bool first() const { return panel_ == Opening; }        // there is nothing to go back to
    std::unique_ptr<Node> root;
    Node& area;

private:
    enum Panel { Loading, Opening, Teaching, List, Failed, Connecting, Connected, Custom, Gone };
    Node& n(int id) const { return Kit::of(*root, id); }
    void go(Panel p);
    void top(bool on) { kit.play(n(223), "ShowTopBar", on); }
    void bar(bool on) { kit.play(n(218), "ShowMessageBar", on); }
    void found();
    void rows();

    World& w_;
    kip::Discovery& finder_;
    std::unique_ptr<Pages> pages_;
    std::unique_ptr<SettingsPanel> settings_;
    std::unique_ptr<NoWifi> wifi_;
    std::unique_ptr<Press> join_, retry_;
    std::vector<kip::Console> consoles_;
    std::vector<std::string> shown_;
    Panel panel_ = Loading;
    float timer_ = 0;
    bool loaded_ = false, custom_ = false;
};

} // namespace frantics
