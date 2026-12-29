#pragma once
#include "../../core/assets.hpp"

#include <cstdio>

namespace kip {

class StdioFiles : public IFiles {
public:
    explicit StdioFiles(std::string root) : root_(std::move(root)) {}
    bool read(const std::string& path, wire::Bytes& out) override {
        FILE* f = fopen((root_ + path).c_str(), "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        bool ok = n >= 0 && n <= 64 * 1024 * 1024;
        if (ok) { out.resize(n); ok = fread(out.data(), 1, n, f) == (size_t)n; }
        fclose(f);
        return ok;
    }
private:
    std::string root_;
};

} // namespace kip
