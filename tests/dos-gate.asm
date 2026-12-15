; Guest-only helper. No argument reports low two port 61h bits.
bits 16
cpu 8086
org 100h
    in al,61h
    cmp byte [80h],0
    je .read
    and al,0fch
    or al,1
    cmp byte [82h],'b'
    jne .store
    or al,2
.store:
    out 61h,al
    int 20h
.read:
    and al,3
    mov [result],al
    mov ah,40h
    mov bx,1
    mov cx,1
    mov dx,result
    int 21h
    int 20h
result: db 0
