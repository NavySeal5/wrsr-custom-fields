option casemap:none

extern ApplyFieldShape:proc
extern ApplyFieldBounds:proc
extern CompactRemovedFieldCells:proc
extern CheckFieldMeshNeighbors:proc
extern SkipOutsideFieldBoundary:proc
extern ContinueFieldScan:proc
extern GetFieldStartRow:proc
extern KeepFieldColumnScan:proc
extern ContinueFieldAfterPrecheck:proc
extern CheckFieldDispatch:proc
extern GetFieldMachineRate:proc
extern originalFieldSampleStep:qword
extern originalFieldRemovalScan:qword
extern fieldAfterRemovalScan:qword
extern originalFieldNeighborScan:qword
extern fieldAfterNeighborScan:qword
extern originalFieldPrimaryNeighborScan:qword
extern fieldAfterPrimaryNeighborScan:qword
extern fieldAfterAcceptedCell:qword
extern fieldAcceptedCellContextSlot:qword
extern originalFieldGridStep:qword
extern originalFieldClippedAreaStep:qword
extern originalFieldFullAreaStep:qword
extern originalFieldFirstRowStep:qword
extern originalFieldBlockedRowStep:qword
extern originalFieldColumnStep:qword
extern nextFieldRowStep:qword
extern originalFieldPrecheckStep:qword
extern fieldScanAfterPrecheck:qword
extern originalFieldDispatchStep:qword
extern fieldDispatchAccepted:qword
extern fieldDispatchRejected:qword
extern originalFieldSowingStep:qword
extern originalFieldHarvestStep:qword
public FieldClipThunk, FieldGridThunk, FieldClippedAreaThunk, FieldFullAreaThunk
public FieldRemovalScanThunk, FieldNeighborScanThunk
public FieldPrimaryNeighborScanThunk
public FieldAcceptedCellThunk
public FieldFirstRowThunk, FieldBlockedRowThunk, FieldColumnThunk
public FieldPrecheckThunk
public FieldDispatchThunk, FieldSowingThunk, FieldHarvestThunk

.code
SaveFieldRegisters macro
    lea rsp, [rsp-0D0h]
    mov [rsp+20h], rax
    mov [rsp+28h], rcx
    mov [rsp+30h], rdx
    mov [rsp+38h], r8
    mov [rsp+40h], r9
    mov [rsp+48h], r10
    mov [rsp+50h], r11
    pushfq
    pop qword ptr [rsp+58h]
    stmxcsr dword ptr [rsp+60h]
    movdqa [rsp+70h], xmm0
    movdqa [rsp+80h], xmm1
    movdqa [rsp+90h], xmm2
    movdqa [rsp+0A0h], xmm3
    movdqa [rsp+0B0h], xmm4
    movdqa [rsp+0C0h], xmm5
endm

RestoreFieldRegisters macro
    movdqa xmm5, [rsp+0C0h]
    movdqa xmm4, [rsp+0B0h]
    movdqa xmm3, [rsp+0A0h]
    movdqa xmm2, [rsp+90h]
    movdqa xmm1, [rsp+80h]
    movdqa xmm0, [rsp+70h]
    ldmxcsr dword ptr [rsp+60h]
    push qword ptr [rsp+58h]
    popfq
    mov r11, [rsp+50h]
    mov r10, [rsp+48h]
    mov r9, [rsp+40h]
    mov r8, [rsp+38h]
    mov rdx, [rsp+30h]
    mov rcx, [rsp+28h]
    mov rax, [rsp+20h]
    lea rsp, [rsp+0D0h]
endm

; R12 points to the building. RBP points to the native rebuild frame.
FieldThunk macro thunkName, callback, original, bounds
thunkName proc
    SaveFieldRegisters
    mov rcx, r12
    ifnb <bounds>
        lea rdx, [rbp+bounds]
    endif
    call callback
    RestoreFieldRegisters
    jmp qword ptr [original]
thunkName endp
endm

FieldThunk FieldClipThunk, ApplyFieldShape, originalFieldSampleStep
FieldThunk FieldGridThunk, ApplyFieldBounds, originalFieldGridStep, 58h
FieldThunk FieldClippedAreaThunk, ApplyFieldBounds, originalFieldClippedAreaStep, 40h
FieldThunk FieldFullAreaThunk, ApplyFieldBounds, originalFieldFullAreaStep, 40h
FieldThunk FieldColumnThunk, KeepFieldColumnScan, originalFieldColumnStep, 0

; R12 and R14 point to the first and last positions in the copy of the old cells.
FieldRemovalScanThunk proc
    SaveFieldRegisters
    mov rcx, [rbp+8]
    mov rdx, r12
    mov r8, r14
    call CompactRemovedFieldCells
    test rax, rax
    jz OriginalRemovalScan
    mov r14, rax
    mov [rbp+3E8h], r14
    RestoreFieldRegisters
    xor r13d, r13d
    jmp qword ptr [fieldAfterRemovalScan]
OriginalRemovalScan:
    RestoreFieldRegisters
    jmp qword ptr [originalFieldRemovalScan]
FieldRemovalScanThunk endp

; R15 points to the field. XMM13 holds the neighbor distance limit.
FieldNeighborScanThunk proc
    SaveFieldRegisters
    mov rcx, r15
    lea rdx, [rbp+1310h]
    movaps xmm2, xmm13
    lea r9, [rbp+13D8h]
    call CheckFieldMeshNeighbors
    test al, al
    jz OriginalNeighborScan
    RestoreFieldRegisters
    xor esi, esi
    xor r12d, r12d
    xor r15d, r15d
    lea rdi, [rbp+1370h]
    lea rbx, [rbp+13E0h]
    jmp qword ptr [fieldAfterNeighborScan]
OriginalNeighborScan:
    RestoreFieldRegisters
    jmp qword ptr [originalFieldNeighborScan]
FieldNeighborScanThunk endp

; R12 points to the field. The resume code loads the eight flags from the frame.
FieldPrimaryNeighborScanThunk proc
    SaveFieldRegisters
    mov rcx, r12
    lea rdx, [rbp+1370h]
    movaps xmm2, xmm13
    lea r9, [rbp+13D0h]
    call CheckFieldMeshNeighbors
    test al, al
    jz OriginalPrimaryNeighborScan
    RestoreFieldRegisters
    jmp qword ptr [fieldAfterPrimaryNeighborScan]
OriginalPrimaryNeighborScan:
    RestoreFieldRegisters
    jmp qword ptr [originalFieldPrimaryNeighborScan]
FieldPrimaryNeighborScanThunk endp

; The game has accepted the center position at RBP-60h.
FieldAcceptedCellThunk proc
    SaveFieldRegisters
    mov rcx, r12
    lea rdx, [rbp-60h]
    call SkipOutsideFieldBoundary
    test al, al
    jz KeepAcceptedCell
    mov byte ptr [rbp-50h], 1
    RestoreFieldRegisters
    jmp qword ptr [nextFieldRowStep]
KeepAcceptedCell:
    RestoreFieldRegisters
    ; Read the original global through its verified address.
    mov byte ptr [rbp-50h], 1
    movsd xmm0, qword ptr [rbp-60h]
    mov eax, dword ptr [rbp-58h]
    mov rcx, qword ptr [fieldAcceptedCellContextSlot]
    mov rcx, qword ptr [rcx]
    jmp qword ptr [fieldAfterAcceptedCell]
FieldAcceptedCellThunk endp

FieldFirstRowThunk proc
    SaveFieldRegisters
    mov rcx, r12
    mov rdx, rbp
    call GetFieldStartRow
    test eax, eax
    cmovns r14d, eax
    RestoreFieldRegisters
    jmp qword ptr [originalFieldFirstRowStep]
FieldFirstRowThunk endp

FieldBlockedRowThunk proc
    SaveFieldRegisters
    mov rcx, r12
    call ContinueFieldScan
    test al, al
    jz OriginalBlockedRow
    RestoreFieldRegisters
    jmp qword ptr [nextFieldRowStep]
OriginalBlockedRow:
    RestoreFieldRegisters
    jmp qword ptr [originalFieldBlockedRowStep]
FieldBlockedRowThunk endp

FieldPrecheckThunk proc
    SaveFieldRegisters
    mov rcx, r12
    call ContinueFieldAfterPrecheck
    test al, al
    jz OriginalPrecheck
    RestoreFieldRegisters
    jmp qword ptr [fieldScanAfterPrecheck]
OriginalPrecheck:
    RestoreFieldRegisters
    jmp qword ptr [originalFieldPrecheckStep]
FieldPrecheckThunk endp

FieldDispatchThunk proc
    SaveFieldRegisters
    mov rcx, rsi
    mov rdx, rdi
    mov r8d, ebp
    ; The farm keeps its dispatch candidate at [rsp+68h] in the native frame.
    mov r9, [rsp+0D0h+68h]
    call CheckFieldDispatch
    test eax, eax
    js StockDispatch
    jz RejectDispatch
    RestoreFieldRegisters
    mov bl, 0
    jmp qword ptr [fieldDispatchAccepted]
RejectDispatch:
    RestoreFieldRegisters
    jmp qword ptr [fieldDispatchRejected]
StockDispatch:
    RestoreFieldRegisters
    jmp qword ptr [originalFieldDispatchStep]
FieldDispatchThunk endp

MachineRateThunk macro thunkName, original, skill
thunkName proc
    SaveFieldRegisters
    mov rcx, rsi
    movaps xmm1, xmm0
    mov r8d, skill
    call GetFieldMachineRate
    movss dword ptr [rsp+70h], xmm0
    RestoreFieldRegisters
    jmp qword ptr [original]
thunkName endp
endm

MachineRateThunk FieldSowingThunk, originalFieldSowingStep, 1
MachineRateThunk FieldHarvestThunk, originalFieldHarvestStep, 0

end
