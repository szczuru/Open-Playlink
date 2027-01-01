#include "n3ds_gpu.hpp"

#include "shader_shbin.h"

#include <algorithm>

static constexpr uint32_t kToScreen = GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8)
    | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);

bool N3dsGpu::start(size_t pictures) {
    room_ = pictures;
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    gfxSetScreenFormat(GFX_TOP, GSP_BGR8_OES);      // the text console had set its own
    gfxSetDoubleBuffering(GFX_TOP, true);
    const gfxScreen_t screens[3] = {GFX_TOP, GFX_BOTTOM, GFX_TOP};
    for (int i = 0; i < 3; ++i) {
        targets_[i] = C3D_RenderTargetCreate(kHigh, i == 1 ? kBottom : kTop, GPU_RB_RGBA8, C3D_DEPTHTYPE(-1));
        if (!targets_[i]) return false;
        C3D_RenderTargetSetOutput(targets_[i], screens[i], i == 2 ? GFX_RIGHT : GFX_LEFT, kToScreen);
    }
    for (Vertex*& c : corners_) if (!(c = (Vertex*)linearAlloc(kCorners * sizeof(Vertex)))) return false;

    code_ = DVLB_ParseFile((u32*)shader_shbin, shader_shbin_size);
    shaderProgramInit(&program_);
    shaderProgramSetVsh(&program_, &code_->DVLE[0]);
    C3D_BindProgram(&program_);
    projection_ = shaderInstanceGetUniformLocation(program_.vertexShader, "projection");
    C3D_AttrInfo* attributes = C3D_GetAttrInfo();
    AttrInfo_Init(attributes);
    AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 2);
    AttrInfo_AddLoader(attributes, 1, GPU_FLOAT, 2);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_CONSTANT);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(true, GPU_GREATER, 0);        // clear pixels cost no blending
    return true;
}

void N3dsGpu::settle() {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);         // waits until the chip has drawn the last frame; this one stays empty
    C3D_FrameEnd(0);
    for (C3D_Tex& t : old_) C3D_TexDelete(&t);
    old_.clear();
}

void N3dsGpu::stop() {
    settle();
    for (auto& p : pictures_) C3D_TexDelete(&p.second.tex);
    pictures_.clear();
    shaderProgramFree(&program_);
    DVLB_Free(code_);
    for (Vertex* c : corners_) linearFree(c);
    C3D_Fini();
}

static int power(int size) {
    int p = 8;
    while (p < size) p *= 2;
    return p;
}

int N3dsGpu::create(int w, int h, const uint32_t* px, int stride) {
    const int W = power(w), H = power(h);
    const size_t bytes = (size_t)W * H * 4;
    if (w > kLargest || h > kLargest || taken_ + bytes > room_) return 0;
    Picture p{};
    if (!C3D_TexInit(&p.tex, (u16)W, (u16)H, GPU_RGBA8)) {
        // What waits to be thrown away may be enough. The chip has to finish the last frame first.
        if (old_.empty()) return 0;
        settle();
        if (!C3D_TexInit(&p.tex, (u16)W, (u16)H, GPU_RGBA8)) return 0;
    }
    C3D_TexSetFilter(&p.tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&p.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    p.w = w; p.h = h;
    taken_ += bytes;
    Picture& kept = pictures_[++last_] = p;
    put(kept, 0, 0, w, h, px, stride);
    return last_;
}

// Pixels lie in groups of 8x8, and inside of them along a curve in the shape of a Z. Beyond the right and the lower
// edge the last ones are repeated once, since smooth sampling looks at the neighbours.
void N3dsGpu::put(Picture& p, int x, int y, int w, int h, const uint32_t* px, int stride) {
    static uint8_t order[8][8];
    if (!order[7][7])
        for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i)
            order[j][i] = (uint8_t)((i & 1) | (j & 1) << 1 | (i & 2) << 1 | (j & 2) << 2 | (i & 4) << 2 | (j & 4) << 3);
    const int W = p.tex.width, x1 = x + w == p.w ? std::min(W, x + w + 1) : x + w, y1 = y + h == p.h ? std::min<int>(p.tex.height, y + h + 1) : y + h;
    uint32_t* to = (uint32_t*)p.tex.data;
    for (int j = y; j < y1; ++j) {
        const uint32_t* from = px + (size_t)std::min(j - y, h - 1) * stride;
        uint32_t* row = to + (size_t)(j / 8) * W * 8;
        const uint8_t* place = order[j & 7];
        for (int i = x; i < x1; ++i) row[(i & ~7) * 8 + place[i & 7]] = __builtin_bswap32(from[std::min(i - x, w - 1)]);
    }
    const int top = y / 8, rows = (y1 + 7) / 8 - top;
    GSPGPU_FlushDataCache(to + (size_t)top * W * 8, (size_t)rows * W * 32);
}

void N3dsGpu::update(int id, int x, int y, int w, int h, const uint32_t* px, int stride) {
    auto i = pictures_.find(id);
    if (i != pictures_.end()) put(i->second, x, y, w, h, px, stride);
}

void N3dsGpu::release(int id) {
    auto i = pictures_.find(id);
    if (i == pictures_.end()) return;
    taken_ -= (size_t)i->second.tex.width * i->second.tex.height * 4;
    old_.push_back(i->second.tex);
    pictures_.erase(i);
}

void N3dsGpu::triangles(int id, const Vertex* v, int count, uint32_t tint, bool light) {
    auto i = pictures_.find(id);
    if (i == pictures_.end() || used_ + count > kCorners) return;
    const Picture& p = i->second;
    const float ku = (float)p.w / p.tex.width, kv = (float)p.h / p.tex.height;
    Vertex* to = corners_[turn_] + used_;
    for (int k = 0; k < count; ++k) to[k] = {v[k].x, v[k].y, v[k].u * ku, 1 - v[k].v * kv};
    lists_[now_].push_back({p.tex, used_, count, tint, light, p.h == 8 && p.w == kLargest});     // the stripes of the rays
    used_ += count;
}

void N3dsGpu::play(C3D_RenderTarget* target, const std::vector<Draw>& list, int width, float shift) {
    C3D_FrameDrawOn(target);
    C3D_Mtx flat, back;
    Mtx_OrthoTilt(&flat, 0, (float)width, kHigh, 0, 1, -1, true);
    const float spare = std::fabs(shift);       // a little wider, so that the edges stay covered
    Mtx_OrthoTilt(&back, spare - shift, width - spare - shift, kHigh, 0, 1, -1, true);
    int plane = -1, light = -1;
    for (const Draw& d : list) {
        const int behind = d.back && shift != 0;
        if (behind != plane) { plane = behind; C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, projection_, behind ? &back : &flat); }
        if (d.light != light) {
            light = d.light;
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, light ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE);
        }
        C3D_TexBind(0, const_cast<C3D_Tex*>(&d.tex));
        C3D_TexEnvColor(C3D_GetTexEnv(0), d.tint);
        C3D_DrawArrays(GPU_TRIANGLES, d.first, d.count);
    }
}

void N3dsGpu::finish() {
    if (used_) GSPGPU_FlushDataCache(corners_[turn_], used_ * sizeof(Vertex));
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);         // the last frame is complete: nothing reads the old pictures any more
    for (C3D_Tex& t : old_) C3D_TexDelete(&t);
    old_.clear();
    C3D_BufInfo* buffers = C3D_GetBufInfo();
    BufInfo_Init(buffers);
    BufInfo_Add(buffers, corners_[turn_], sizeof(Vertex), 2, 0x10);
    if (!lists_[0].empty()) {
        const float shift = deep ? osGet3DSliderState() * 7 : 0;
        play(targets_[0], lists_[0], kTop, shift);
        if (deep) play(targets_[2], lists_[0], kTop, -shift);
    }
    if (!lists_[1].empty()) play(targets_[1], lists_[1], kBottom, 0);
    C3D_FrameEnd(0);
    lists_[0].clear();
    lists_[1].clear();
    turn_ ^= 1;
    used_ = 0;
}
