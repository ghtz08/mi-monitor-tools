    .section .rodata
    .balign 4
    .global lkm_blob_start
    .global lkm_blob_end
lkm_blob_start:
    .incbin "jni/dfroot-patched-vermagic-boot.ko"
lkm_blob_end:
