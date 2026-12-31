// The choice of a Melbit and its wardrobe (ClientMelbitSelector).
#pragma once
#include "melbit.hpp"
#include "world.hpp"

namespace melbits {

class Selector {
public:
    enum Id { Screen = 358 };
    explicit Selector(World& w);
    void open(bool ready, bool master, const std::vector<uint32_t>& unlocked);       // ShowMelbitSelector
    void opened();                                          // the screen is seen again
    void skin(const Dna& dna, int melbit);                  // the PS4 has sent one
    void reset();                                           // a game has begun or the connection is gone
    void next(bool right);
    void tick(float dt);
    void draw();
    // Buttons of a console.
    void turn(float x, float y, float dt);
    void zoom(float by);
    bool wardrobe() const { return world_.kit.on(381); }
    void dance() { if (melbit_) melbit_->dance(!melbit_->dancing()); }
    void section(int by);
    bool shown() const { return world_.kit.on(Screen); }

private:
    struct Item { Node* node; uint32_t prop; };
    void menu(int canvas);
    void lists();
    void list(int id, const std::vector<uint32_t>& props, int erase);
    void set(int id);                                       // one of the three sections
    void wear(uint32_t prop);
    void changed();
    void camera(bool usual);
    void depart(bool right, bool ask);
    const std::vector<uint32_t>& props(int id) const { return id == 387 ? head_ : id == 386 ? face_ : body_; }
    float angle() const;

    World& world_;
    Sparks sparks_;
    std::unique_ptr<Melbit> melbit_;
    int number_ = -1;                                       // numMelbitSelected
    std::vector<uint32_t> unlocked_, head_, face_, body_;
    std::map<int, std::vector<Item>> items_;
    bool sending_ = false, coming_ = false, chosen_ = false, thanks_ = false, burst_ = false;
    float still_ = 0, move_ = 0, away_ = 0, force_ = 0, forceUp_ = 0, scroll_ = 0, zoom_ = 0, view_ = 0, tapTime_ = 0, apart_ = 0;
    V3 from_;
    int taps_ = 0;
    bool usual_ = true;                                     // where the camera goes
    std::map<int, Vec> seen_;                               // the fingers of the last picture
};

} // namespace melbits
