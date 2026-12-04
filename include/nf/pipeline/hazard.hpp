#ifndef NF_PIPELINE_HAZARD_HPP_
#define NF_PIPELINE_HAZARD_HPP_

#include "nf/pipeline/payloads.hpp"
#include "nf/pipeline/latch.hpp"
#include "nf/isa/decoder.hpp"

namespace nf::pipeline {



// ALU operation has to wait for memory access to produce operand
bool LoadUseStall(const isa::DecodedInstruction &csm, 
                  const pipeline::PipelineLatch<DecodePacket> &prd);


// Wait with CSR read until producer has reached WB stage
bool CsrStall(const isa::DecodedInstruction &csm, 
              const pipeline::PipelineLatch<DecodePacket>  &prd1, 
              const pipeline::PipelineLatch<ExecutePacket> &prd2);


// Forward operand from ALU result or MEM result
void ForwardOperand(const pipeline::PipelineLatch<ExecutePacket> &ex_mem,
                    const pipeline::PipelineLatch<MemoryPacket>  &mem_wb, 
                    const uint8_t rs, 
                    uint32_t &val);





} // namespace nf::pipeline

#endif // NF_PIPELINE_HAZARD_HPP_
