    .section .rodata
    .balign 4
    .global splice_helper_start
    .global splice_helper_end
splice_helper_start:
    .incbin "jni/splicehelper"
splice_helper_end:
