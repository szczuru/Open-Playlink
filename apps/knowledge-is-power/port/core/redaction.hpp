// Letters eaten by the Nibblers power play (PartyGameConceal*RedactionHelper).
#pragma once
#include <string>
#include <vector>

namespace kip {

// UnityEngine.Random: xorshift128 seeded with the MT19937 initialiser.
class UnityRandom {
public:
    explicit UnityRandom(int seed);
    int range(int min, int max);        // [min, max)
private:
    unsigned next();
    unsigned s_[4];
};

// For every answer: indices of removed characters, counted without whitespace.
std::vector<std::vector<int>> redactAnswers(const std::vector<std::string>& answers, int correct, int plays);

} // namespace kip
