// From the start of the program until it is connected (ServerSelect): two pages for the first time, looking for a PS4, its address by hand.
#pragma once
#include "widgets.hpp"
#include "../../../knowledge-is-power/port/core/discovery.hpp"

namespace chimparty {

class Lobby : public Widget {
public:
    Lobby(World& w, Node& root, kip::Discovery& finder);
    ~Lobby() override;
    enum Panel { None, First, Second, Start, Searching, NotFound, Custom, Selection, Connecting };
    void open(Panel p) { n(137).show(true); go(p); }
    void close() { go(None); n(137).show(false); }
    void tick(float dt);
    bool back();                                            // false: there is nothing to go back to
    void type();                                            // the keyboard for the address
    void join(const std::string& address, bool aloud = true);
    void wake() { if (panel_ == Searching) { finder_.stop(); finder_.start(); } }
    bool seen() const { return panel_ != None; }
    bool typing() const { return panel_ != None && panel_ != First && panel_ != Second && panel_ != Connecting; }     // type() does something
    Panel panel() const { return panel_; }
    Call opened, help;                                      // the two pages were read; "how do I connect?"

private:
    Node& n(int id) const { return Kit::of(root_, id); }
    void go(Panel p);
    void rows();

    World& w_;
    Node& root_;
    kip::Discovery& finder_;
    std::vector<kip::Console> consoles_;
    Panel panel_ = None;
    float timer_ = 0, since_ = 0;
};

std::string address(uint32_t ip);
uint32_t number(const std::string& ip);                     // 0 when it is none

} // namespace chimparty
