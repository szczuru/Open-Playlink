// A Melbit on the phone: dressed as its DNA says (ProceduralBase), with the movements, faces and sounds of its animator.
#pragma once
#include "figure.hpp"
#include "kit.hpp"

namespace melbits {

class Melbit {
public:
    enum State { Idle, Thanks, Dance, Appear };
    Melbit(Kit& kit, const Models& models) : kit_(kit), models_(models) {}

    bool dress(const Dna& dna);                             // false: of parts that the files do not have
    const Dna& dna() const { return dna_; }
    void wear(uint32_t prop);                               // takes off what does not go with it
    void strip(int type);
    bool suits(uint32_t prop) const;                        // some glasses do not fit some faces

    void appear() { enter(Appear, 0); }
    void thanks() { enter(Thanks, 0.1f); }
    void dance(bool on);
    bool dancing() const { return dance_; }
    void tick(float dt);
    void draw(const Eye& eye, const Lamp& lamp, const playlink::Rect& view);

    V3 place{0, 0.8f, 1.17f};
    Turn turn;

private:
    void enter(State s, float blend);
    void build();
    void tint(Thing& t, int body);
    Kit& kit_;
    const Models& models_;
    Dna dna_;
    std::unique_ptr<Figure> figure_;
    int shape_ = 0;
    State state_ = Idle;
    bool dance_ = false;
    float face_ = 0;
    struct Heard { std::string name; double when; };
    std::vector<Heard> heard_;
};

} // namespace melbits
