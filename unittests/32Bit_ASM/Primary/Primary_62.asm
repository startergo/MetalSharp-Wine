%ifdef CONFIG
{
  "RegData": {
    "RAX": "0x00000003",
    "RBX": "0xFFFFFFFB",
    "RCX": "0x00000008",
    "RDX": "0x1234FFFB",
    "RSI": "0x000008D5"
  },
  "MemoryRegions": {
    "0xE0000000": "4096"
  },
  "Mode": "32BIT"
}
%endif

; bound with the index in range must do nothing, both bounds are inclusive and signed.
mov edi, 0xE0000000
mov esp, 0xE0000800
mov dword [edi + 0], -5
mov dword [edi + 4], 8
mov word [edi + 8], -5
mov word [edi + 10], 8
; Bounds where the difference to the index overflows 32-bit
mov dword [edi + 12], 0x80000000
mov dword [edi + 16], 0x7FFFFFFF

mov eax, 3
mov ebx, -5
mov ecx, 8
; Upper half must be ignored with 16-bit operands
mov edx, 0x1234FFFB

; Set CF, PF, AF, ZF, SF and OF, they need to survive
push 0x8D5
popfd

bound eax, [edi]
bound ebx, [edi]
bound ecx, [edi]
bound ax, [edi + 8]
bound cx, [edi + 8]
bound dx, [edi + 8]
bound eax, [edi + 12]
bound ebx, [edi + 12]

pushfd
pop esi
and esi, 0x8D5

hlt
