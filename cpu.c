#include "cpu_common.h"

/*
 * cpu_common.c 的 main 每轮执行一条指令，依次调用下面的六个函数。
 * 同一个 CPU 结构体会跨指令复用。读代码时注意区分两组字段：
 *   机器状态：pc、reg、memory、stat 和条件码 zf/sf/of，执行完后会记录到 JSON。
 *   中间结果：icode、ifun、rA、rB、val 系列和 cnd，由各阶段按需重写。
 *
 * 可以对照 test/prog1.yo 跟踪地址 0x017 的 addq %rdx, %rax：
 *   60 20 → rA=RDX、rB=RAX → valA=10、valB=3 → valE=13
 *         → 无需访存 → RAX 写入 13 → pc 从 0x017 变为 0x019。
 */

/* 1. 取指：从 pc 开始读机器码，解析本条指令，并算出顺序执行的地址 valP。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    // 越界时 read_mem 返回 0 并设置 ADR。先检查状态，避免把这个 0 当成 halt。
    if (cpu->stat != AOK) return;
    // 高 4 位icode选指令类别，低 4 位ifun选具体功能。
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    // 合法 icode 连续分布在 0x0 到 0xB（I_POPQ）。同一类别再按 ifun 区分：
    // 传送和跳转用 0 表示无条件、1~6 表示六种条件；OPq 用 0~3 选择运算。
    // 其他指令只允许 0。先校验再处理 halt，保证 0x01 会被判为非法指令。
    int op = cpu->icode;
    int max_ifun = 0;
    if (op == I_RRMOVQ || op == I_JMP) max_ifun = 6;
    if (op == I_ALU) max_ifun = 3;
    if (op > I_POPQ || cpu->ifun > max_ifun)
    {
        cpu->stat = INS;
        return;
    }
    if (op == I_HALT)
    {
        // 主循环看到 HLT 后跳过余下阶段，pc 留在 halt 所在地址。
        cpu->stat = HLT;
        return;
    }

    // 指令长度 = 首字节 1 + 可选寄存器字节 1 + 可选常数 8。
    // need_reg 只检查编码中是否有寄存器字节。比如 ret 隐式使用 RSP，
    // 但机器码只有 0x90，不能再读一个字节作为寄存器编号。
    int need_reg = op == I_RRMOVQ || op == I_IRMOVQ || op == I_RMMOVQ ||
                   op == I_MRMOVQ || op == I_ALU || op == I_PUSHQ || op == I_POPQ;
    // valC 在 irmovq 中是立即数，在访存指令中是偏移量，在跳转和调用中是目标地址。
    int need_valC = op == I_IRMOVQ || op == I_RMMOVQ || op == I_MRMOVQ ||
                    op == I_JMP || op == I_CALL;

    /* next 始终指向下一个待读取的字节，取指时保持 pc 不变。 */
    uint64_t next = cpu->pc + 1;
    // 缺少某个字段时使用默认值，避免沿用上一条指令的寄存器编号或常数。
    cpu->rA = cpu->rB = RNONE;
    cpu->valC = 0;
    if (need_reg)
    {
        // 寄存器里的实际数据要到 decode 才读取。
        uint64_t regs = read_mem(cpu, next, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(regs >> 4);
        cpu->rB = (int)(regs & 0xF);
        next++;

        /* irmovq 编码为 F:rB，pushq/popq 为 rA:F，其余均需两个寄存器。 */
        int valid;
        // F 对应 RNONE，只有编码规定的空位才允许写 F。
        if (op == I_IRMOVQ)
            valid = cpu->rA == RNONE && cpu->rB != RNONE;
        else if (op == I_PUSHQ || op == I_POPQ)
            valid = cpu->rA != RNONE && cpu->rB == RNONE;
        else
            valid = cpu->rA != RNONE && cpu->rB != RNONE;
        if (!valid)
        {
            cpu->stat = INS;
            return;
        }
    }

    if (need_valC)
    {
        // 此时 next 对 jXX/call 是 pc+1，对 irmovq/rmmovq/mrmovq 是 pc+2。
        // read_mem 按小端序组合这 8 个字节，例如 0A 00 ... 00 表示 10。
        cpu->valC = read_mem(cpu, next, 8);
        if (cpu->stat != AOK) return;
        next += 8;
    }
    // 即使将要跳转，也保留顺序地址。call 会把它作为返回地址压栈。
    cpu->valP = next;
}

/* 2. 译码：先选实际要读的寄存器编号 srcA/srcB，再把旧值保存到 valA/valB。 */
void decode(CPU *cpu)
{
    // 默认两个输入都不用。例如 irmovq 的值已在 valC 中，目标寄存器的旧值无用。
    int srcA = RNONE, srcB = RNONE;

    switch (cpu->icode)
    {
    case I_RRMOVQ:
        // rrmovq 和 cmovXX 都从 rA 取数据。是否覆盖 rB，留到写回时决定。
        srcA = cpu->rA;
        break;
    case I_RMMOVQ:
    case I_ALU:
        // rmmovq 用 A 提供待写数据、B 提供基址；OPq 用 A 和 B 做运算。
        srcA = cpu->rA;
        srcB = cpu->rB;
        break;
    case I_MRMOVQ:
        srcB = cpu->rB;  // rA 是目标寄存器
        break;
    case I_PUSHQ:
        // 即使是 pushq %rsp，valA 也会保留压栈前的 RSP，供访存阶段写入。
        srcA = cpu->rA;
        srcB = RSP;
        break;
    case I_CALL:
        srcB = RSP;      // 返回地址已保存在 valP 中
        break;
    case I_POPQ:
    case I_RET:
        // valA 用作旧栈顶地址，valB 用于计算新栈指针。
        srcA = RSP;
        srcB = RSP;
        break;
    default:
        break;  // 其余指令无需读取寄存器
    }

    // RNONE 是占位编号。没有输入的通路直接提供 0，不依赖 reg[15] 的内容。
    cpu->valA = srcA == RNONE ? 0 : cpu->reg[srcA];
    cpu->valB = srcB == RNONE ? 0 : cpu->reg[srcB];
}

/*
 * 3. 执行：valE 可表示要写回的数据、访存地址或新栈指针。
 * cnd 只供条件传送和跳转使用。条件码则要跨指令保留，只有 OPq 会更新。
 */
void execute(CPU *cpu)
{
    cpu->valE = 0;
    cpu->cnd = 0;

    switch (cpu->icode)
    {
    case I_RRMOVQ:
        // 先准备候选值。ifun=0 时 check_cond 恒为真，对应 rrmovq。
        // 例如 cmove 的 ifun=3，直接读取已有 ZF，条件不成立时写回阶段跳过 rB。
        cpu->valE = cpu->valA;
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_JMP:
        // jXX 与 cmovXX 共用条件表。比如 jne 的 ifun=4，cnd 取 !ZF。
        // 这里只做判断，目标地址由 update_pc 选择。
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_IRMOVQ:
        cpu->valE = cpu->valC;
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        cpu->valE = cpu->valB + cpu->valC;  // 基址 + 偏移量
        break;
    case I_PUSHQ:
    case I_CALL:
        // 栈向低地址增长，一个 64 位值占 8 字节。先算新栈顶，稍后再写回 RSP。
        cpu->valE = cpu->valB - 8;
        break;
    case I_POPQ:
    case I_RET:
        // valE 是弹栈后的新栈顶。需要读取的数据仍位于 valA 指向的旧栈顶。
        cpu->valE = cpu->valB + 8;
        break;
    case I_ALU:
    {
        // OPq rA, rB 把结果写回 rB。例如 subq %rax, %rbx 计算 RBX - RAX。
        // uint64_t 的加减按 2^64 回绕，保留低 64 位，避免 C 有符号溢出的未定义行为。
        uint64_t a = cpu->valA, b = cpu->valB;
        switch (cpu->ifun)
        {
        case 0: cpu->valE = b + a; break;
        case 1: cpu->valE = b - a; break;
        case 2: cpu->valE = b & a; break;
        case 3: cpu->valE = b ^ a; break;
        }

        // 第 63 位是补码符号位。无符号数右移 63 位后只剩 0 或 1。
        // ZF 检查结果是否为零，SF 保存结果符号位。先清 OF，andq/xorq 保持为 0。
        int signA = a >> 63, signB = b >> 63;
        cpu->zf = cpu->valE == 0;
        cpu->sf = cpu->valE >> 63;
        cpu->of = 0;
        // 加法溢出：两个操作数同号，结果却变号。
        if (cpu->ifun == 0)
            cpu->of = (signB == signA) && (cpu->sf != signB);
        // 减法溢出：B 与 A 异号，结果的符号又与被减数 B 不同。
        else if (cpu->ifun == 1)
            cpu->of = (signB != signA) && (cpu->sf != signB);
        break;
    }
    default:
        break;
    }
}

/*
 * 4. 访存：这里读写的是程序数据，每次 8 字节。指令本身已在 fetch 中读取。
 * read_mem/write_mem 负责小端序和越界检查。越界时设置 ADR，读返回 0，写被拦截。
 * valM 只保存读出的数据。写内存或不访存时，valM 保持下面的默认值 0。
 */
void memory_stage(CPU *cpu)
{
    cpu->valM = 0;

    switch (cpu->icode)
    {
    case I_RMMOVQ:
    case I_PUSHQ:
        // 两条指令都把 valA 写到 valE。前者的地址是基址加偏移，后者是新栈顶。
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;
    case I_CALL:
        write_mem(cpu, cpu->valE, 8, cpu->valP);  // 保存返回地址
        break;
    case I_MRMOVQ:
        // valE 是地址，valM 才是要送往目标寄存器 rA 的数据。
        cpu->valM = read_mem(cpu, cpu->valE, 8);
        break;
    case I_POPQ:
    case I_RET:
        // 从旧栈顶读取，valE 已经是弹栈后的地址。
        cpu->valM = read_mem(cpu, cpu->valA, 8);
        break;
    default:
        break;
    }
}

/*
 * 5. 写回：dstE 接收执行结果 valE，dstM 接收内存读数 valM。
 * 两个目标分别选择，RNONE 表示这一路不写。普通指令最多写一个，popq 可以写两个。
 * 按实验规定，即使上一阶段访存越界，主循环仍调用本函数，然后跳过 update_pc。
 */
void write_back(CPU *cpu)
{
    int dstE = RNONE, dstM = RNONE;

    switch (cpu->icode)
    {
    case I_RRMOVQ:
        // 条件不成立时，dstE 留在 RNONE，rB 的旧值就能保留下来。
        if (cpu->cnd) dstE = cpu->rB;
        break;
    case I_IRMOVQ:
    case I_ALU:
        // 立即数和 ALU 结果都通过 valE 送到 rB。
        dstE = cpu->rB;
        break;
    case I_MRMOVQ:
        // mrmovq D(rB), rA 中 rB 是基址寄存器，rA 接收内存数据。
        dstM = cpu->rA;
        break;
    case I_PUSHQ:
    case I_CALL:
    case I_RET:
        // 这三条指令都只写回新栈指针。ret 读出的 valM 将直接交给 PC。
        dstE = RSP;
        break;
    case I_POPQ:
        dstE = RSP;
        dstM = cpu->rA;
        break;
    default:
        break;
    }

    // 两次写回的顺序决定了 popq %rsp 的结果。
    if (dstE != RNONE) cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE) cpu->reg[dstM] = cpu->valM;
}

/*
 * 6. 更新 PC：选择下一轮 fetch 的起始地址。主循环只在 stat 为 AOK 时调用。
 * 因此 halt、非法指令和地址越界都会让 pc 停在当前指令。
 */
void update_pc(CPU *cpu)
{
    switch (cpu->icode)
    {
    case I_CALL:
        // 返回地址 valP 已压栈，现在转到被调用函数的入口。
        cpu->pc = cpu->valC;
        break;
    case I_JMP:
        // jmp 的 cnd 恒为 1。条件跳转成立时去目标地址，否则读紧随其后的指令。
        // test/asum.yo 的 0x087 处是 jne：ZF=0 回到 0x077，ZF=1 前进到 0x090。
        cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
        break;
    case I_RET:
        // 旧栈顶保存着调用者的返回地址。RSP 已更新，直接使用之前读出的 valM。
        cpu->pc = cpu->valM;
        break;
    default:
        // 其余指令都顺序执行。cmovXX 只影响寄存器写回，不改变控制流。
        cpu->pc = cpu->valP;
        break;
    }
}
