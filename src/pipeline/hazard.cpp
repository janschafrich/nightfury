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
    // The write will only be correct if reads the most recent version of the CSR.
    bool csm_is_csr = ToWbAction(csm.mnemonic) == WbAction::kWrite;
    bool stall1 = prd1.Valid() && prd1.Q().csr.action == WbAction::kWrite;
    bool stall2 = prd2.Valid() && prd2.Q().csr.action == WbAction::kWrite;

    return csm_is_csr && (stall1 || stall2);
}

// Mux: forward ALU or MEM result or if opportunity, else read RF
void ForwardOperand(const PipelineLatch<ExecutePacket> &prd_alu,
                    const PipelineLatch<MemoryPacket> &prd_mem,
                    const uint8_t rs,
                    uint32_t &val) {

    // Youngest of the older instructions (newest version) forwards its value
    // Forward ALU result or target address
    bool is_alu_op = prd_alu.Valid() && !prd_alu.Q().is_load && !prd_alu.Q().is_store && prd_alu.Q().csr.action == WbAction::kNone;
    bool alu_match = prd_alu.Valid() && (prd_alu.Q().rd != 0) && (prd_alu.Q().rd == rs);
    bool mem_match = prd_mem.Valid() && (prd_mem.Q().rd != 0) && (prd_mem.Q().rd == rs);
    bool not_csr   = prd_mem.Q().csr.action == WbAction::kNone;

    // Forward if match
    if (is_alu_op && alu_match && not_csr) {
        val = prd_alu.Q().alu_result;
    } else if (mem_match && not_csr) 
        val = prd_mem.Q().wb_data;
    }


} // namespace pipeline::hazard 