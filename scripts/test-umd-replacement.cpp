#include "umd-replacement-services.hpp"
#include "thread-services.hpp"
#include <iostream>
static void check(bool b){if(!b)throw std::runtime_error("UMD replacement policy test mismatch");}
int main() {
    for(bool initially_permitted:{false,true}) {
        psprecomp::Runtime rt;ff4::UmdReplacementServices policy;policy.permitted=initially_permitted;policy.bind(rt);
        rt.cpu().pc=0x08810000;rt.cpu().gpr[4]=0x1234;rt.cpu().gpr[2]=0xfeed;
        rt.cpu().set_fpr_bits(0,0x7fc12345);rt.cpu().vfpu[4]=std::bit_cast<float>(0x7fc05678u);
        rt.memory().store32(0x08820000,0x12345678);auto expected=rt.cpu();expected.gpr[2]=0;
        rt.invoke_import("sceUmdUser",0x87533940,rt.cpu());
        check(!rt.stopped() && !policy.replacement_allowed() && policy.calls==1 && policy.transitions==unsigned(initially_permitted) &&
              ff4::ThreadServices::same_context(rt.cpu(),expected) && rt.memory().load32(0x08820000)==0x12345678);
        rt.cpu().gpr[2]=0xface;rt.invoke_import("sceUmdUser",0x87533940,rt.cpu());
        check(!rt.stopped() && policy.calls==2 && policy.transitions==unsigned(initially_permitted) &&
              ff4::ThreadServices::same_context(rt.cpu(),expected));
        policy.calls=4096;rt.cpu().gpr[2]=0xfeed;const auto before=rt.cpu();
        rt.invoke_import("sceUmdUser",0x87533940,rt.cpu());
        check(rt.stop_reason()=="UMD replacement policy trace capacity exhausted" && policy.calls==4096 &&
              ff4::ThreadServices::same_context(rt.cpu(),before));
    }
    {
        psprecomp::Runtime rt; std::shared_ptr<ff4::UmdReplacementServices::State> retained;
        { ff4::UmdReplacementServices temporary; temporary.permitted=true; retained=temporary.state; temporary.bind(rt); }
        rt.cpu().gpr[2]=0xfeed; rt.invoke_import("sceUmdUser",0x87533940,rt.cpu());
        check(!rt.stopped() && rt.cpu().gpr[2]==0 && !retained->permitted && retained->calls==1 && retained->transitions==1);
    }
    std::cout << "UMD prohibit real policy transition, idempotence, full CPU/NaN and memory preservation, capacity refusal tests passed\n";
}
