// All assets in one file, made by byo-apk/n3ds.py: PLPK, the number of files, then the offset, the size and the name
// (ending with a zero byte) of each, sorted by name; then the data. The file stays open, so nothing is searched for on the card.
#pragma once
#include "../../core/assets.hpp"

#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace kip {

class PakFiles : public IFiles {
public:
    ~PakFiles() override { if (file_) fclose(file_); }
    bool open(const std::string& path) {
        file_ = fopen(path.c_str(), "rb");
        uint8_t head[8];
        if (!file_ || fread(head, 1, 8, file_) != 8 || memcmp(head, "PLPK", 4)) return false;
        const uint32_t count = number(head + 4);
        fseek(file_, 0, SEEK_END);
        const long size = ftell(file_);
        fseek(file_, 8, SEEK_SET);
        if (count > 4096 || size <= 0) return false;
        for (uint32_t i = 0; i < count; ++i) {
            uint8_t at[8];
            std::string name;
            if (fread(at, 1, 8, file_) != 8) return false;
            for (int c; (c = fgetc(file_)) > 0;) if (name.size() < 200) name += (char)c; else return false;
            const Place p{number(at), number(at + 4)};
            if (p.at > (uint32_t)size || p.size > (uint32_t)size - p.at) return false;       // cut short while it was copied
            places_[name] = p;
        }
        return count > 0;
    }
    bool read(const std::string& path, wire::Bytes& out) override {
        auto i = places_.find(path);
        if (i == places_.end()) return false;
        std::lock_guard<std::mutex> hold(lock_);
        out.resize(i->second.size);
        return fseek(file_, (long)i->second.at, SEEK_SET) == 0 && fread(out.data(), 1, out.size(), file_) == out.size();
    }
private:
    struct Place { uint32_t at, size; };
    static uint32_t number(const uint8_t* b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
    FILE* file_ = nullptr;
    std::unordered_map<std::string, Place> places_;
    std::mutex lock_;
};

} // namespace kip
