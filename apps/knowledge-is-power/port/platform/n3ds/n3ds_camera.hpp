// The inner camera of the 3DS, which looks at the player. A thread of its own waits for its pictures.
#pragma once
#include "../common/camera.hpp"

#include <3ds.h>
#include <atomic>

class N3dsCamera : public kip::Camera {
public:
    N3dsCamera() { live = kSize / 2; LightLock_Init(&lock_); }
    ~N3dsCamera() override { stop(); }

    void start() override {
        stop();
        failed_ = fresh_ = false;
        run_ = true;
        // The third core of the New 3DS has nothing else to do here but help with new pictures, which comes first.
        thread_ = threadCreate([](void* p) { static_cast<N3dsCamera*>(p)->work(); }, this, 128 * 1024, 0x38, 2, false);
        if (!thread_) thread_ = threadCreate([](void* p) { static_cast<N3dsCamera*>(p)->work(); }, this, 128 * 1024, 0x38, -2, false);
        if (!thread_) failed_ = true;
    }
    void stop() override {
        run_ = false;
        if (!thread_) return;
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
        thread_ = nullptr;
    }
    bool failed() override { return failed_; }
    bool frame(std::vector<uint32_t>& px) override {
        if (!fresh_) return false;
        LightLock_Lock(&lock_);
        px.swap(picture_);
        fresh_ = false;
        LightLock_Unlock(&lock_);
        return true;
    }

private:
    static constexpr int kWidth = 640, kHeight = 480;
    static_assert(kHeight == kSize);

    void work() {
        if (R_FAILED(camInit())) { failed_ = true; return; }
        const u32 bytes = kSize * kSize * 2;
        u16* raw = (u16*)linearAlloc(bytes);
        u32 unit = 0;
        const bool ready = raw && R_SUCCEEDED(CAMU_SetSize(SELECT_IN1, SIZE_VGA, CONTEXT_A)) && R_SUCCEEDED(CAMU_SetOutputFormat(SELECT_IN1, OUTPUT_RGB_565, CONTEXT_A))
            && R_SUCCEEDED(CAMU_SetTrimming(PORT_CAM1, true)) && R_SUCCEEDED(CAMU_SetTrimmingParamsCenter(PORT_CAM1, kSize, kSize, kWidth, kHeight))
            && R_SUCCEEDED(CAMU_GetMaxBytes(&unit, kSize, kSize)) && R_SUCCEEDED(CAMU_SetTransferBytes(PORT_CAM1, unit, kSize, kSize));
        if (ready) {
            CAMU_SetFrameRate(SELECT_IN1, FRAME_RATE_15_TO_10);     // more light in a dark room
            CAMU_SetNoiseFilter(SELECT_IN1, true);
            CAMU_SetAutoExposure(SELECT_IN1, true);
            CAMU_SetAutoWhiteBalance(SELECT_IN1, true);
            if (R_SUCCEEDED(CAMU_Activate(SELECT_IN1))) watch(raw, bytes, (s16)unit);
            else failed_ = true;
            CAMU_Activate(SELECT_NONE);
        } else failed_ = true;
        if (raw) linearFree(raw);
        camExit();
    }

    void watch(u16* raw, u32 bytes, s16 unit) {
        std::vector<uint32_t> px;
        int errors = 0;
        Handle broken = 0;
        CAMU_GetBufferErrorInterruptEvent(&broken, PORT_CAM1);
        while (run_ && errors < 20) {
            Handle done = 0;
            CAMU_ClearBuffer(PORT_CAM1);
            bool good = R_SUCCEEDED(CAMU_SetReceiving(&done, raw, PORT_CAM1, bytes, unit)) && R_SUCCEEDED(CAMU_StartCapture(PORT_CAM1));
            if (good) {
                Handle both[2] = {done, broken};
                s32 which = -1;
                good = R_SUCCEEDED(svcWaitSynchronizationN(&which, both, broken ? 2 : 1, false, 400000000LL)) && which == 0;
            }
            CAMU_StopCapture(PORT_CAM1);
            if (done) svcCloseHandle(done);
            if (!good) { ++errors; svcSleepThread(20000000LL); continue; }
            errors = 0;
            GSPGPU_InvalidateDataCache(raw, bytes);
            px.resize((size_t)kSize * kSize);
            for (size_t i = 0; i < px.size(); ++i) {
                const uint32_t c = raw[i], r = c >> 11, g = c >> 5 & 63, b = c & 31;
                px[i] = 0xFF000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
            }
            if (filter) filter(px);
            LightLock_Lock(&lock_);
            picture_.swap(px);
            fresh_ = true;
            LightLock_Unlock(&lock_);
        }
        if (run_) failed_ = true;
        if (broken) svcCloseHandle(broken);
    }

    LightLock lock_;
    Thread thread_ = nullptr;
    std::atomic<bool> run_{false}, failed_{false}, fresh_{false};
    std::vector<uint32_t> picture_;
};
