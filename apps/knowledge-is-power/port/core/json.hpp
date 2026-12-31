// Small JSON value, parser and writer. No exceptions; malformed input yields Null.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace kip {

class Json {
public:
    enum Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool v) : type_(Bool), num_(v) {}
    Json(int v) : type_(Number), num_(v) {}
    Json(double v) : type_(Number), num_(v) {}
    Json(float v) : type_(Number), num_(v), single_(true) {}
    Json(const char* v) : type_(String), str_(v) {}
    Json(std::string v) : type_(String), str_(std::move(v)) {}

    static Json array() { Json j; j.type_ = Array; return j; }
    static Json object() { Json j; j.type_ = Object; return j; }
    static Json parse(const char* text, size_t size);
    static Json parse(const std::string& s) { return parse(s.data(), s.size()); }

    Json& set(std::string key, Json v) { obj_.emplace_back(std::move(key), std::move(v)); return *this; }
    void push(Json v) { arr_.push_back(std::move(v)); }

    Type type() const { return type_; }
    bool isObject() const { return type_ == Object; }
    bool isNull() const { return type_ == Null; }
    const Json& operator[](const char* key) const;   // Null when absent
    const std::vector<Json>& items() const { return arr_; }
    const std::vector<std::pair<std::string, Json>>& members() const { return obj_; }

    int asInt(int fallback = 0) const;
    float asFloat(float fallback = 0) const { return type_ == Number ? (float)num_ : fallback; }
    double asDouble(double fallback = 0) const { return type_ == Number ? num_ : fallback; }
    bool asBool() const { return (type_ == Bool || type_ == Number) && num_ != 0; }
    const std::string& asString() const { return str_; }

    std::string dump() const;

private:
    void write(std::string& out) const;
    Type type_ = Null;
    double num_ = 0;
    bool single_ = false;
    std::string str_;
    std::vector<Json> arr_;
    std::vector<std::pair<std::string, Json>> obj_;
    friend struct JsonParser;
};

void appendUtf8(std::string& out, unsigned codepoint);

} // namespace kip
