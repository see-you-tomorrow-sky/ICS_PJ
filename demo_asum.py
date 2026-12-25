"""运行当前项目的 CPU，展示 asum.yo 的控制流。加 --all 查看每一条指令。"""
import argparse
import json
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--all", action="store_true", help="显示全部步骤")
args = parser.parse_args()
root = Path(__file__).resolve().parent
program = (root / "test/asum.yo").read_bytes()

# 右侧汇编注释只用于展示。执行顺序和寄存器值都来自模拟器的实际输出。
instructions = {}
for line in program.decode().splitlines():
    code, _, comment = line.partition("|")
    addr, _, data = code.partition(":")
    if data.strip():
        asm = comment.split("#")[0].split(":")[-1]
        instructions[int(addr, 16)] = " ".join(asm.split())

subprocess.run(["make", "-s", "cpu"], cwd=root, check=True)
result = subprocess.run([root / "cpu"], input=program, stdout=subprocess.PIPE, check=True)
states = json.loads(result.stdout)
print("Step  PC     Instruction            Next   RSI  ZF    RSP             RAX")
# 快照记录指令执行后的 PC。上一条快照里的 PC 就是当前指令的地址。
pc = 0
for step, state in enumerate(states, 1):
    asm = instructions.get(pc, "?")
    reg = state["REG"]
    next_pc = state["PC"]
    if args.all or asm.startswith(("call", "j", "ret")) or state["STAT"] != 1:
        target = f"{next_pc:#05x}" if state["STAT"] == 1 else "  -  "
        print(f"{step:4}  {pc:#05x}  {asm:21}  {target}  {reg['rsi']:3}  "
              f"{state['CC']['ZF']:2}  {reg['rsp']:#05x}  {reg['rax']:#14x}")
    pc = next_pc
status = {1: "AOK", 2: "HLT", 3: "ADR", 4: "INS"}
print(f"Steps = {len(states)}    STAT = {status[states[-1]['STAT']]}")
