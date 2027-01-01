#include "nrbf.hpp"

#include <cstring>
#include <map>

namespace uno {

const Data& Data::operator[](const char* name) const {
    static const Data none;
    for (auto& f : fields) if (f.first == name) return f.second;
    return none;
}

int Data::asInt(int usual) const {
    if (kind == Number) return (int)number;
    return kind == Object && fields.size() == 1 && fields[0].first == "value__" ? fields[0].second.asInt(usual) : usual;
}

std::vector<int> Data::ints() const {
    std::vector<int> v;
    if (items.empty()) for (char c : text) v.push_back((uint8_t)c);
    else for (auto& i : items) v.push_back(i.asInt());
    return v;
}

std::vector<std::pair<Data, Data>> Data::pairs() const {
    std::vector<std::pair<Data, Data>> v;
    const Data& table = (*this)["KeyValuePairs"].empty() ? (*this)["table"] : (*this)["KeyValuePairs"];
    if (table.kind == List) {                               // Dictionary, and SortedList of Mono
        const size_t used = (size_t)(*this)["inUse"].asInt((int)table.items.size());
        for (size_t i = 0; i < table.items.size() && i < used; ++i) v.push_back({table.items[i]["key"], table.items[i]["value"]});
        return v;
    }
    const Data &k = (*this)["keys"], &o = (*this)["values"];  // SortedList of .NET
    const size_t used = (size_t)(*this)["_size"].asInt((int)k.size());
    for (size_t i = 0; i < used && i < k.items.size() && i < o.items.size(); ++i) v.push_back({k.items[i], o.items[i]});
    return v;
}

namespace {

enum Record { Header, ClassWithId, SystemMembers, Members, SystemTyped, Typed, String, AnyArray, Boxed, Reference, NullOne, End, LibraryName, Nulls256, Nulls, PrimitiveArray, ObjectArray, StringArray };

struct Shape { std::string type; std::vector<std::string> names; std::vector<uint8_t> kinds, codes; };

class Reader {
public:
    Reader(const uint8_t* d, size_t n) : p_(d), end_(d + n) {}

    bool all(Data& out) {
        if (u8() != Header) return false;
        const int root = i32();
        i32(); i32(); i32();
        Data first;
        while (ok_ && p_ < end_ && *p_ != End) { int nulls = 0; record(first, nulls); }
        if (!ok_ || !known_.count(root)) return false;
        int depth = 0, made = 0;
        out = built(known_[root], depth, made);
        return true;
    }

private:
    uint8_t u8() { if (p_ >= end_) { ok_ = false; return 0; } return *p_++; }
    template <class T> T raw() { T v{}; if ((size_t)(end_ - p_) < sizeof v) { ok_ = false; return v; } std::memcpy(&v, p_, sizeof v); p_ += sizeof v; return v; }
    int32_t i32() { return raw<int32_t>(); }
    std::string str() {
        uint32_t n = 0;
        for (int shift = 0; shift < 35; shift += 7) { const uint8_t b = u8(); n |= (uint32_t)(b & 127) << shift; if (!(b & 128)) break; }
        if (!ok_ || (size_t)(end_ - p_) < n) { ok_ = false; return {}; }
        std::string s((const char*)p_, n);
        p_ += n;
        return s;
    }
    Data primitive(uint8_t code) {
        Data d;
        d.kind = Data::Number; d.code = (Data::Code)code;
        switch (code) {
            case 1: case 2: d.number = u8(); break;
            case 3: { uint8_t c = u8(); for (int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; more; --more) u8(); d.number = c; break; }
            case 5: d.kind = Data::Text; d.text = str(); break;
            case 6: d.number = raw<double>(); break;
            case 7: d.number = raw<int16_t>(); break;
            case 8: d.number = raw<int32_t>(); break;
            case 9: case 12: case 13: d.number = (double)raw<int64_t>(); break;
            case 10: d.number = (int8_t)u8(); break;
            case 11: d.number = raw<float>(); break;
            case 14: d.number = raw<uint16_t>(); break;
            case 15: d.number = raw<uint32_t>(); break;
            case 16: d.number = (double)raw<uint64_t>(); break;
            case 18: d.kind = Data::Text; d.text = str(); break;
            default: ok_ = false;
        }
        return d;
    }
    void extra(uint8_t kind, uint8_t& code) {
        if (kind == 0 || kind == 7) code = u8();
        else if (kind == 3) str();
        else if (kind == 4) { str(); i32(); }
    }
    Shape shape(bool typed, bool library) {
        Shape s;
        s.type = str();
        const int n = i32();
        if (n < 0 || n > end_ - p_) { ok_ = false; return s; }
        for (int i = 0; i < n; ++i) { std::string f = str(); const size_t plus = f.rfind('+'); s.names.push_back(plus == std::string::npos ? f : f.substr(plus + 1)); }
        s.kinds.assign((size_t)n, 2); s.codes.assign((size_t)n, 0);
        if (typed) {
            for (auto& k : s.kinds) k = u8();
            for (size_t i = 0; i < s.kinds.size(); ++i) extra(s.kinds[i], s.codes[i]);
        }
        if (library) i32();
        return s;
    }
    // Something that refers to another object holds its number until everything is read.
    static Data link(int id) { Data d; d.type = "@"; d.number = id; return d; }
    Data keep(int id, Data d) { known_[id] = std::move(d); return link(id); }

    Data object(int id, const Shape& s) {
        shapes_[id] = s;
        Data d = Data::object(s.type);
        for (size_t i = 0; i < s.names.size() && ok_; ++i) d.fields.push_back({s.names[i], value(s.kinds[i], s.codes[i])});
        return keep(id, std::move(d));
    }
    Data value(uint8_t kind, uint8_t code) {
        if (kind == 0) return primitive(code);
        Data d;
        int nulls = 0;
        while (ok_ && !record(d, nulls)) {}
        return d;
    }
    void values(Data& d, size_t n, uint8_t kind, uint8_t code) {
        if (kind == 0) {
            d.code = (Data::Code)code;
            if (code <= 2) { if ((size_t)(end_ - p_) < n) { ok_ = false; return; } d.text.assign((const char*)p_, n); p_ += n; return; }
            if (n > (size_t)(end_ - p_)) { ok_ = false; return; }
            for (size_t i = 0; i < n && ok_; ++i) d.items.push_back(primitive(code));
            return;
        }
        while (ok_ && d.items.size() < n) {
            Data v;
            int nulls = 0;
            if (!record(v, nulls)) continue;
            if (nulls > 1) { if ((size_t)nulls > n - d.items.size()) { ok_ = false; return; } d.items.resize(d.items.size() + (size_t)nulls); }
            else d.items.push_back(std::move(v));
        }
    }
    Data array(int id, size_t n, uint8_t kind, uint8_t code) {
        Data d;
        d.kind = Data::List; d.array = true;
        if (n > kMost) { ok_ = false; return d; }
        values(d, n, kind, code);
        return keep(id, std::move(d));
    }

    // Reads one record; false when it is not a value.
    bool record(Data& out, int& nulls) {
        if (++depth_ > 200) { ok_ = false; --depth_; return true; }
        const bool is = one(out, nulls);
        --depth_;
        return is;
    }
    bool one(Data& out, int& nulls) {
        const uint8_t what = u8();
        nulls = 1;
        switch (what) {
            case ClassWithId: { const int id = i32(), like = i32(); auto s = shapes_.find(like); if (s == shapes_.end()) { ok_ = false; return true; } const Shape copy = s->second; out = object(id, copy); return true; }
            case SystemMembers: case Members: case SystemTyped: case Typed: {
                const int id = i32();
                const Shape s = shape(what >= SystemTyped, what == Members || what == Typed);
                if (ok_) out = object(id, s);
                return true;
            }
            case String: { const int id = i32(); out = keep(id, Data(str())); return true; }
            case AnyArray: {
                const int id = i32();
                const uint8_t way = u8();
                const int ranks = i32();
                size_t n = 1;
                if (ranks < 1 || ranks > 32) { ok_ = false; return true; }
                for (int i = 0; i < ranks; ++i) { const int size = i32(); if (size < 0 || (n *= (size_t)size) > kMost) { ok_ = false; return true; } }
                if (way >= 3) for (int i = 0; i < ranks; ++i) i32();
                const uint8_t kind = u8();
                uint8_t code = 0;
                extra(kind, code);
                out = array(id, n, kind, code);
                return true;
            }
            case Boxed: out = primitive(u8()); return true;
            case Reference: out = link(i32()); return true;
            case NullOne: out = {}; return true;
            case Nulls256: out = {}; nulls = u8(); return true;
            case Nulls: out = {}; nulls = i32(); if (nulls < 0) ok_ = false; return true;
            case LibraryName: i32(); str(); return false;
            case PrimitiveArray: { const int id = i32(), n = i32(); const uint8_t code = u8(); out = array(id, (size_t)std::max(0, n), 0, code); return true; }
            case ObjectArray: case StringArray: { const int id = i32(), n = i32(); out = array(id, (size_t)std::max(0, n), 2, 0); out.texts = what == StringArray; return true; }
            default: ok_ = false; return true;
        }
    }

    // The value with everything it refers to; a List<> becomes a list.
    Data built(const Data& d, int& depth, int& made) {
        if (++made > 300000 || depth > 60) return {};
        ++depth;
        Data r;
        if (d.type == "@") { auto k = known_.find((int)d.number); if (k != known_.end()) r = built(k->second, depth, made); }
        else if (d.kind == Data::Object) {
            const Data *items = nullptr, *size = nullptr;
            for (auto& f : d.fields) { if (f.first == "_items") items = &f.second; if (f.first == "_size") size = &f.second; }
            if (items && size) {
                r = built(*items, depth, made);
                r.kind = Data::List; r.array = false;
                const size_t n = (size_t)std::max(0, size->asInt());
                if (r.items.size() > n) r.items.resize(n);
                if (r.text.size() > n) r.text.resize(n);
            } else { r = Data::object(d.type); for (auto& f : d.fields) r.fields.push_back({f.first, built(f.second, depth, made)}); }
        } else if (d.kind == Data::List && !d.items.empty() && d.items[0].kind != Data::Number) {
            r.kind = Data::List; r.array = d.array;
            r.items.reserve(d.items.size());
            for (auto& i : d.items) r.items.push_back(built(i, depth, made));
        } else r = d;
        --depth;
        return r;
    }

    static constexpr size_t kMost = 8u << 20;
    const uint8_t *p_, *end_;
    bool ok_ = true;
    int depth_ = 0;
    std::map<int, Data> known_;
    std::map<int, Shape> shapes_;
};

class Writer {
public:
    std::vector<uint8_t> out;

    void all(const Data& root) {
        out.push_back(Header); i32(1); i32(-1); i32(1); i32(0);
        out.push_back(LibraryName); i32(kLibrary); str("Assembly-CSharp, Version=0.0.0.0, Culture=neutral, PublicKeyToken=null");
        next_ = 3;
        object(root, 1);
        while (!later_.empty()) { std::vector<std::pair<int, const Data*>> now; now.swap(later_); for (auto& l : now) whole(*l.second, l.first); }
        out.push_back(End);
    }

private:
    static constexpr int kLibrary = 2;
    template <class T> void raw(T v) { const size_t at = out.size(); out.resize(at + sizeof v); std::memcpy(out.data() + at, &v, sizeof v); }
    void i32(int v) { raw((int32_t)v); }
    void str(const std::string& s) { size_t n = s.size(); while (n >= 128) { out.push_back((uint8_t)(n & 127) | 128); n >>= 7; } out.push_back((uint8_t)n); out.insert(out.end(), s.begin(), s.end()); }
    void primitive(Data::Code c, double v) {
        switch (c) {
            case Data::Bool: case Data::Byte: out.push_back((uint8_t)v); break;
            case Data::Double: raw(v); break;
            case Data::Short: raw((int16_t)v); break;
            case Data::UShort: raw((uint16_t)v); break;
            case Data::Int: raw((int32_t)v); break;
            case Data::UInt: raw((uint32_t)v); break;
            case Data::Long: raw((int64_t)v); break;
            case Data::ULong: raw((uint64_t)v); break;
            case Data::Float: raw((float)v); break;
        }
    }
    static bool choice(const Data& d) { return d.kind == Data::Object && d.fields.size() == 1 && d.fields[0].first == "value__"; }
    static std::string name(Data::Code c) {
        switch (c) { case Data::Bool: return "System.Boolean"; case Data::Byte: return "System.Byte"; case Data::UShort: return "System.UInt16"; case Data::Float: return "System.Single"; case Data::Double: return "System.Double"; default: return "System.Int32"; }
    }
    static std::string holds(const Data& d) {
        static const std::string system = ", mscorlib, Version=2.0.0.0, Culture=neutral, PublicKeyToken=b77a5c561934e089";
        return "System.Collections.Generic.List`1[[" + (!d.type.empty() ? d.type + ", Assembly-CSharp, Version=0.0.0.0, Culture=neutral, PublicKeyToken=null" : (d.texts ? std::string("System.String") : name(d.code)) + system) + "]]";
    }
    void declare(const Data& d) {                           // the kind of a field
        switch (d.kind) {
            case Data::Number: out.push_back(0); break;
            case Data::Text: out.push_back(1); break;
            case Data::List: out.push_back(d.array ? (d.type.empty() ? 7 : 4) : 3); break;
            case Data::Object: out.push_back(4); break;
            default: out.push_back(2);
        }
    }
    void describe(const Data& d) {
        switch (d.kind) {
            case Data::Number: out.push_back(d.code); break;
            case Data::List: if (!d.array) str(holds(d)); else if (d.type.empty()) out.push_back(d.code); else { str(d.type + "[]"); i32(kLibrary); } break;
            case Data::Object: str(d.type); i32(kLibrary); break;
            default: break;
        }
    }
    void value(const Data& d) {
        if (d.kind == Data::Number) { primitive(d.code, d.number); return; }
        if (d.kind == Data::Null) { out.push_back(NullOne); return; }
        if (d.kind == Data::Text) { const int id = next_++; out.push_back(String); i32(id); str(d.text); return; }
        if (choice(d)) { object(d, -next_++); return; }
        const int id = next_++;
        out.push_back(Reference); i32(id);
        later_.push_back({id, &d});
    }
    void object(const Data& d, int id) {
        // An object of a type that was there before only names it.
        auto known = shapes_.find(d.type);
        if (known != shapes_.end()) { out.push_back(ClassWithId); i32(id); i32(known->second); for (auto& f : d.fields) value(f.second); return; }
        bool again = true;                                  // the kinds of its fields are always the same only without empty ones
        for (auto& f : d.fields) if (f.second.kind == Data::Null) again = false;
        if (again) shapes_[d.type] = id;
        out.push_back(Typed); i32(id); str(d.type); i32((int)d.fields.size());
        for (auto& f : d.fields) str(f.first);
        for (auto& f : d.fields) declare(boxed(d, f.second));
        for (auto& f : d.fields) describe(boxed(d, f.second));
        i32(kLibrary);
        for (auto& f : d.fields) {
            if (&boxed(d, f.second) != &f.second && f.second.kind == Data::Number) { out.push_back(Boxed); out.push_back(f.second.code); primitive(f.second.code, f.second.number); }
            else value(f.second);
        }
    }
    // The body of a message is an "object": nothing is said about it before.
    static const Data& boxed(const Data& owner, const Data& f) { static const Data any; return owner.type == "UNOPlayLink.MessageHead" && &f == &owner.fields.back().second ? any : f; }
    void whole(const Data& d, int id) {
        if (d.kind == Data::Object) { object(d, id); return; }
        const size_t n = d.size();
        if (d.array) { array(d, id, n); return; }
        out.push_back(SystemTyped); i32(id); str(holds(d)); i32(3); str("_items"); str("_size"); str("_version");
        if (!d.type.empty()) out.push_back(4); else out.push_back(d.texts ? 6 : 7);
        out.push_back(0); out.push_back(0);
        if (!d.type.empty()) { str(d.type + "[]"); i32(kLibrary); } else if (!d.texts) out.push_back(d.code);
        out.push_back(Data::Int); out.push_back(Data::Int);
        const int items = next_++;
        out.push_back(Reference); i32(items); i32((int)n); i32((int)n);
        array(d, items, n);
    }
    void array(const Data& d, int id, size_t n) {
        if (!d.type.empty()) { out.push_back(AnyArray); i32(id); out.push_back(0); i32(1); i32((int)n); out.push_back(4); str(d.type); i32(kLibrary); for (auto& i : d.items) value(i); return; }
        if (d.texts) { out.push_back(StringArray); i32(id); i32((int)n); for (auto& i : d.items) value(i); return; }
        out.push_back(PrimitiveArray); i32(id); i32((int)n); out.push_back(d.code);
        if (d.items.empty()) out.insert(out.end(), d.text.begin(), d.text.end());
        else for (auto& i : d.items) primitive(d.code, i.number);
    }

    int next_ = 3;
    std::map<std::string, int> shapes_;
    std::vector<std::pair<int, const Data*>> later_;
};

} // namespace

bool readObject(const uint8_t* data, size_t size, Data& out) { return Reader(data, size).all(out); }
std::vector<uint8_t> writeObject(const Data& object) { Writer w; w.all(object); return std::move(w.out); }

} // namespace uno
