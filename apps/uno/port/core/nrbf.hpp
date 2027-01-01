// The binary format of .NET objects (MS-NRBF), which the phone and the PS4 send to each other.
// Reads every record that the game can write (.NET and Mono shape some collections differently) and writes what the phone sends.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace uno {

// A value of .NET: a number, a text, a list, or an object with named fields.
struct Data {
    enum Kind : uint8_t { Null, Number, Text, List, Object } kind = Null;
    enum Code : uint8_t { Bool = 1, Byte = 2, Double = 6, Short = 7, Int = 8, Long = 9, Float = 11, UShort = 14, UInt = 15, ULong = 16 };
    Code code = Int;                                        // of a number, or of a list of numbers
    double number = 0;
    std::string text;                                       // of a text; of a list of bytes: the bytes
    std::string type;                                       // of an object; of a list: what it holds (empty: numbers or texts)
    bool texts = false, array = false;                      // a list of texts; an array and not a List<>
    std::vector<Data> items;
    std::vector<std::pair<std::string, Data>> fields;

    Data() = default;
    Data(bool v) : kind(Number), code(Bool), number(v) {}
    Data(int v) : kind(Number), number(v) {}
    Data(double v) : kind(Number), code(Double), number(v) {}
    Data(Code c, double v) : kind(Number), code(c), number(v) {}
    Data(const std::string& s) : kind(Text), text(s) {}
    Data(const char* s) : kind(Text), text(s) {}
    static Data byte(int v) { return {Byte, (double)v}; }
    static Data real(float v) { return {Float, v}; }
    static Data object(const std::string& type) { Data d; d.kind = Object; d.type = type; return d; }
    static Data choice(const std::string& type, int v) { Data d = object(type); d.add("value__", v); return d; }   // an enum
    static Data bytes(const std::vector<int>& v) { Data d; d.kind = List; d.code = Byte; for (int b : v) d.text += (char)b; return d; }
    static Data list(const std::string& type) { Data d; d.kind = List; d.type = type; return d; }
    Data& add(const std::string& name, Data v) { fields.push_back({name, std::move(v)}); return *this; }

    bool empty() const { return kind == Null; }
    size_t size() const { return kind == List ? (items.empty() ? text.size() : items.size()) : 0; }
    const Data& operator[](const char* name) const;         // a field; nothing when it is missing
    int asInt(int usual = 0) const;                         // an enum too
    float asFloat(float usual = 0) const { return kind == Number ? (float)number : usual; }
    bool asBool(bool usual = false) const { return kind == Number ? number != 0 : usual; }
    const std::string& asText() const { static const std::string none; return kind == Text ? text : none; }
    std::vector<int> ints() const;                          // a list of numbers
    std::vector<std::pair<Data, Data>> pairs() const;       // a dictionary or a sorted list
};

bool readObject(const uint8_t* data, size_t size, Data& out);
std::vector<uint8_t> writeObject(const Data& object);       // types are of Assembly-CSharp; lists are List<>

} // namespace uno
