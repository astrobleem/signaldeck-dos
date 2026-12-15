; DOSBox-X only. Select colour text and seed the meter row for restoration.
; ROW 4 = 40 columns, ROW 8 = 80 columns, ROW P = page 1. No args dump row.
bits 16
cpu 8086
org 100h
    cmp byte [80h],0
    je .dump
    mov ax,3
    cmp byte [82h],'4'
    jne .set
    mov ax,1
.set:
    int 10h
    cmp byte [82h],'P'
    jne .seed
    mov ax,0501h
    int 10h
.seed:
    call .row
    mov di,dx
    mov ax,1e58h
    cld
    rep stosw
    int 20h
.dump:
    call .row
    push es
    pop ds
    shl cx,1
    mov ah,40h
    mov bx,1
    int 21h
    int 20h
.row:
    mov ax,40h
    mov es,ax
    mov cx,[es:4ah]
    mov ax,42
    mul cx
    mov dx,ax
    mov ax,0b800h
    mov es,ax
    ret
