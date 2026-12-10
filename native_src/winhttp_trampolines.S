.text
.extern g_whProcs
.extern ResolveWinHttpProc

.macro WH_STUB idx
.globl whp_\idx
whp_\idx:
    leaq    g_whProcs(%rip), %rax
    movq    (\idx * 8)(%rax), %rax
    testq   %rax, %rax
    jnz     1f
    subq    $136, %rsp
    movq    %rcx, 32(%rsp)
    movq    %rdx, 40(%rsp)
    movq    %r8,  48(%rsp)
    movq    %r9,  56(%rsp)
    movdqu  %xmm0, 64(%rsp)
    movdqu  %xmm1, 80(%rsp)
    movdqu  %xmm2, 96(%rsp)
    movdqu  %xmm3, 112(%rsp)
    movl    $\idx, %ecx
    call    ResolveWinHttpProc
    movdqu  112(%rsp), %xmm3
    movdqu  96(%rsp), %xmm2
    movdqu  80(%rsp), %xmm1
    movdqu  64(%rsp), %xmm0
    movq    56(%rsp), %r9
    movq    48(%rsp), %r8
    movq    40(%rsp), %rdx
    movq    32(%rsp), %rcx
    addq    $136, %rsp
    testq   %rax, %rax
    jz      2f
1:
    jmp     *%rax
2:
    xorl    %eax, %eax
    ret
.endm

WH_STUB 0
WH_STUB 1
WH_STUB 2
WH_STUB 3
WH_STUB 4
WH_STUB 5
WH_STUB 6
WH_STUB 7
WH_STUB 8
WH_STUB 9
WH_STUB 10
WH_STUB 11
WH_STUB 12
WH_STUB 13
WH_STUB 14
WH_STUB 15
WH_STUB 16
WH_STUB 17
WH_STUB 18
WH_STUB 19
WH_STUB 20
WH_STUB 21
WH_STUB 22
WH_STUB 23
WH_STUB 24
WH_STUB 25
WH_STUB 26
WH_STUB 27
WH_STUB 28
WH_STUB 29
WH_STUB 30
WH_STUB 31
WH_STUB 32
WH_STUB 33
WH_STUB 34
WH_STUB 35
WH_STUB 36
WH_STUB 37
WH_STUB 38
WH_STUB 39
WH_STUB 40
WH_STUB 41
WH_STUB 42
WH_STUB 43
WH_STUB 44
WH_STUB 45
WH_STUB 46
WH_STUB 47
WH_STUB 48
WH_STUB 49
WH_STUB 50
WH_STUB 51
WH_STUB 52
WH_STUB 53
WH_STUB 54
WH_STUB 55
WH_STUB 56
WH_STUB 57
WH_STUB 58
WH_STUB 59
WH_STUB 60
WH_STUB 61
WH_STUB 62
WH_STUB 63
WH_STUB 64
WH_STUB 65
WH_STUB 66
WH_STUB 67
WH_STUB 68
WH_STUB 69
WH_STUB 70
WH_STUB 71
WH_STUB 72
WH_STUB 73
WH_STUB 74
WH_STUB 75
WH_STUB 76
WH_STUB 77
WH_STUB 78
WH_STUB 79
WH_STUB 80
WH_STUB 81
WH_STUB 82
WH_STUB 83
WH_STUB 84
WH_STUB 85
WH_STUB 86
WH_STUB 87
WH_STUB 88
WH_STUB 89
WH_STUB 90
WH_STUB 91
