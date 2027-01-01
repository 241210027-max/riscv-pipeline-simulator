# 20th Fibonacci number. Expected a0 = 6765.
.globl _start
_start:
    li   a0, 0
    li   a1, 1
    li   t0, 20
loop:
    add  t1, a0, a1
    mv   a0, a1
    mv   a1, t1
    addi t0, t0, -1
    bnez t0, loop
    ecall
