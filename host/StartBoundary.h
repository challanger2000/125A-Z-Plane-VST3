#pragma once
// Audio lifecycle owner only: each new processing session needs a fresh DSP
// preparation from the controls accepted before that start. A repeated start
// in an already running session is idempotent unless recovery is needed.
namespace zpStartBoundary {
struct State {
    bool started=false;
    void clear() noexcept { started=false; }
    template<class Reset>
    bool transition(bool start,bool active,bool& ready,bool& recovery,Reset&& reset) noexcept {
        if(!active){started=false;return !start;}
        if(!start)started=false;
        if(!start||!started||!ready||recovery)reset();
        started=start&&ready;
        return ready;
    }
};
}
