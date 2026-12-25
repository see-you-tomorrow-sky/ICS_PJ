# Y86-64 六阶段逐指令手册

覆盖 12 类、27 条指令。每条条件传送和条件跳转都展示成立与不成立两种结果，另列 pushq %rsp 和 popq %rsp。示例由当前 cpu.c 的六个函数逐阶段运行，局部寄存器编号由临时副本记录。

## 阅读约定

- 每个例子独立执行一条指令。初始 pc=0，stat=AOK，icode=1，rA=rB=F，其余暂存值为 0。RAX=10、RBX=3、RSP=512，其他寄存器为 0。M[11]=99、M[504]=0、M[512]=42。每例给出初始 CC，顺序为 (ZF, SF, OF)。
- 每一步列出本阶段赋值的变量。未提到的 CPU 字段、寄存器和内存保持上一步的值。正常指令 stat 全程为 AOK。连续执行时，暂存字段在重新赋值之前可能保留上一条指令的值。
- 机器码按内存顺序用十六进制显示，icode 也用十六进制。其他数值默认十进制，负数按 64 位补码解释。M[x] 表示从字节地址 x 开始的 8 字节小端整数。
- 寄存器编号用名字表示，RAX=0、RBX=3、RSP=4、F=RNONE=15。F 在译码时提供 0，在写回时表示跳过这个目标。rA、rB 是编码中的编号，srcA、srcB 是实际读取的编号，dstE、dstM 是实际写入的编号。

## 六个函数怎么读

| 阶段 | 局部变量和赋值顺序 | 本阶段的结果 |
|---|---|---|
| fetch | byte0 高四位为 icode（类别），低四位为 ifun（功能）。op=icode。max_ifun 在类别 2、7 时为 6，类别 6 时为 3，其余为 0。 | 检查编码与停机，解析下述可选字段，pc 保持不变 |
| decode | srcA、srcB 从 F 开始选取 | valA、valB 保存所选寄存器的旧值 |
| execute | 先令 valE=cnd=0。仅 2、7 类调用 check_cond，其他类的 cnd=0 不参与决策 | valE 是待传送值、运算结果、有效地址或新栈顶。cnd 是条件判断结果 |
| memory_stage | 每次先令 valM=0，仅在读内存时覆盖 | valM 是读出的 8 字节，写内存在本阶段立即生效 |
| write_back | dstE、dstM 从 F 开始选取 | 先把 valE 写入 dstE，再把 valM 写入 dstM |
| update_pc | 在 valP、valC、valM 中选择 | 修改 pc。主循环随后记录快照 |

**取指细节**　通过首字节检查后，need_reg 和 need_valC 分别表示是否有寄存器字节和常数字段。先令 rA=rB=F、valC=0。next 从 pc+1 开始。有寄存器字节时，regs 为机器码第二字节，高低四位分别覆盖 rA、rB，next 加 1。valid 检查 irmovq 为 F:rB、pushq/popq 为 rA:F、其他双寄存器指令两者均非 F。本手册合法示例读到 regs 时 valid 均为 1。有常数字段时取 8 字节放入 valC，next 加 8。最后 valP=next，即顺序地址。

**条件码**　仅 OPq 更新 CC。a=valA，b=valB，signA、signB 分别取第 63 位。ZF 表示结果为零，SF 是结果第 63 位。OF 对加法检查同号相加后变号，对减法检查异号相减后结果与 b 异号，逻辑运算清零。subq 比较的是 b 与 a。其他指令读取已有条件码或保持它们不变。

| ifun | 传送 | 跳转 | cnd 为 1 的条件 |
|---|---|---|---|
|0|rrmovq|jmp|总成立|
|1|cmovle|jle|SF 与 OF 不同或 ZF=1|
|2|cmovl|jl|SF 与 OF 不同|
|3|cmove|je|ZF=1|
|4|cmovne|jne|ZF=0|
|5|cmovge|jge|SF 与 OF 相同|
|6|cmovg|jg|SF 与 OF 相同且 ZF=0|

## 逐条跟踪

### halt

机器码 `00`，初始 CC=(1,0,0)。

1. **fetch** byte0=00，icode=0，ifun=0，op=0，max_ifun=0。stat 从 AOK 变为 HLT，立即返回。rA、rB、valC、valP 未重新赋值。
2. **decode** 跳过，valA、valB 不变。
3. **execute** 跳过，valE、cnd 和 CC 不变。
4. **memory_stage** 跳过，valM 和内存不变。
5. **write_back** 跳过，寄存器不变。
6. **update_pc** 跳过，pc 停在 0，主循环记录停机快照。

### nop

机器码 `10`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=10，icode=1，ifun=0。need_reg=0，need_valC=0。rA=F，rB=F，valC=0。next 从 1，valP=1。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 空操作，valE=0，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 1。

### rrmovq %rax, %rbx

机器码 `20 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=20，icode=2，ifun=0。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovle %rax, %rbx（条件不成立）

机器码 `21 03`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=21，icode=2，ifun=1。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=0。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovle %rax, %rbx（条件成立）

机器码 `21 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=21，icode=2，ifun=1。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovl %rax, %rbx（条件不成立）

机器码 `22 03`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=22，icode=2，ifun=2。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=0。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovl %rax, %rbx（条件成立）

机器码 `22 03`，初始 CC=(0, 1, 0)。

1. **fetch** byte0=22，icode=2，ifun=2。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (0, 1, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmove %rax, %rbx（条件不成立）

机器码 `23 03`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=23，icode=2，ifun=3。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=0。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmove %rax, %rbx（条件成立）

机器码 `23 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=23，icode=2，ifun=3。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovne %rax, %rbx（条件成立）

机器码 `24 03`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=24，icode=2，ifun=4。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovne %rax, %rbx（条件不成立）

机器码 `24 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=24，icode=2，ifun=4。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovge %rax, %rbx（条件成立）

机器码 `25 03`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=25，icode=2，ifun=5。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovge %rax, %rbx（条件不成立）

机器码 `25 03`，初始 CC=(0, 1, 0)。

1. **fetch** byte0=25，icode=2，ifun=5。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=0。CC 保持 (0, 1, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovg %rax, %rbx（条件成立）

机器码 `26 03`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=26，icode=2，ifun=6。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=1。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 10。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### cmovg %rax, %rbx（条件不成立）

机器码 `26 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=26，icode=2，ifun=6。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=F → valB=0。
3. **execute** 传送候选值 valA，valE=10，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### irmovq $25, %rbx

机器码 `30 f3 19 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=30，icode=3，ifun=0。need_reg=1，need_valC=1。rA=F，rB=RBX，valC=25。next 从 1 → 2 → 10，valP=10。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 立即数 valC，valE=25，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 25。
6. **update_pc** 选择 valP，pc 从 0 → 10。

### rmmovq %rax, 8(%rbx)

机器码 `40 03 08 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=40，icode=4，ifun=0。need_reg=1，need_valC=1。rA=RAX，rB=RBX，valC=8。next 从 1 → 2 → 10，valP=10。
2. **decode** srcA=RAX → valA=10，srcB=RBX → valB=3。
3. **execute** 写地址 valB+valC，valE=11，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 以 valE 为地址，写入 valA，M[11] 从 99 → 10，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 10。

### mrmovq 8(%rbx), %rax

机器码 `50 03 08 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=50，icode=5，ifun=0。need_reg=1，need_valC=1。rA=RAX，rB=RBX，valC=8。next 从 1 → 2 → 10，valP=10。
2. **decode** srcA=F → valA=0，srcB=RBX → valB=3。
3. **execute** 读地址 valB+valC，valE=11，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 读取 M[valE]，即 M[11]，内存不变，valM=99。
5. **write_back** dstE=F，dstM=RAX。RAX 从 10 → 99。
6. **update_pc** 选择 valP，pc 从 0 → 10。

### addq %rax, %rbx

机器码 `60 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=60，icode=6，ifun=0。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=RBX → valB=3。
3. **execute** b+a，valE=13，cnd=0。a=10，b=3，signA=signB=0。CC 从 (1, 0, 0) → (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 13。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### subq %rax, %rbx

机器码 `61 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=61，icode=6，ifun=1。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=RBX → valB=3。
3. **execute** b−a，valE=-7，cnd=0。a=10，b=3，signA=signB=0。CC 从 (1, 0, 0) → (0, 1, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → -7。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### andq %rax, %rbx

机器码 `62 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=62，icode=6，ifun=2。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=RBX → valB=3。
3. **execute** b AND a，valE=2，cnd=0。a=10，b=3，signA=signB=0。CC 从 (1, 0, 0) → (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 2。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### xorq %rax, %rbx

机器码 `63 03`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=63，icode=6，ifun=3。need_reg=1，need_valC=0。rA=RAX，rB=RBX，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=RBX → valB=3。
3. **execute** b XOR a，valE=9，cnd=0。a=10，b=3，signA=signB=0。CC 从 (1, 0, 0) → (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=RBX，dstM=F。RBX 从 3 → 9。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### jmp 64

机器码 `70 40 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=70，icode=7，ifun=0。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### jle 64（条件不成立）

机器码 `71 40 00 00 00 00 00 00 00`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=71，icode=7，ifun=1。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=0。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 9。

### jle 64（条件成立）

机器码 `71 40 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=71，icode=7，ifun=1。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### jl 64（条件不成立）

机器码 `72 40 00 00 00 00 00 00 00`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=72，icode=7，ifun=2。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=0。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 9。

### jl 64（条件成立）

机器码 `72 40 00 00 00 00 00 00 00`，初始 CC=(0, 1, 0)。

1. **fetch** byte0=72，icode=7，ifun=2。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (0, 1, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### je 64（条件不成立）

机器码 `73 40 00 00 00 00 00 00 00`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=73，icode=7，ifun=3。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=0。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 9。

### je 64（条件成立）

机器码 `73 40 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=73，icode=7，ifun=3。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### jne 64（条件成立）

机器码 `74 40 00 00 00 00 00 00 00`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=74，icode=7，ifun=4。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### jne 64（条件不成立）

机器码 `74 40 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=74，icode=7，ifun=4。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 9。

### jge 64（条件成立）

机器码 `75 40 00 00 00 00 00 00 00`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=75，icode=7，ifun=5。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### jge 64（条件不成立）

机器码 `75 40 00 00 00 00 00 00 00`，初始 CC=(0, 1, 0)。

1. **fetch** byte0=75，icode=7，ifun=5。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=0。CC 保持 (0, 1, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 9。

### jg 64（条件成立）

机器码 `76 40 00 00 00 00 00 00 00`，初始 CC=(0, 0, 0)。

1. **fetch** byte0=76，icode=7，ifun=6。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=1。CC 保持 (0, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### jg 64（条件不成立）

机器码 `76 40 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=76，icode=7，ifun=6。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=F → valB=0。
3. **execute** 无需 ALU 结果，valE=0，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 不读写数据内存，valM=0。
5. **write_back** dstE=F，dstM=F。寄存器不变。
6. **update_pc** 选择 valP，pc 从 0 → 9。

### call 64

机器码 `80 40 00 00 00 00 00 00 00`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=80，icode=8，ifun=0。need_reg=0，need_valC=1。rA=F，rB=F，valC=64。next 从 1 → 9，valP=9。
2. **decode** srcA=F → valA=0，srcB=RSP → valB=512。
3. **execute** 新栈顶 valB−8，valE=504，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 以 valE 为地址，写入 valP（返回地址），M[504] 从 0 → 9，valM=0。
5. **write_back** dstE=RSP，dstM=F。RSP 从 512 → 504。
6. **update_pc** 选择 valC，pc 从 0 → 64。

### ret

机器码 `90`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=90，icode=9，ifun=0。need_reg=0，need_valC=0。rA=F，rB=F，valC=0。next 从 1，valP=1。
2. **decode** srcA=RSP → valA=512，srcB=RSP → valB=512。
3. **execute** 新栈顶 valB+8，valE=520，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 读取 旧栈顶 M[valA]，即 M[512]，内存不变，valM=42。
5. **write_back** dstE=RSP，dstM=F。RSP 从 512 → 520。
6. **update_pc** 选择 valM，pc 从 0 → 42。

### pushq %rax

机器码 `a0 0f`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=A0，icode=A，ifun=0。need_reg=1，need_valC=0。rA=RAX，rB=F，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RAX → valA=10，srcB=RSP → valB=512。
3. **execute** 新栈顶 valB−8，valE=504，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 以 valE 为地址，写入 valA，M[504] 从 0 → 10，valM=0。
5. **write_back** dstE=RSP，dstM=F。RSP 从 512 → 504。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### pushq %rsp

机器码 `a0 4f`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=A0，icode=A，ifun=0。need_reg=1，need_valC=0。rA=RSP，rB=F，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RSP → valA=512，srcB=RSP → valB=512。
3. **execute** 新栈顶 valB−8，valE=504，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 以 valE 为地址，写入 valA，M[504] 从 0 → 512，valM=0。
5. **write_back** dstE=RSP，dstM=F。RSP 从 512 → 504。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### popq %rax

机器码 `b0 0f`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=B0，icode=B，ifun=0。need_reg=1，need_valC=0。rA=RAX，rB=F，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RSP → valA=512，srcB=RSP → valB=512。
3. **execute** 新栈顶 valB+8，valE=520，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 读取 旧栈顶 M[valA]，即 M[512]，内存不变，valM=42。
5. **write_back** dstE=RSP，dstM=RAX。RSP 从 512 → 520，再写 RAX 从 10 → 42。
6. **update_pc** 选择 valP，pc 从 0 → 2。

### popq %rsp

机器码 `b0 4f`，初始 CC=(1, 0, 0)。

1. **fetch** byte0=B0，icode=B，ifun=0。need_reg=1，need_valC=0。rA=RSP，rB=F，valC=0。next 从 1 → 2，valP=2。
2. **decode** srcA=RSP → valA=512，srcB=RSP → valB=512。
3. **execute** 新栈顶 valB+8，valE=520，cnd=0。CC 保持 (1, 0, 0)。
4. **memory_stage** 读取 旧栈顶 M[valA]，即 M[512]，内存不变，valM=42。
5. **write_back** dstE=RSP，dstM=RSP。RSP 从 512 → 520，再写 RSP 从 520 → 42。
6. **update_pc** 选择 valP，pc 从 0 → 2。

## 异常时走到哪一步

- 非法编码如 FF 使 fetch 设置 INS。取指越界由 read_mem 设置 ADR。两者均跳过后五阶段，pc 不变。
- 如果 RSP=0，pushq %rax 的 valE 回绕为 0xfffffffffffffff8。写内存越界，stat 变为 ADR，内存不变。主循环仍调用 write_back，把这个 valE 写入 RSP，随后跳过 update_pc。越界读则返回 0，valM=0，写回仍依指令执行。
