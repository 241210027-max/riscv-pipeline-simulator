# Shows a load-use stall. Expected a0 = 84.
.globl _start
_start:
    li   t0, 42
    sw   t0, 256(zero)
    lw   t1, 256(zero)
    add  a0, t1, t1
    ecall
