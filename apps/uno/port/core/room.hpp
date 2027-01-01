// The room before a match, on one console or in the network, and what is seen while a match or the menu loads.
#pragma once
#include "frame.hpp"

namespace uno {

class Room {
public:
    Room(World& w, Waiting& waiting, int seconds, const Data* online);
    ~Room();
    void heard(int id, const Data& d);
private:
    struct Seat { int uid = -1; std::string name; bool host = false, self = false, ready = false, taken = false; };
    struct Place { V3 p; Quat q; float s = 1; };
    void seats(const Data* online);
    void deal();
    void stand(int i, bool comes);
    void leaves(int i);
    void settle();
    void buttons();
    void press(Frame::Kind k);
    void back();
    void count(int seconds);
    void rules();
    Place usual(int i) const;
    Place chosen(int i) const;

    World& w_;
    Waiting& waiting_;
    Layer* l_;
    std::unique_ptr<Frame> frame_;
    std::unique_ptr<Headline> line_;
    Node *holder_, *count_, *items_[4] = {}, *shadow_[4] = {};
    Seat seat_[4];
    Place start_;
    bool online_, created_ = true, open_ = true, dealt_ = false, counting_ = false, wide_ = false;
    int mine_ = 0;
};

// A deck that turns, the rules and a hint.
class Loading {
public:
    Loading(World& w, bool match, std::function<void()> then);
    ~Loading();
    void hint();
private:
    World& w_;
    Layer* l_;
    Node* deck_;
    float turned_ = 0;
};

} // namespace uno
