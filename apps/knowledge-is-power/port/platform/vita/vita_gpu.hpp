// The graphics chip of the Vita for GpuCanvas, through vita2d: its built-in shaders do everything that is needed,
// so the player does not have to install the shader compiler of the system (libshacccg.suprx).
#pragma once
#include "../common/gpu.hpp"

#include <cstring>
#include <map>
#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <unordered_map>
#include <vita2d.h>

class VitaGpu : public kip::Gpu {
public:
    // One block of video memory for all pictures: the system gives out nothing smaller than 256 KB.
    // `more` bytes of the ordinary memory help when that one is full; without them there is just less room.
    bool start(unsigned more = 0) {
        for (size_ = 72u << 20; size_ >= 16u << 20; size_ -= 8u << 20) {
            block_ = sceKernelAllocMemBlock("kip_pictures", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, size_, nullptr);
            if (block_ < 0) continue;
            if (sceKernelGetMemBlockBase(block_, &base_) >= 0 && sceGxmMapMemory(base_, size_, SCE_GXM_MEMORY_ATTRIB_READ) >= 0) {
                holes_ = {{0, size_}};
                if (more) extend(more);
                return true;
            }
            sceKernelFreeMemBlock(block_);
        }
        size_ = 0;
        return false;
    }
    size_t size() const { return size_ + more_; }
    // The chip works on the last picture while the program goes on; it is waited for before anything that it reads changes.
    void drawn() { busy_ = true; }
    void settle() { if (busy_) vita2d_wait_rendering_done(); busy_ = false; }
    float top = 0;              // rows above the canvas

    int create(int w, int h, const uint32_t* px, int stride) override {
        const unsigned bytes = room(w, h);
        for (auto i = holes_.begin(); i != holes_.end(); ++i) {
            if (i->second < bytes) continue;
            const unsigned at = i->first, left = i->second - bytes;
            holes_.erase(i);
            if (left) holes_[at + bytes] = left;
            Picture p{};
            p.at = at; p.w = w; p.h = h;
            if (sceGxmTextureInitLinear(&p.texture.gxm_tex, pixels(p), SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, w, h, 0) < 0) { give(at, bytes); return 0; }
            vita2d_texture_set_filters(&p.texture, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
            sceGxmTextureSetUAddrMode(&p.texture.gxm_tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
            sceGxmTextureSetVAddrMode(&p.texture.gxm_tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
            pictures_[++last_] = p;
            update(last_, 0, 0, w, h, px, stride);
            return last_;
        }
        return 0;
    }
    void update(int id, int x, int y, int w, int h, const uint32_t* px, int stride) override {
        settle();
        const Picture& p = pictures_[id];
        uint32_t* to = pixels(p) + (size_t)y * wide(p.w) + x;
        for (int j = 0; j < h; ++j) memcpy(to + (size_t)j * wide(p.w), px + (size_t)j * stride, (size_t)w * 4);
    }
    void release(int id) override {
        auto i = pictures_.find(id);
        if (i == pictures_.end()) return;
        settle();
        give(i->second.at, room(i->second.w, i->second.h));
        pictures_.erase(i);
    }
    void triangles(int id, const Vertex* v, int count, uint32_t tint, bool light) override {
        auto i = pictures_.find(id);
        const unsigned bytes = (unsigned)count * sizeof(vita2d_texture_vertex);
        // vita2d also takes the colour of every call from this memory and does not check whether any is left.
        if (i == pictures_.end() || vita2d_pool_free_space() < bytes + 4096) return;
        auto* to = static_cast<vita2d_texture_vertex*>(vita2d_pool_memalign(bytes, 16));
        if (!to) return;
        for (int k = 0; k < count; ++k) to[k] = {v[k].x, v[k].y + top, 0.5f, v[k].u, v[k].v};
        if (light) vita2d_set_blend_mode_add(1);
        vita2d_draw_array_textured(&i->second.texture, SCE_GXM_PRIMITIVE_TRIANGLES, to, (size_t)count, tint);
        if (light) vita2d_set_blend_mode_add(0);
    }

private:
    struct Picture { vita2d_texture texture; unsigned at; int w, h; };
    static int wide(int w) { return (w + 7) & ~7; }         // the chip reads rows of whole groups of eight
    static unsigned room(int w, int h) { return ((unsigned)(wide(w) * h) * 4 + 255) & ~255u; }
    uint32_t* pixels(const Picture& p) const { return reinterpret_cast<uint32_t*>(p.at < kMore ? static_cast<uint8_t*>(base_) + p.at : static_cast<uint8_t*>(moreBase_) + (p.at - kMore)); }
    void extend(unsigned bytes) {
        const SceUID block = sceKernelAllocMemBlock("more_pictures", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, bytes, nullptr);
        if (block < 0) return;
        if (sceKernelGetMemBlockBase(block, &moreBase_) >= 0 && sceGxmMapMemory(moreBase_, bytes, SCE_GXM_MEMORY_ATTRIB_READ) >= 0) { holes_[kMore] = more_ = bytes; return; }
        sceKernelFreeMemBlock(block);
    }
    void give(unsigned at, unsigned bytes) {
        auto next = holes_.lower_bound(at);
        if (next != holes_.end() && at + bytes == next->first) { bytes += next->second; next = holes_.erase(next); }
        if (next != holes_.begin()) {
            auto before = std::prev(next);
            if (before->first + before->second == at) { before->second += bytes; return; }
        }
        holes_[at] = bytes;
    }

    SceUID block_ = -1;
    void* base_ = nullptr;
    unsigned size_ = 0;
    static constexpr unsigned kMore = 1u << 30; // where the places of the second block begin: far from the first, which is filled before it
    void* moreBase_ = nullptr;
    unsigned more_ = 0;
    bool busy_ = false;
    std::map<unsigned, unsigned> holes_;        // free places: start and length
    std::unordered_map<int, Picture> pictures_;
    int last_ = 0;
};
