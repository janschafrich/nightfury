#include "nf/pipeline/hazard.hpp"
#include "nf/pipeline/payloads.hpp"
#include "nf/pipeline/latch.hpp"
#include "nf/pipeline/pipeline.hpp"
#include "nf/isa/decoder.hpp"

// WAR and WAW don't need resolution as they executed in order, with read only happening in DE, and writes happening only in WB.
// By pipelining the writeback were the result is temporarily stored in the pipeline registers without affecting destination register before write back.  

// Resolve Read after Write (RAW) Hazards

namespace nf::pipeline {

using nf::isa::DecodedInstruction;
using nf::pipeline::PipelineLatch;
using nf::pipeline::WbAction;
using nf::pipeline::ToWbAction;
using nf::pipeline::DecodePacket;
using nf::pipeline::ExecutePacket;
using nf::pipeline::MemoryPacket;



// ALU operation has to wait for memory access to produce operand
bool LoadUseStall(const DecodedInstruction &csm, 
                  const PipelineLatch<DecodePacket>   &id_ex) {
    
    if (!id_ex.Valid()) return false;
    const DecodedInstruction &prd = id_ex.Q().decoded_inst;

    bool is_load_use = (prd.is_load == true) && (prd.rd != 0);
    bool is_dep = (csm.rs1 == prd.rd) || (csm.rs2 == prd.rd);
    
    return is_load_use && is_dep;
}

// Wait with CSR read until producer has reached WB stage
bool CsrStall(const DecodedInstruction &csm, 
              const PipelineLatch<DecodePacket>  &prd1, 
              const PipelineLatch<ExecutePacket> &prd2) {
    
    // CSR Writes are read-modify-write. 
    // The CSR write will only be correct if the inst reads the most recent version of the CSR.
    bool csm_is_csr = ToWbAction(csm.mnemonic) == WbAction::kWrite;
    bool stall1 = prd1.Valid() && prd1.Q().csr.action == WbAction::kWrite;
    bool stall2 = prd2.Valid() && prd2.Q().csr.action == WbAction::kWrite;

    return csm_is_csr && (stall1 || stall2);
}

// Mux: forward ALU or MEM result or if opportunity, else read RF
void ForwardOperand(const PipelineLatch<ExecutePacket> &ex_mem,
                    const PipelineLatch<MemoryPacket> &mem_wb,
                    const uint8_t rs,
                    uint32_t &val) {

    // rs and val are currently in DE
    
    // Forward ALU result or target address
    if (ex_mem.Valid()) {
        const ExecutePacket &p = ex_mem.Q();
        // Stores don't produce anything (no rd) that could cause a hazard, no guard needed.
        if (!p.is_load && p.rd != 0 && p.rd == rs) {
            val = p.alu_result;
            return; // Youngest of the older instructions (newest version) forwards its value
        }
    }

    // Load Use hazard
    if (mem_wb.Valid()) {
        const MemoryPacket &p = mem_wb.Q();
        if (p.rd != 0 && p.rd == rs) {
            val = p.wb_data;
        }
    }
}

} // namespace pipeline::hazard 