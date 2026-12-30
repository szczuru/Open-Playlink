// The front camera of the Vita. A thread of its own waits for it, since opening it and every picture take a while.
// A PlayStation TV has none; then the game goes on without a photo.
#pragma once
#include "../common/camera.hpp"

#include <atomic>
#include <cstring>
#include <psp2/camera.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

class VitaCamera : public kip::Camera {
public:
    VitaCamera() { live = kSize / 2; lock_ = sceKernelCreateMutex("kip_camera", 0, 0, nullptr); }
    ~VitaCamera() override { stop(); sceKernelDeleteMutex(lock_); }

    void start() override {
        stop();
        failed_ = fresh_ = false;
        run_ = true;
        thread_ = sceKernelCreateThread("kip_camera", entry, kPriority, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_1, nullptr);
        VitaCamera* self = this;
        if (thread_ < 0 || sceKernelStartThread(thread_, sizeof self, &self) < 0) {
            if (thread_ >= 0) sceKernelDeleteThread(thread_);
            thread_ = -1;
            failed_ = true;
        }
    }
    void stop() override {
        run_ = false;
        if (thread_ < 0) return;
        SceUInt patience = 1000000;     // microseconds; normally it takes one picture
        if (sceKernelWaitThreadEnd(thread_, nullptr, &patience) < 0) {
            sceCameraStop(kDevice);     // wakes a thread that waits for a picture that does not come
            sceKernelWaitThreadEnd(thread_, nullptr, nullptr);
        }
        sceKernelDeleteThread(thread_);
        thread_ = -1;
    }
    bool failed() override { return failed_; }
    bool frame(std::vector<uint32_t>& px) override {
        if (!fresh_) return false;
        sceKernelLockMutex(lock_, 1, nullptr);
        px.swap(picture_);
        fresh_ = false;
        sceKernelUnlockMutex(lock_, 1);
        return true;
    }

private:
    // Below the threads that draw the screen, one of which shares this core: they must never wait for a camera picture.
    static constexpr int kPriority = 0x10000100 + 16;
    static constexpr int kWidth = 640, kHeight = 480, kDevice = SCE_CAMERA_DEVICE_FRONT;
    static_assert(kHeight == kSize);

    static int entry(SceSize, void* p) { (*static_cast<VitaCamera**>(p))->work(); return 0; }

    void work() {
        // Video memory comes in pieces of 256 KB; a picture takes 1.2 MB.
        SceUID block = sceKernelAllocMemBlock("kip_camera", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 5 * 256 * 1024, nullptr);
        void* base = nullptr;
        if (block < 0 || sceKernelGetMemBlockBase(block, &base) < 0) failed_ = true;
        else {
            SceCameraInfo info{};
            info.size = sizeof info;
            info.priority = SCE_CAMERA_PRIORITY_SHARE;
            info.format = SCE_CAMERA_FORMAT_ABGR;
            info.resolution = SCE_CAMERA_RESOLUTION_640_480;
            info.framerate = SCE_CAMERA_FRAMERATE_15_FPS;       // more light for every picture than with 30
            info.sizeIBase = kWidth * kHeight * 4;
            info.pIBase = base;
            if (sceCameraOpen(kDevice, &info) < 0) failed_ = true;
            else {
                if (sceCameraStart(kDevice) < 0) failed_ = true;
                else {
                    watch(static_cast<const uint32_t*>(base));
                    sceCameraStop(kDevice);
                }
                sceCameraClose(kDevice);
            }
        }
        if (block >= 0) sceKernelFreeMemBlock(block);
    }

    void watch(const uint32_t* from) {
        std::vector<uint32_t> px;
        int errors = 0;
        while (run_) {
            SceCameraRead read{};
            read.size = sizeof read;
            read.mode = 0;              // waits for the next picture
            if (sceCameraIsActive(kDevice) <= 0 || sceCameraRead(kDevice, &read) < 0) {
                if (++errors > 400) { failed_ = true; return; }     // four seconds
                sceKernelDelayThread(10000);
                continue;
            }
            errors = 0;
            px.resize((size_t)kSize * kSize);
            for (int y = 0; y < kSize; ++y) memcpy(&px[(size_t)y * kSize], from + (size_t)y * kWidth + (kWidth - kSize) / 2, kSize * 4);
            if (filter) filter(px);
            sceKernelLockMutex(lock_, 1, nullptr);
            picture_.swap(px);
            fresh_ = true;
            sceKernelUnlockMutex(lock_, 1);
        }
    }

    SceUID lock_ = -1, thread_ = -1;
    std::atomic<bool> run_{false}, failed_{false}, fresh_{false};
    std::vector<uint32_t> picture_;
};
