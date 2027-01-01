# Sort 8 words with bubble sort, then return the smallest * 1000 + largest.
# Expected a0 = 1091.
.globl _start
_start:
    li   s0, 1024            # array base
    li   t0, 64
    sw   t0, 0(s0)
    li   t0, 25
    sw   t0, 4(s0)
    li   t0, 12
    sw   t0, 8(s0)
    li   t0, 91
    sw   t0, 12(s0)
    li   t0, 1
    sw   t0, 16(s0)
    li   t0, 45
    sw   t0, 20(s0)
    li   t0, 33
    sw   t0, 24(s0)
    li   t0, 8
    sw   t0, 28(s0)
    li   s1, 7               # passes left
outer:
    mv   t0, s0
    mv   t1, s1
inner:
    lw   t2, 0(t0)
    lw   t3, 4(t0)
    ble  t2, t3, ordered
    sw   t3, 0(t0)
    sw   t2, 4(t0)
ordered:
    addi t0, t0, 4
    addi t1, t1, -1
    bnez t1, inner
    addi s1, s1, -1
    bnez s1, outer
    lw   a0, 0(s0)
    li   t0, 1000
    li   t2, 0
times:                       # RV32I has no multiply
    add  t2, t2, a0
    addi t0, t0, -1
    bnez t0, times
    lw   a0, 28(s0)
    add  a0, a0, t2
    ecall
