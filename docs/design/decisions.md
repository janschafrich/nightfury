# Functional (Untimed) Model

## Register File

- use class to model state
- use read and write methods to ease adding timing information later
- skip out of bounds access handling since the decoder guarantess that rs1, rs2, rd will always be in the range [0:31].


## ALU

- implement as pure function to avoid any state
- treat it like combinational logic
- convert from ArchOps to AluOps to take advantage off similarity of immediate and non-immediate operations (ADDI, ADD)


## Memory

- keep memory dumb: it just moves bytes, independent of ISA
- sign extension is handled at caller (interpreter)


## Decoder

- Eager decode: to prevent decode and pipeline logic from drifting apart, everything needed later is derived at decode and then frozen
- Exceptions to the rule:
    - to support control hazard resolution via stalling of IF, IF must know whether it fetched a branch/jump
    - for this purpose IF will inspect the opcode of a fetched instruction for branch/jal/jalr
- Learning: this apparently how Gem5 does it, 
- In contrast:
- Hardware goes for lazy decoding to save on area (wiring): each stage only decodes the information it needs, the rest travels encoded down the pipe


## Loader

- check executable (elf magic word, executable type, riscv isa)
- extract symbols from riscv-test suite instead of hard coding them


# Timed / Pipelined Simulation

Latency is a property of units, declared centrally, injected at construction, keyed by eagerly-decoded op class; functional code is timing-free.

## Latency Sources:

- Functional Units (is allocated at issue time to execute an op and produce a data result): opLatency, issLatency
- Wire/Latch delays (mispredict penalty, etc): 
- Memory: when caches arrive
- Predictor: when predictor arrives


## Intra cycle evaluation order: 

When evaluating the instruction from first stage to last stage, one has to ensure that the consumer stage always evaluates this-cycles producer-stage result (q), and not the just determined next-cycle producer-stage result (d).

This simulator handles this by using a two phase tick: Consuming the input, and producing the input happens to two phases:
First, the next state (q) for each stage is evaluated from a snapshot of this cycles input (d), only then it is committed (becomes observable for the other stages)
This eases handling of hazard resolution (stalls/backpressure/replay), since each stage control logic sees the snapshot from the same cycle. 

Considered alternative: Reverse-order (WB->MEM->EX->ID->IF): Each stage consumes its inputs and produces its outputs in one pass. Initially simple, until complex hazard resolution required.

## Commit Point:

Once speculation arrives, execution and commit must be distinguishable
Chose Execute in EX and Commit in WB as it exposes a limited amount of pipeline simulation complexity.  

Also considered ChampSims approach, execute-early, commit-at-retire.
Also considered Gem5 appraoch Speculative Execute with Repair. 


## Pipeline Configuration Location

Options:
1. Single latency struct: simpler, scales worse
2. per module latency struct: remains clean as the simulator scales

Chose 1., single pipeline config, the simulator is not intended to grow very complex, so single, nested struct for all latencies, instead of per module config structs should be fine.


## Simulation Engine

Implemented plain cycle loop: jump from cycle to cycle.
Also considered event driven: jump from event to event, allows skipping cycles. Interesting when modeling systems with Caches, dozens of IO devices, DVFS. Not chosen due to complexity as I want to learn micro-architectural modeling and not simulation infrastructure


## Pipeline Location

- registers are read in ID stage
- outcome and target is determined in EX stage
- when evaluated a halt, execution stops and pipeline contents are discarded 


## Control Hazard Resolution
- stall: IF inserts pipeline bubbles, by generates non-valid packets 

## Pipeline Latches

The current execution state of an instruction is passed between pipeline stages by an Evaluate and Commit pair.
This evaluate-commit pair provides the generic interface thats applicable to all producer consumer stage pairs. 
This is loosely inspired by a Master/Slave latch pair from which registers are synthesized.
Evaluate serves as the level for the first (master) latch. 
Commit as the level for the second (slave) latch.

## Squash Semantics

Model: RTL synchronous-clear input on the pipeline register; priority chain fixed by construction, resolved once at Advance.
Contrast: P&H hazard unit flushes the clear inputs of IF/ID/ID/EX registers; gem5 TimeBuffer has no squash input — O3CPU squashes at stage level; ChampSim clears queues instead. Latch-level squash is the choice consistent with the two-phase-tick-as-clock philosophy.
Rationale for silent squash-wins: the producer's D input is irrelevant under clear, exactly as in the mux; ordering analysis shows Set-after-Squash can't arise from interstage interactions in IF→WB order, so absorbing it silently costs nothing and buys misuse determinism.

## Redirection

- branches redirect early in EX stage
- ecalls, mret return in WB, have higher priority (older instructions)


## System Instructions

This simulator supports the bare minium of system instruction to be able to run riscv-tests. 

An instruction must only update the architectural state, once it is guaranteed to retire, i.e. the oldest instruction in the machine. This point is reached naturally in writeback stage.

To simplify precise exceptions, all system instruction effects (write of CSR, redirect) occur in writeback stage. 

### mret, ecall, ebreak

The machine return (mret) instruction writes mepc, mcause, mstatus and jump to mepc.
The environment call (ecall) instruction writes mcause, jump to mtvec.
The environment break (ebreak) instruction write mcause, jump to mtvec.

For simplicity reasons, this simulator does not implement the mcause and mstatus registers at the moment.
Nightfury does not simulate writes to these registers.



# Hazard Handling

- Current work: hazard handling
-   control hazard: stalling

## Data hazards:

- RAR: no handling necessary

All register reads are performed during DE stage, while register write are only performed in WB stage. If a younger instruction in DE depends on the result produced by an older instruction currently in EX, MEM or WB, the microarchitecture must ensure that it reads the result and not an outdated version of the register. 
What:
We need to detect dependent instructions, until the register file is updated with the result and standard reads will return the correct value for destination register. 
- EX, MEM, and WB report to DE the destination register of their current instruction
- if at least one source register of DE's instruction matches, DE stalls.
- Alternatively, the new value is forwarded from EX, MEM or WB to DE. 

Should we have separate communication channels going from WB, MEM, EX to DE?


### Read After Write: forwarding
- add x3, --, --;
- add --, --, x3;
Forward alu result from MEM to EX.
Forwarding from WB to EX then never is necessary.

Load Use:
lb x3, --, --;
add --, --, x3;
forward mem result from MEM to EX

lb x3, --, --;
sb x4, 0x(x3);
forward mem result from WB to MEM?

Stores don't produce anything (no rd) that could cause a hazard:
sb x3, --;      // rs1, rs2
add x3, x3, x2; // no hazard

### Write After Write

add x3, --, --;
sub x3, --, --;
The older (sub) and younger (add) instruction can produce their results, without requiring each other. 
Since the pipeline is in-order r3 is guaranteed to be updated in program order.
No control logic to handle WAW hazards required. 

### Write After Read: 
lb --, x2, --;
add x2, --, --;

In the current implementation all register file reads are performed in DE, while register file writes only happen in WB.
The load can't be affected by add, because Load (csm) has read R2 already in DE, but Add will only update R2 once it has reached WB.
No control logic to handle WAR hazards required. 

## CSR

For simplicity, CSR hazards are resolve by stalling. 
The following back-to-back CSR (csrrw, csrrs) will cost 2 bubbles:`
csrrw, x1, ...;
csrrw, .., x1, ..;

Forwarding from CSR instructions to non-CSR instructions is supported via the regular forwarding path.
E.g. the following scenario Nightfury will forward correctly:
```
csrrw x1, ...
add   .., x1, ..
```

## Placement of Hazard Detection and Resolution

RTL: forward logic sits around the datapath, in EX stage
Simulator:



