// A match, or the lesson that looks like one.
#pragma once
#include "frame.hpp"

namespace uno {

class Waiting;

class Match {
public:
    Match(World& w, Waiting& waiting, bool dropIn, bool lesson);
    ~Match();
    void heard(int id, const Data& d);
    bool begun() const;                                     // the console has started it: what covers it may go
    bool plays() const;                                     // nothing lies over the cards
private:
    struct Inside;
    std::unique_ptr<Inside> in_;
};

} // namespace uno
