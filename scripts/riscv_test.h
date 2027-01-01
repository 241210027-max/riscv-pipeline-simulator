// Minimal environment for the official riscv-tests: a0 = 0 means pass,
// otherwise a0 holds the number of the failing test case.
#define RVTEST_RV32U
#define TESTNUM gp
#define RVTEST_CODE_BEGIN .text; .globl _start; _start:
#define RVTEST_CODE_END
#define RVTEST_PASS li a0, 0; ecall
#define RVTEST_FAIL mv a0, TESTNUM; ecall
#define RVTEST_DATA_BEGIN .align 4;
#define RVTEST_DATA_END
