// A copy of the game's registers, to call its functions with.
#pragma once

#include "recomp.h"

namespace bmh {
    // f_odd points into the registers themselves: the odd halves of the floats. As it is, a plain copy's would still
    // point into the original's, and half of each double the function called works with would go there instead.
    class CallContext {
    public:
        explicit CallContext(const recomp_context& from) { set(from); }
        CallContext(const CallContext&) = delete;
        CallContext& operator=(const CallContext&) = delete;
        void set(const recomp_context& from) {
            registers = from;
            registers.f_odd = from.f_odd == &from.f1.u32l ? &registers.f1.u32l : &registers.f0.u32h;
        }
        recomp_context* operator&() { return &registers; }
        recomp_context* operator->() { return &registers; }
    private:
        recomp_context registers;
    };
}
