// The graphics chip of iOS devices for GpuCanvas, through Metal. The two small shaders are compiled at the start.
#pragma once
#include "../common/gpu.hpp"

#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <vector>

class IosGpu : public kip::Gpu {
public:
    bool start(CAMetalLayer* layer) {
        layer_ = layer;
        device_ = MTLCreateSystemDefaultDevice();
        queue_ = [device_ newCommandQueue];
        if (!queue_) return false;
        layer_.device = device_;
        layer_.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer_.framebufferOnly = YES;
        layer_.opaque = YES;
        NSString* source = @R"(
            #include <metal_stdlib>
            using namespace metal;
            struct Point { float4 position [[position]]; float2 uv; };
            vertex Point place(uint i [[vertex_id]], device const packed_float4* corners [[buffer(0)]], constant float2& size [[buffer(1)]]) {
                float4 c = corners[i];
                Point p;
                p.position = float4(c.x / size.x * 2 - 1, 1 - c.y / size.y * 2, 0, 1);
                p.uv = c.zw;
                return p;
            }
            fragment float4 colour(Point p [[stage_in]], texture2d<float> picture [[texture(0)]], constant float4& tint [[buffer(0)]]) {
                constexpr sampler smooth(filter::linear, address::clamp_to_edge);
                return picture.sample(smooth, p.uv) * tint;
            }
        )";
        NSError* error = nil;
        id<MTLLibrary> library = [device_ newLibraryWithSource:source options:nil error:&error];
        if (!library) { NSLog(@"shaders: %@", error); return false; }
        for (int light = 0; light < 2; ++light) {
            MTLRenderPipelineDescriptor* d = [MTLRenderPipelineDescriptor new];
            d.vertexFunction = [library newFunctionWithName:@"place"];
            d.fragmentFunction = [library newFunctionWithName:@"colour"];
            MTLRenderPipelineColorAttachmentDescriptor* c = d.colorAttachments[0];
            c.pixelFormat = layer_.pixelFormat;
            c.blendingEnabled = YES;
            c.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
            c.destinationRGBBlendFactor = light ? MTLBlendFactorOne : MTLBlendFactorOneMinusSourceAlpha;
            c.sourceAlphaBlendFactor = MTLBlendFactorZero;
            c.destinationAlphaBlendFactor = MTLBlendFactorOne;
            pipelines_[light] = [device_ newRenderPipelineStateWithDescriptor:d error:&error];
            if (!pipelines_[light]) { NSLog(@"pipeline: %@", error); return false; }
        }
        return true;
    }

    // Waits for the last picture, so that nothing it reads changes. The canvas fills `area` of the screen, in pixels.
    bool begin(float width, float height, MTLViewport area) {
        [last_ waitUntilCompleted];
        last_ = nil;
        chunk_ = 0;
        used_ = 0;
        drawable_ = [layer_ nextDrawable];
        if (!drawable_) return false;
        MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = drawable_.texture;
        pass.colorAttachments[0].loadAction = MTLLoadActionClear;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
        commands_ = [queue_ commandBuffer];
        encoder_ = [commands_ renderCommandEncoderWithDescriptor:pass];
        if (!encoder_) { commands_ = nil; drawable_ = nil; return false; }
        [encoder_ setViewport:area];
        const float size[2] = {width, height};
        [encoder_ setVertexBytes:size length:sizeof size atIndex:1];
        return true;
    }
    void end() {
        [encoder_ endEncoding];
        [commands_ presentDrawable:drawable_];
        [commands_ commit];
        last_ = commands_;
        encoder_ = nil;
        commands_ = nil;
        drawable_ = nil;
    }

    int create(int w, int h, const uint32_t* px, int stride) override {
        MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:(NSUInteger)w height:(NSUInteger)h mipmapped:NO];
        d.usage = MTLTextureUsageShaderRead;
        d.storageMode = MTLStorageModeShared;
        id<MTLTexture> t = [device_ newTextureWithDescriptor:d];
        if (!t) return 0;
        pictures_[++count_] = t;
        update(count_, 0, 0, w, h, px, stride);
        return count_;
    }
    void update(int name, int x, int y, int w, int h, const uint32_t* px, int stride) override {
        auto i = pictures_.find(name);
        if (i == pictures_.end()) return;
        [i->second replaceRegion:MTLRegionMake2D((NSUInteger)x, (NSUInteger)y, (NSUInteger)w, (NSUInteger)h) mipmapLevel:0 withBytes:px bytesPerRow:(NSUInteger)stride * 4];
    }
    void release(int name) override { pictures_.erase(name); }      // a frame that still shows it holds on to it

    void triangles(int name, const Vertex* v, int count, uint32_t tint, bool light) override {
        auto i = pictures_.find(name);
        const size_t bytes = (size_t)count * sizeof(Vertex);
        static_assert(sizeof(Vertex) == 16);
        if (i == pictures_.end() || !encoder_ || !count) return;
        while (chunk_ < chunks_.size() && used_ + bytes > chunks_[chunk_].length) { ++chunk_; used_ = 0; }
        if (chunk_ == chunks_.size()) {
            id<MTLBuffer> b = [device_ newBufferWithLength:std::max<size_t>(bytes, 1u << 20) options:MTLResourceStorageModeShared];
            if (!b) return;
            chunks_.push_back(b);
            used_ = 0;
        }
        memcpy(static_cast<uint8_t*>(chunks_[chunk_].contents) + used_, v, bytes);
        float colour[4];
        for (int k = 0; k < 4; ++k) colour[k] = (tint >> 8 * k & 255) / 255.f;
        [encoder_ setRenderPipelineState:pipelines_[light]];
        [encoder_ setVertexBuffer:chunks_[chunk_] offset:used_ atIndex:0];
        [encoder_ setFragmentBytes:colour length:sizeof colour atIndex:0];
        [encoder_ setFragmentTexture:i->second atIndex:0];
        [encoder_ drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)count];
        used_ += bytes;
    }

private:
    CAMetalLayer* layer_ = nil;
    id<MTLDevice> device_ = nil;
    id<MTLCommandQueue> queue_ = nil;
    id<MTLRenderPipelineState> pipelines_[2] = {nil, nil};
    id<CAMetalDrawable> drawable_ = nil;
    id<MTLCommandBuffer> commands_ = nil, last_ = nil;
    id<MTLRenderCommandEncoder> encoder_ = nil;
    std::unordered_map<int, id<MTLTexture>> pictures_;
    std::vector<id<MTLBuffer>> chunks_;         // corners of the frame
    size_t chunk_ = 0, used_ = 0;
    int count_ = 0;
};
