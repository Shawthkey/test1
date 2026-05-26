/**
 * minirvEMU - RISC-V RV32E 核心框架
 * 支持: add, addi, lui, lw, lbu, sw, sb, jalr
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define NREG 16
#define MEM_SIZE 4096

#define OPCODE(inst) ((inst) & 0x7F)
#define RD(inst)     (((inst) >> 7) & 0x1F)
#define FUNCT3(inst) (((inst) >> 12) & 0x7)
#define RS1(inst)    (((inst) >> 15) & 0x1F)
#define RS2(inst)    (((inst) >> 20) & 0x1F)
#define FUNCT7(inst) (((inst) >> 25) & 0x7F)

#define IMM_I(inst)  (((inst) & 0x80000000) ? \
                      ((int32_t)(((inst) >> 20) | 0xFFFFF000)) : \
                      ((int32_t)((inst) >> 20) & 0xFFF))
#define IMM_S(inst)  (((inst) & 0x80000000) ? \
                      ((int32_t)(((((inst) >> 25) << 5) | (((inst) >> 7) & 0x1F)) | 0xFFFFF000)) : \
                      ((int32_t)((((inst) >> 25) << 5) | (((inst) >> 7) & 0x1F))))
#define IMM_U(inst)  ((inst) & 0xFFFFF000)

enum {
  OPCODE_LOAD   = 0x03,
  OPCODE_STORE  = 0x23,
  OPCODE_OP_IMM = 0x13,
  OPCODE_LUI    = 0x37,
  OPCODE_OP     = 0x33,
  OPCODE_JALR   = 0x67,
};

typedef struct {
  uint32_t reg[NREG];
  uint8_t  mem[MEM_SIZE];
  uint32_t pc;
} CPU_State;

static CPU_State cpu;
static int halt_flag;
static int step_count;

static uint32_t mem_read_word(uint32_t addr) {
  return ((uint32_t)cpu.mem[addr]) |
         ((uint32_t)cpu.mem[addr + 1] << 8) |
         ((uint32_t)cpu.mem[addr + 2] << 16) |
         ((uint32_t)cpu.mem[addr + 3] << 24);
}

static uint32_t mem_read_byte(uint32_t addr) {
  return (uint32_t)cpu.mem[addr];
}

static void mem_write_word(uint32_t addr, uint32_t data) {
  cpu.mem[addr]     = data & 0xFF;
  cpu.mem[addr + 1] = (data >> 8) & 0xFF;
  cpu.mem[addr + 2] = (data >> 16) & 0xFF;
  cpu.mem[addr + 3] = (data >> 24) & 0xFF;
}

static void mem_write_byte(uint32_t addr, uint8_t data) {
  cpu.mem[addr] = data;
}

static uint32_t fetch(void) {
  uint32_t inst = mem_read_word(cpu.pc);
  cpu.pc += 4;
  return inst;
}

static void execute(uint32_t inst) {
  uint32_t opcode = OPCODE(inst);
  uint32_t rd = RD(inst), rs1 = RS1(inst), rs2 = RS2(inst);
  uint32_t funct3 = FUNCT3(inst);

#define WR(r, v) do { if ((r) != 0) cpu.reg[(r)] = (v); } while (0)

  switch (opcode) {
    case OPCODE_OP_IMM:
      if (funct3 == 0) WR(rd, (uint32_t)((int32_t)cpu.reg[rs1] + IMM_I(inst)));
      break;

    case OPCODE_LUI:
      WR(rd, IMM_U(inst));
      break;

    case OPCODE_OP:
      if (funct3 == 0 && FUNCT7(inst) == 0)
        WR(rd, (uint32_t)((int32_t)cpu.reg[rs1] + (int32_t)cpu.reg[rs2]));
      break;

    case OPCODE_LOAD:
      if (funct3 == 2) {
        /* lw */
        WR(rd, mem_read_word(cpu.reg[rs1] + (uint32_t)IMM_I(inst)));
      } else if (funct3 == 4) {
        /* lbu - 加载字节并零扩展 */
        WR(rd, mem_read_byte(cpu.reg[rs1] + (uint32_t)IMM_I(inst)));
      }
      break;

    case OPCODE_STORE:
      if (funct3 == 2) {
        /* sw */
        mem_write_word(cpu.reg[rs1] + (uint32_t)IMM_S(inst), cpu.reg[rs2]);
      } else if (funct3 == 0) {
        /* sb - 存储低字节 */
        mem_write_byte(cpu.reg[rs1] + (uint32_t)IMM_S(inst), cpu.reg[rs2] & 0xFF);
      }
      break;

    case OPCODE_JALR: {
      uint32_t target = (cpu.reg[rs1] + (uint32_t)IMM_I(inst)) & ~1;
      WR(rd, cpu.pc);
      cpu.pc = target;
      break;
    }

    default:
      halt_flag = 1;
      break;
  }

#undef WR
}

static void init_cpu(void) {
  memset(&cpu, 0, sizeof(cpu));
  halt_flag = 0;
  step_count = 0;
  cpu.pc = 0;
}

/* ========== 指令编码辅助 ========== */
static uint32_t enc_addi(uint32_t rd, uint32_t rs1, int32_t imm) {
  return ((imm & 0xFFF) << 20) | (rs1 << 15) | (0 << 12) | (rd << 7) | OPCODE_OP_IMM;
}
static uint32_t enc_lui(uint32_t rd, uint32_t imm) {
  return (imm & 0xFFFFF000) | (rd << 7) | OPCODE_LUI;
}
static uint32_t enc_add(uint32_t rd, uint32_t rs1, uint32_t rs2) {
  return (0 << 25) | (rs2 << 20) | (rs1 << 15) | (0 << 12) | (rd << 7) | OPCODE_OP;
}
static uint32_t enc_lw(uint32_t rd, uint32_t rs1, int32_t imm) {
  return ((imm & 0xFFF) << 20) | (rs1 << 15) | (2 << 12) | (rd << 7) | OPCODE_LOAD;
}
static uint32_t enc_lbu(uint32_t rd, uint32_t rs1, int32_t imm) {
  return ((imm & 0xFFF) << 20) | (rs1 << 15) | (4 << 12) | (rd << 7) | OPCODE_LOAD;
}
static uint32_t enc_sw(uint32_t rs2, uint32_t rs1, int32_t imm) {
  uint32_t imm_11_5 = (imm & 0xFE0) << 20;
  uint32_t imm_4_0  = (imm & 0x1F) << 7;
  return imm_11_5 | (rs2 << 20) | (rs1 << 15) | (2 << 12) | imm_4_0 | OPCODE_STORE;
}
static uint32_t enc_sb(uint32_t rs2, uint32_t rs1, int32_t imm) {
  uint32_t imm_11_5 = (imm & 0xFE0) << 20;
  uint32_t imm_4_0  = (imm & 0x1F) << 7;
  return imm_11_5 | (rs2 << 20) | (rs1 << 15) | (0 << 12) | imm_4_0 | OPCODE_STORE;
}
static uint32_t enc_jalr(uint32_t rd, uint32_t rs1, int32_t imm) {
  return ((imm & 0xFFF) << 20) | (rs1 << 15) | (0 << 12) | (rd << 7) | OPCODE_JALR;
}
static uint32_t enc_halt(void) { return 0xFFFFFFFF; }

/* ========== 加载指令到内存 ========== */
static void load_inst(uint32_t addr, uint32_t inst) {
  mem_write_word(addr, inst);
}

/* ========== 打印状态 ========== */
static void print_state(void) {
  printf("  [Step %d] PC=0x%08x\n", step_count, cpu.pc);
  for (int i = 0; i < NREG; i++) {
    if (cpu.reg[i] != 0 || i == 0)
      printf("    x%-2d = 0x%08x (%d)\n", i, cpu.reg[i], (int32_t)cpu.reg[i]);
  }
}

/* ========== lbu + sb 专项测试 ========== */
static void test_lbu_sb(void) {
  printf("\n========== 测试 lbu / sb ==========\n\n");

  init_cpu();
  uint32_t addr = 0;

  /* 基地址 x1 = 0x100 */
  load_inst(addr, enc_addi(1, 0, 0x100)); addr += 4;

  /* x2 = 0xABCD1234 (测试数据) */
  load_inst(addr, enc_lui(2, 0xABCD1000)); addr += 4;
  load_inst(addr, enc_addi(2, 2, 0x234)); addr += 4;

  /* 先用 sw 把 0xABCD1234 存到 0x100 (小端序: 34 12 CD AB) */
  load_inst(addr, enc_sw(2, 1, 0)); addr += 4;

  /* 用 sb 只覆盖低字节: M[0x100] = x2[7:0] = 0x34 -> 本来就是这个值，改为 x3 = 0xFF */
  load_inst(addr, enc_addi(3, 0, 0xFF)); addr += 4;   /* x3 = 0xFF */
  load_inst(addr, enc_sb(3, 1, 0)); addr += 4;         /* M[0x100] = 0xFF */

  /* 再用 sb 写 M[0x101] = 0x56 */
  load_inst(addr, enc_addi(3, 0, 0x56)); addr += 4;   /* x3 = 0x56 */
  load_inst(addr, enc_sb(3, 1, 1)); addr += 4;         /* M[0x101] = 0x56 */

  /* lbu x4, 0(x1) -> 应读到 0xFF (零扩展) */
  load_inst(addr, enc_lbu(4, 1, 0)); addr += 4;

  /* lbu x5, 1(x1) -> 应读到 0x56 (零扩展) */
  load_inst(addr, enc_lbu(5, 1, 1)); addr += 4;

  /* lbu x6, 2(x1) -> 应读到 0xCD (零扩展，未被 sb 覆盖) */
  load_inst(addr, enc_lbu(6, 1, 2)); addr += 4;

  /* halt */
  load_inst(addr, enc_halt()); addr += 4;

  while (!halt_flag) {
    step_count++;
    uint32_t inst = mem_read_word(cpu.pc);
    printf("Fetch: PC=0x%04x, inst=0x%08x\n", cpu.pc, inst);
    execute(inst);
    cpu.pc += 4;  /* execute 里的 jalr 会改 pc，但这里没用 jalr，手动补 */
    print_state();
  }

  /* 验证 */
  printf("\n内存验证 (0x100~0x103):\n");
  printf("  0x100: 0x%02x (应为 0xFF)\n", cpu.mem[0x100]);
  printf("  0x101: 0x%02x (应为 0x56)\n", cpu.mem[0x101]);
  printf("  0x102: 0x%02x (应为 0xCD)\n", cpu.mem[0x102]);
  printf("  0x103: 0x%02x (应为 0xAB)\n", cpu.mem[0x103]);

  printf("\n寄存器验证:\n");
  printf("  x4 = 0x%08x (lbu 0x100, 应为 0x000000FF)\n", cpu.reg[4]);
  printf("  x5 = 0x%08x (lbu 0x101, 应为 0x00000056)\n", cpu.reg[5]);
  printf("  x6 = 0x%08x (lbu 0x102, 应为 0x000000CD)\n", cpu.reg[6]);
}

int main(int argc, char *argv[]) {
  test_lbu_sb();
  return 0;
}
