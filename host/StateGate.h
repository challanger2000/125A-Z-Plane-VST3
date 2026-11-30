#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <utility>

// Non-RT publication; audio never acquires this mutex. A gesture carries
// the displayed recall revision. A reentrant recall during GUI publication
// is explicitly rejected; reentrant save is allowed only on a stable epoch.
namespace zpStateGate {
struct Gate {
    using Lock=std::unique_lock<std::recursive_timed_mutex>;
    std::recursive_timed_mutex mutex;
    bool notifyingGui=false; // only under mutex
    Lock acquire(){Lock lock(mutex,std::defer_lock);(void)lock.try_lock_for(std::chrono::milliseconds(100));return lock;}
    static bool current(std::uint64_t stamp,std::uint64_t now)noexcept{return !(stamp&1u)&&stamp==now;}
    bool canRestore(const std::atomic<std::uint64_t>& epoch)const noexcept{return !notifyingGui&&!(epoch.load(std::memory_order_seq_cst)&1u);}
    template<class Publish> bool write(std::uint64_t stamp,const std::atomic<std::uint64_t>& epoch,Publish&& publish){
        auto lock=acquire();
        if(!lock||notifyingGui||!current(stamp,epoch.load(std::memory_order_seq_cst)))return false;
        struct Guard{bool& flag;explicit Guard(bool& f):flag(f){flag=true;}~Guard(){flag=false;}} guard(notifyingGui);
        std::forward<Publish>(publish)();return true;
    }
};
}
