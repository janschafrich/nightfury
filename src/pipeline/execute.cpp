#include "nf/pipeline/stages.hpp"
#include "nf/pipeline/latch.hpp"
#include "nf/pipeline/payloads.hpp"
#include "nf/pipeline/hazard.hpp"
#include "nf/core/alu.hpp"
#include "nf/core/csr_file.hpp"
#include "nf/core/csr_update.hpp"
#include "nf/isa/decoder.hpp"

namespace nf::pipeline {

using nf::pipeline::ForwardOperand;
    // ALU
    // branch resolution
    // CSR old value?
Redirect ExecuteStage::Evaluate(
    PipelineLatch<DecodePacket>         &id_ex,
    PipelineLatch<ExecutePacket>        &ex_mem,
    const PipelineLatch<MemoryPacket>   &mem_wb,
    const nf::core::CsrFile             &csrs,
    const bool                          csm_ready
) {
    Redirect redirect{};
    DecodedInstruction inst = id_ex.Q().decoded_inst;
    uint32_t alu_result;
    uint32_t pc_next;

    if (!csm_ready) {
        id_ex.Stall();
        return {redirect.valid  = false};
    }

    if (!id_ex.Valid()){
        ex_mem.SetNop();
        return {redirect.valid  = false};
    }

    // ForwardOperand
    uint32_t rs1_val = id_ex.Q().rs1_val;
    uint32_t rs2_val = id_ex.Q().rs2_val;
    ForwardOperand(ex_mem, mem_wb, inst.rs1, rs1_val);
    ForwardOperand(ex_mem, mem_wb, inst.rs2, rs2_val);

    // Use forwarded rs1_val from now on

    const uint16_t csr_addr    = id_ex.Q().csr.addr;
    const uint32_t csr_old_val = csrs.Read(csr_addr);
    uint32_t csr_operand       = id_ex.Q().csr.val;
    const bool csr_reg_form =
        inst.mnemonic == isa::Mnemonic::kCsrrw ||
        inst.mnemonic == isa::Mnemonic::kCsrrs ||
        inst.mnemonic == isa::Mnemonic::kCsrrc;
    if (csr_reg_form) {
        csr_operand = rs1_val;
    }

    if (inst.is_load || inst.is_store) {
        alu_result = rs1_val + inst.imm;        // RISCV spec section 2.6
    } 
    else if (inst.is_control) {
        // JAL // RISCV spec section 2.5.1
        if (inst.mnemonic == isa::Mnemonic::kJal) {
            redirect.valid  = true;
            redirect.pc     = id_ex.Q().pc + inst.imm;      // jump
            alu_result      = id_ex.Q().pc + 4;             // link
        } 
        else if (inst.mnemonic == isa::Mnemonic::kJalr) {
            redirect.valid  = true;
            redirect.pc     = rs1_val + inst.imm; // jump             
            alu_result      = id_ex.Q().pc + 4;             // link
                        
        } 
        else if (inst.format == isa::Format::kB) {
            nf::core::AluOp alu_op = nf::core::ToAluOp(inst.mnemonic);
            redirect.valid         = nf::core::Compute(alu_op, rs1_val, rs2_val);
            redirect.pc            = id_ex.Q().pc + inst.imm;
        }
    }
    else if (inst.is_alu) {
        nf::core::AluOp alu_op = nf::core::ToAluOp(inst.mnemonic);
        alu_result             = nf::core::Compute(alu_op, rs1_val, rs2_val);
    } 
    else if (inst.mnemonic == isa::Mnemonic::kLui) {
        alu_result = inst.imm;
    }
    else if (inst.mnemonic == isa::Mnemonic::kAuipc) {
        alu_result = id_ex.Q().pc + inst.imm;
    }
    else if (id_ex.Q().csr.action == WbAction::kWrite) {
        alu_result = csr_old_val;
    }
    
    ExecutePacket pkt;
    CsrPayload    csr;
    pkt.pc          = id_ex.Q().pc;
    pkt.alu_result  = alu_result;
    pkt.store_val   = rs2_val;    // RISCV spec 2.6
    pkt.rd          = inst.rd;
    pkt.mem_size    = inst.mem_size;
    pkt.is_control  = inst.is_control;     
    pkt.is_load     = inst.is_load;
    pkt.is_store    = inst.is_store;
    pkt.sign_extend = inst.sign_extend;
    pkt.csr.action  = id_ex.Q().csr.action;
    pkt.csr.addr    = id_ex.Q().csr.addr;
    pkt.csr.val     = nf::core::CsrUpdate(inst.mnemonic, csr_old_val, csr_operand);
    ex_mem.Set(pkt);

    return redirect;
}


}   // namespace
