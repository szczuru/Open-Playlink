// Stars and what they are for: the bar at the top (ChimpClientTopBar), presents and the clothes of the chimpanzee (ChimpMainCustomizationPanel).
#pragma once
#include "widgets.hpp"

namespace chimparty {

struct Prop { int id, part; bool female; std::string icon; int prefab; };

class Wardrobe : public Widget {
public:
    Wardrobe(World& w, Node& root);
    void stars(int count);
    void open();
    void close();
    bool seen() const { return n(638).active; }
    bool back();
    void colours();
    void tick(float) {}
    void send();                                            // what the chimpanzee wears
    static constexpr int kAll = 9;                          // so many are there from the start

private:
    struct Tier { int number, of; bool full; };
    Node& n(int id) const { return Kit::of(root_, id); }
    const Prop* prop(int id) const { for (auto& p : props_) if (p.id == id) return &p; return nullptr; }
    bool all() const;
    int unlock(bool female, bool male);                     // -1: there is none left
    Tier tier(int stars) const;
    void bar(int stars);
    void fly(int from, int count);
    void gifts();                                           // the present beside the bar
    void update();                                          // UpdateState
    void icons();
    void part(int which);
    void states();
    void present();
    void wear(int id);
    void picture(Node& image, Node* holder, const Prop* p, const std::string& none = "");

    World& w_;
    Node& root_;
    std::vector<Prop> props_;
    std::vector<int> tiers_;
    std::vector<std::pair<Node*, int>> things_;             // the buttons that are seen
    int gift_ = -1, part_ = -1, shown_ = 0;
    enum { Closed, Opened, Moving } doing_ = Closed;
    char flying_ = 0, presents_ = 0;                        // owners of delayed calls
};

} // namespace chimparty
