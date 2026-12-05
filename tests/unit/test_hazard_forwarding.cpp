#include "nf/pipeline/hazard.hpp"
#include <catch2/catch_test_macros.hpp>
#include "nf/pipeline/payloads.hpp"
#include "nf/pipeline/latch.hpp"
#include "nf/isa/decoder.hpp"


using nf::isa::DecodedInstruction;
using nf::isa::Mnemonic;
using nf::pipeline::WbAction;
using nf::pipeline::PipelineLatch;
using nf::pipeline::DecodePacket;
using nf::pipeline::ExecutePacket;
using nf::pipeline::MemoryPacket;
using nf::pipeline::LoadUseStall;
using nf::pipeline::CsrStall;
using nf::pipeline::ForwardOperand;


// Load Use Stall
TEST_CASE("A load use hazard is detected") {
    DecodedInstruction csm;
    DecodePacket prd;
    PipelineLatch<DecodePacket> prd_latch;

    uint8_t reg_dep = 2;

    prd.decoded_inst.is_load = true;
    prd.decoded_inst.rd = reg_dep;
    csm.rs1 = reg_dep;

    prd_latch.Set(prd);
    prd_latch.Advance();

    CHECK(LoadUseStall(csm, prd_latch));
}

TEST_CASE("A back to back CSR hazard (DE, EX) is detected") {
    DecodedInstruction csm;
    DecodePacket prd;
    ExecutePacket ex;
    PipelineLatch<DecodePacket> prd_latch;
    PipelineLatch<ExecutePacket> ex_latch;

    prd.csr.action = WbAction::kWrite;
    csm.mnemonic = Mnemonic::kCsrrc;

    prd_latch.Set(prd);
    prd_latch.Advance();

    CHECK(CsrStall(csm, prd_latch, ex_latch));
}

TEST_CASE("A back to back CSR hazard (DE, MEM) is detected") {
    DecodedInstruction csm;
    DecodePacket de;
    ExecutePacket prd;
    PipelineLatch<DecodePacket> de_latch;
    PipelineLatch<ExecutePacket> prd_latch;

    prd.csr.action = WbAction::kWrite;
    csm.mnemonic = Mnemonic::kCsrrc;

    prd_latch.Set(prd);
    prd_latch.Advance();

    CHECK(CsrStall(csm, de_latch, prd_latch));
}


