; Dump the BIOS timer tick and IRQ0 vector, optionally queueing Escape.
bits 16
cpu 8086
org 100h
    cmp byte [80h],0
    jne inject_escape
    xor ax,ax
    mov es,ax
    pushf
    cli
    mov ax,[es:46ch]
    mov [stamp],ax
    mov ax,[es:46eh]
    mov [stamp+2],ax
    mov ax,[es:20h]
    mov [stamp+4],ax
    mov ax,[es:22h]
    mov [stamp+6],ax
    popf
    mov ax,4000h
    mov bx,1
    mov cx,8
    mov dx,stamp
    int 21h
    int 20h
inject_escape:
    mov ax,40h
    mov es,ax
    pushf
    cli
    mov bx,[es:1ch]
    mov dx,bx
    add dx,2
    cmp dx,3eh
    jb .nowrap
    mov dx,1eh
.nowrap:
    cmp dx,[es:1ah]
    je .done
    mov word [es:bx],011bh
    mov [es:1ch],dx
.done:
    popf
    int 20h
stamp: times 8 db 0
