/**
 * sEMU - Simple Emulator (指令集模拟器) + 参数化传参
 *
 * 运行方式: ./semu <N>
 *   例如: ./semu 10   → 输出 55
 *         ./semu 15   → 输出 120
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>   /* for atoi() */

#define NREG 8
#define NMEM 32

#define OPCODE(inst) (((inst) >> 28) & 0xF)
#define RD(inst)     (((inst) >> 24) & 0xF)
#define RS1(inst)    (((inst) >> 20) & 0xF)
#define RS2(inst)    (((inst) >> 16) & 0xF)
#define IMM(inst)    ((int16_t)((inst) & 0xFFFF))

#define INST(op, rd, rs1, rs2, imm) \
  ((uint32_t)(((op) << 28) | ((rd) << 24) | ((rs1) << 20) | ((rs2) << 16) | ((uint16_t)(imm))))

enum {
  OP_MOV  = 0,
  OP_ADD  = 1,
  OP_ADDI = 2,
  OP_BNE  = 3,
  OP_HLT  = 4,
  OP_OUT  = 5,
};

typedef struct {
  int32_t  reg[NREG];
  uint32_t mem[NMEM];
  int      pc;
} CPU_State;

static CPU_State cpu;
static int halt_flag = 0;

/**
 * 数列求和程序 (参数化版本)
 *
 * 输入: r0 = N (由sEMU在程序启动前设置)
 * 输出: r0 = sum = 1+2+...+N (通过OUT指令输出)
 *
 * 寄存器分配:
 *   r0 = N (输入参数, 之后复用为sum)
 *   r1 = i (计数器)
 *   r2 = N的副本 (用于循环比较, 因为r0要存sum)
 *   r7 = 0 (恒为0, 用于ADD实现MOV)
 *
 * PC=0: ADD  r2, r0, r7   ; r2 = N (保存参数, 因为r0要存sum)
 * PC=1: MOV  r0, 0        ; sum = 0
 * PC=2: MOV  r1, 0        ; i = 0
 * PC=3: ADDI r1, r1, 1    ; i++              <-- loop
 * PC=4: ADD  r0, r0, r1   ; sum += i
 * PC=5: BNE  r1, r2, -2   ; if (i != N) goto PC=3
 * PC=6: OUT  r0           ; 输出 sum
 * PC=7: HLT               ; 停机
 */
static void load_sum_program() {
  cpu.mem[0] = INST(OP_ADD,  2, 0, 7,  0);   /* r2 = r0 + r7 = N + 0 = N */
  cpu.mem[1] = INST(OP_MOV,  0, 0, 0,  0);   /* r0 = 0 (sum) */
  cpu.mem[2] = INST(OP_MOV,  1, 0, 0,  0);   /* r1 = 0 (i) */
  cpu.mem[3] = INST(OP_ADDI, 1, 1, 0,  1);   /* i++ */
  cpu.mem[4] = INST(OP_ADD,  0, 0, 1,  0);   /* sum += i */
  cpu.mem[5] = INST(OP_BNE,  0, 1, 2, -2);   /* if i!=N goto PC=3 */
  cpu.mem[6] = INST(OP_OUT,  0, 0, 0,  0);   /* out r0 */
  cpu.mem[7] = INST(OP_HLT,  0, 0, 0,  0);   /* halt */
}

static void execute_once() {
  uint32_t inst = cpu.mem[cpu.pc];
  cpu.pc++;

  int      op  = OPCODE(inst);
  int      rd  = RD(inst);
  int      rs1 = RS1(inst);
  int      rs2 = RS2(inst);
  int16_t  imm = IMM(inst);

  switch (op) {
    case OP_MOV:
      cpu.reg[rd] = imm;
      break;
    case OP_ADD:
      cpu.reg[rd] = cpu.reg[rs1] + cpu.reg[rs2];
      break;
    case OP_ADDI:
      cpu.reg[rd] = cpu.reg[rs1] + imm;
      break;
    case OP_BNE:
      if (cpu.reg[rs1] != cpu.reg[rs2]) {
        cpu.pc += (imm - 1);
      }
      break;
    case OP_HLT:
      halt_flag = 1;
      break;
    case OP_OUT:
      printf("%d\n", cpu.reg[rs1]);
      break;
    default:
      fprintf(stderr, "sEMU ERROR: 未知 opcode=%d, pc=%d\n", op, cpu.pc - 1);
      halt_flag = 1;
      break;
  }
}

static void init_cpu(int n) {
  memset(&cpu, 0, sizeof(cpu));
  halt_flag = 0;
  
  /* ====== 运行时环境: 将参数放入r0 ====== */
  cpu.reg[0] = n;   /* ABI约定: 参数通过r0传递 */
  
  load_sum_program();
  cpu.pc = 0;
}

int main(int argc, char *argv[]) {
  /* 参数检查 */
  if (argc != 2) {
    fprintf(stderr, "用法: %s <N>\n", argv[0]);
    fprintf(stderr, "例如: %s 10\n", argv[0]);
    return 1;
  }

  int n = atoi(argv[1]);
  if (n < 0) {
    fprintf(stderr, "错误: N必须是非负整数\n");
    return 1;
  }

  init_cpu(n);

  /* 执行直到停机 */
  while (!halt_flag) {
    execute_once();
  }

  /* 验证 */
  int expected = n * (n + 1) / 2;
  if (cpu.reg[0] != expected) {
    fprintf(stderr, "错误: 结果=%d, 期望=%d\n", cpu.reg[0], expected);
    return 1;
  }

  return 0;
}
