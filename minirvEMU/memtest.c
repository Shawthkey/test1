/**
 * minirvEMU - RISC-V RV32E 核心框架
 * 支持: add, addi, lui, lw, lbu, sw, sb, jalr, ebreak
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#define NREG 32
#define MEM_SIZE (512 * 1024)   /* 512KB */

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
  OPCODE_SYSTEM = 0x73,   /* ECALL/EBREAK/CSRR */
};

/* ebreak 指令编码 */
#define EBREAK_INST 0x00100073

typedef struct {
  uint32_t reg[NREG];
  uint8_t  mem[MEM_SIZE];
  uint32_t pc;
} CPU_State;

static CPU_State cpu;
static int halt_flag;
static uint64_t inst_count = 0;

static uint32_t mem_read_word(uint32_t addr) {
  if (addr + 3 >= MEM_SIZE) {
    fprintf(stderr, "\n[SEGFAULT] word read at 0x%08x (PC=0x%08x)\n", addr, cpu.pc);
    halt_flag = 1;
    return 0;
  }
  return ((uint32_t)cpu.mem[addr]) |
         ((uint32_t)cpu.mem[addr + 1] << 8) |
         ((uint32_t)cpu.mem[addr + 2] << 16) |
         ((uint32_t)cpu.mem[addr + 3] << 24);
}

static uint32_t mem_read_byte(uint32_t addr) {
  if (addr >= MEM_SIZE) {
    fprintf(stderr, "\n[SEGFAULT] byte read at 0x%08x (PC=0x%08x)\n", addr, cpu.pc);
    halt_flag = 1;
    return 0;
  }
  return (uint32_t)cpu.mem[addr];
}

static void mem_write_word(uint32_t addr, uint32_t data) {
  if (addr + 3 >= MEM_SIZE) {
    fprintf(stderr, "\n[SEGFAULT] word write at 0x%08x (PC=0x%08x)\n", addr, cpu.pc);
    halt_flag = 1;
    return;
  }
  cpu.mem[addr]     = data & 0xFF;
  cpu.mem[addr + 1] = (data >> 8) & 0xFF;
  cpu.mem[addr + 2] = (data >> 16) & 0xFF;
  cpu.mem[addr + 3] = (data >> 24) & 0xFF;
}

static void mem_write_byte(uint32_t addr, uint8_t data) {
  if (addr >= MEM_SIZE) {
    fprintf(stderr, "\n[SEGFAULT] byte write at 0x%08x (PC=0x%08x)\n", addr, cpu.pc);
    halt_flag = 1;
    return;
  }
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
      if (funct3 == 2)      WR(rd, mem_read_word(cpu.reg[rs1] + (uint32_t)IMM_I(inst)));
      else if (funct3 == 4) WR(rd, mem_read_byte(cpu.reg[rs1] + (uint32_t)IMM_I(inst)));
      break;

    case OPCODE_STORE:
      if (funct3 == 2)      mem_write_word(cpu.reg[rs1] + (uint32_t)IMM_S(inst), cpu.reg[rs2]);
      else if (funct3 == 0) mem_write_byte(cpu.reg[rs1] + (uint32_t)IMM_S(inst), cpu.reg[rs2] & 0xFF);
      break;

    case OPCODE_JALR: {
      uint32_t target = (cpu.reg[rs1] + (uint32_t)IMM_I(inst)) & ~1;
      WR(rd, cpu.pc);
      cpu.pc = target;
      break;
    }

    case OPCODE_SYSTEM:
      /* ECALL/EBREAK: funct3=0, 区分靠 imm[11:0] */
      if (funct3 == 0) {
        uint32_t imm = (inst >> 20) & 0xFFF;
        if (imm == 1) {
          /* EBREAK: 程序结束 */
          halt_flag = 1;
        }
        /* imm == 0 是 ECALL，也 halt */
      }
      break;

    default:
      fprintf(stderr, "\n[UNKNOWN] opcode 0x%02x at PC=0x%08x, inst=0x%08x\n", 
              opcode, cpu.pc - 4, inst);
      halt_flag = 1;
      break;
  }

#undef WR
}

static void init_cpu(void) {
  memset(&cpu, 0, sizeof(cpu));
  halt_flag = 0;
  cpu.pc = 0;
}

/* ============================================================
 * 加载 v3.0 hex words addressed 格式文件到内存
 * ============================================================ */
static int load_hex_file(const char *filename) {
  FILE *fp = fopen(filename, "r");
  if (!fp) {
    perror("fopen");
    return -1;
  }

  char line[1024];
  int line_no = 0;

  /* 跳过文件头 */
  if (fgets(line, sizeof(line), fp)) {
    line_no++;
    if (strstr(line, "v3.0 hex words addressed") != NULL) {
      /* 是文件头，继续 */
    } else {
      rewind(fp);
      line_no = 0;
    }
  }

  while (fgets(line, sizeof(line), fp)) {
    line_no++;

    /* 去掉换行符 */
    line[strcspn(line, "\r\n")] = '\0';

    /* 跳过空行 */
    if (strlen(line) == 0) continue;

    /* 找到冒号分隔地址和数据 */
    char *colon = strchr(line, ':');
    if (!colon) continue;

    *colon = '\0';
    unsigned int base_addr;
    if (sscanf(line, "%x", &base_addr) != 1) continue;

    /* 用 strtok 解析 colon 后面的 hex words */
    char *token = strtok(colon + 1, " \t\r\n");
    int word_count = 0;

    while (token != NULL) {
      /* 验证是合法的 hex */
      char *endptr;
      unsigned long word = strtoul(token, &endptr, 16);
      if (*endptr != '\0') {
        token = strtok(NULL, " \t\r\n");
        continue;
      }

      uint32_t addr = base_addr + word_count * 4;

      /* 跳过超出内存范围的地址 */
      if (addr + 3 >= MEM_SIZE) {
        break;
      }

      /* 小端序存储 */
      cpu.mem[addr]     = word & 0xFF;
      cpu.mem[addr + 1] = (word >> 8) & 0xFF;
      cpu.mem[addr + 2] = (word >> 16) & 0xFF;
      cpu.mem[addr + 3] = (word >> 24) & 0xFF;

      word_count++;
      token = strtok(NULL, " \t\r\n");
    }
  }

  fclose(fp);
  return 0;
}

/* ============================================================
 * 在指定地址写入 ebreak 指令
 * ============================================================ */
static void inject_ebreak(uint32_t addr) {
  if (addr + 3 >= MEM_SIZE) {
    fprintf(stderr, "Cannot inject ebreak: address 0x%08x out of bounds\n", addr);
    return;
  }
  cpu.mem[addr]     = EBREAK_INST & 0xFF;
  cpu.mem[addr + 1] = (EBREAK_INST >> 8) & 0xFF;
  cpu.mem[addr + 2] = (EBREAK_INST >> 16) & 0xFF;
  cpu.mem[addr + 3] = (EBREAK_INST >> 24) & 0xFF;
  printf("Injected ebreak (0x%08x) at address 0x%08x\n", EBREAK_INST, addr);
}

/* 调试：打印寄存器状态 */
static void dump_regs(void) {
  printf("PC=0x%08x  ", cpu.pc);
  for (int i = 0; i < NREG; i++) {
    printf("x%d=0x%08x ", i, cpu.reg[i]);
    if (i == 7) printf("\n            ");
  }
  printf("\n");
}

int main(int argc, char *argv[]) {
  init_cpu();

  const char *hexfile = (argc > 1) ? argv[1] : "mem.hex";
  if (load_hex_file(hexfile) != 0) {
    fprintf(stderr, "Failed to load %s\n", hexfile);
    return 1;
  }

  /* ============================================================
   * 在程序结束位置注入 ebreak 指令
   * 
   * 根据程序分析，选择在 halt/exit 附近插入 ebreak。
   * 这里选择 0x00498，这是代码区域末尾，
   * 原指令是 000080e7 (jalr x1, 0(x1))。
   * 
   * 如果程序正常执行流经过这里，就会触发 ebreak。
   * 
   * 注意：ebreak 编码 = 0x00100073
   *   小端序存储: 73 00 10 00
   * ============================================================ */
  uint32_t ebreak_addr = 0x00498;
  inject_ebreak(ebreak_addr);

  /* 可选：在另一个可能的结束点也注入 ebreak */
  /* inject_ebreak(0x01000); */

  /* 验证加载 */
  printf("First 16 bytes: ");
  for (int i = 0; i < 16; i++) printf("%02x ", cpu.mem[i]);
  printf("\n");
  printf("ebreak at 0x%08x: ", ebreak_addr);
  for (int i = 0; i < 4; i++) printf("%02x ", cpu.mem[ebreak_addr + i]);
  printf("=> 0x%08x\n", mem_read_word(ebreak_addr));

  /* 执行 */
  while (!halt_flag && inst_count < 100000000) {
    uint32_t inst = fetch();
    execute(inst);
    inst_count++;

    /* 每 1000 万条指令打印一次进度 */
    if (inst_count % 10000000 == 0) {
      printf("[%10lu] PC=0x%08x\n", inst_count, cpu.pc);
    }
  }

  /* ============================================================
   * 程序结束判断
   * ============================================================ */
  printf("\n========================================\n");

  if (halt_flag) {
    /* 检查最后执行的指令是否是 ebreak */
    uint32_t last_inst = mem_read_word(cpu.pc - 4);
    if (last_inst == EBREAK_INST) {
      /* 是 ebreak，检查 a0 (x10) 寄存器 */
      uint32_t a0 = cpu.reg[10];  /* x10 = a0 */
      if (a0 == 0) {
        printf("HIT GOOD TRAP\n");
      } else {
        printf("HIT BAD TRAP (a0 = %d / 0x%08x)\n", a0, a0);
      }
    } else {
      printf("Halted by unknown opcode or error\n");
      printf("Last PC = 0x%08x, last inst = 0x%08x\n", cpu.pc - 4, last_inst);
    }
  } else {
    printf("Instruction limit reached\n");
  }

  printf("Total instructions: %lu\n", inst_count);
  printf("Final PC: 0x%08x\n", cpu.pc);
  dump_regs();

  return 0;
}
