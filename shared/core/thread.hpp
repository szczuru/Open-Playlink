// A thread for work in the background, a lock and a counter to wait for. The consoles have their own ones here: the C++ library there
// gives a thread a small stack and puts it where the main thread already is.
#pragma once
#if defined(__vita__)
#include <psp2/kernel/threadmgr.h>
#elif defined(__SWITCH__)
#include <switch.h>
#else
#include <condition_variable>
#include <mutex>
#include <thread>
#endif

namespace playlink {

#if defined(__vita__)

class Lock {
public:
    Lock() : id_(sceKernelCreateMutex("playlink", 0, 0, nullptr)) {}
    ~Lock() { sceKernelDeleteMutex(id_); }
    void lock() { sceKernelLockMutex(id_, 1, nullptr); }
    void unlock() { sceKernelUnlockMutex(id_, 1); }
private:
    SceUID id_;
};

class Counter {
public:
    explicit Counter(int n) : id_(sceKernelCreateSema("playlink", 0, n, 0x7FFF, nullptr)) {}
    ~Counter() { sceKernelDeleteSema(id_); }
    void add() { sceKernelSignalSema(id_, 1); }
    void take() { sceKernelWaitSema(id_, 1, nullptr); }
private:
    SceUID id_;
};

class Background {
public:
    bool start(void (*run)(void*), void* with) {
        job_ = {run, with};
        id_ = sceKernelCreateThread("playlink_work", entry, 0x10000100 + 20, 0x40000, 0, 0, nullptr);      // after the picture and the sound
        Job* j = &job_;
        return id_ >= 0 && sceKernelStartThread(id_, sizeof j, &j) >= 0;
    }
    void join() { if (id_ >= 0) { sceKernelWaitThreadEnd(id_, nullptr, nullptr); sceKernelDeleteThread(id_); } id_ = -1; }
private:
    struct Job { void (*run)(void*); void* with; } job_{};
    static int entry(SceSize, void* p) { Job& j = **static_cast<Job**>(p); j.run(j.with); return 0; }
    SceUID id_ = -1;
};

#elif defined(__SWITCH__)

class Lock {
public:
    Lock() { mutexInit(&m_); }
    void lock() { mutexLock(&m_); }
    void unlock() { mutexUnlock(&m_); }
private:
    Mutex m_;
};

class Counter {
public:
    explicit Counter(int n) { semaphoreInit(&s_, (u64)n); }
    void add() { semaphoreSignal(&s_); }
    void take() { semaphoreWait(&s_); }
private:
    Semaphore s_;
};

class Background {
public:
    bool start(void (*run)(void*), void* with) {
        if (R_FAILED(threadCreate(&t_, run, with, nullptr, 0x40000, 0x2D, 2))) return false;        // gives way to the drawing on this core
        if (R_FAILED(threadStart(&t_))) { threadClose(&t_); return false; }
        return started_ = true;
    }
    void join() { if (started_) { threadWaitForExit(&t_); threadClose(&t_); } started_ = false; }
private:
    Thread t_{};
    bool started_ = false;
};

#else

using Lock = std::mutex;

class Counter {
public:
    explicit Counter(int n) : n_(n) {}
    void add() { { std::lock_guard<std::mutex> l(m_); ++n_; } c_.notify_one(); }
    void take() { std::unique_lock<std::mutex> l(m_); c_.wait(l, [this] { return n_ > 0; }); --n_; }
private:
    std::mutex m_;
    std::condition_variable c_;
    int n_;
};

class Background {
public:
    bool start(void (*run)(void*), void* with) { t_ = std::thread(run, with); return true; }
    void join() { if (t_.joinable()) t_.join(); }
private:
    std::thread t_;
};

#endif

} // namespace playlink
