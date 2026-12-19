; -----------------------------------------------------------------------------
; This file is part of vAmiga
;
; Copyright (C) Dirk W. Hoffmann. www.dirkwhoffmann.de
; Licensed under the Mozilla Public License v2
;
; See https://mozilla.org/MPL/2.0 for license information
; -----------------------------------------------------------------------------
;
; Picasso96 driver of the virtual graphics card
;
; The driver is located in the Rom of the register board. When Kickstart
; configures the board, the driver adds "vAmigaGfx.card" to the list of
; libraries, where Picasso96 finds it. No file needs to be installed.
;
; The code runs in place and is position independent. Drawing is done by the
; emulator: Reading a long word from the command area executes a command, which
; takes its arguments from the CPU registers (see VirtualGfx.cpp).
;
; To rebuild VirtualCardRom.h, run VirtualCardRom.sh.

        include "exec/types.i"
        include "exec/libraries.i"
        include "exec/memory.i"
        include "exec/resident.i"
        include "libraries/configregs.i"
        include "boardinfo.i"

_LVOMakeLibrary equ     -84
_LVOAllocMem    equ     -198
_LVOAddLibrary  equ     -396

; Board layout (keep in sync with VirtualGfx.h)
DIAG            equ     $40             ; DiagArea (see initDiagVec)
CMD             equ     $4000           ; Command area, one long word per command
INFO            equ     $4100
VRAMBASE        equ     INFO+0          ; Address of the video memory (0 = none)
VRAMSIZE        equ     INFO+4          ; Size of the video memory
STATUS          equ     INFO+8          ; Word, bit 0 is set during vertical blank
MODES           equ     $4200           ; Screen modes

; Commands
                rsreset
C_SetSwitch     rs.l    1
C_SetColors     rs.l    1
C_SetDAC        rs.l    1
C_SetGC         rs.l    1
C_SetPanning    rs.l    1
C_BytesPerRow   rs.l    1
C_SetDisplay    rs.l    1
C_SetSprite     rs.l    1
C_SpritePos     rs.l    1
C_SpriteImage   rs.l    1
C_SpriteColor   rs.l    1
C_FillRect      rs.l    1
C_InvertRect    rs.l    1
C_BlitRect      rs.l    1
C_BlitRectNMC   rs.l    1
C_BlitTemplate  rs.l    1
C_BlitPattern   rs.l    1
C_Planar2Chunky rs.l    1
C_Planar2Direct rs.l    1

; Screen mode
                rsreset
M_Width         rs.w    1               ; 0 = end of list
M_Height        rs.w    1
M_DisplayID     rs.l    1
M_PixelClock    rs.l    1
M_HorTotal      rs.w    1
M_VerTotal      rs.w    1
M_Formats       rs.w    1               ; Available modes (bit 1 = CHUNKY, ...)
M_P96ID         rs.b    6
M_Name          rs.b    24
M_SIZE          rs.b    0

RES_SIZE        equ     80              ; Size of struct LibResolution
MODE_SIZE       equ     48              ; Size of struct ModeInfo

; Library base
LB_Claimed      equ     LIB_SIZE        ; Set once Picasso96 uses the board
LB_SIZE         equ     LIB_SIZE+2

FORMATS         equ     RGBFF_CLUT|RGBFF_R8G8B8|RGBFF_B8G8R8|RGBFF_R5G6B5PC|RGBFF_R5G5B5PC|RGBFF_A8R8G8B8|RGBFF_B8G8R8A8|RGBFF_R5G6B5|RGBFF_R5G5B5

; BIF_HARDWARESPRITE, BIF_NOMEMORYMODEMIX, BIF_BLITTER, BIF_INDISPLAYCHAIN,
; BIF_GRANTDIRECTACCESS
FLAGS           equ     (1<<0)|(1<<1)|(1<<15)|(1<<20)|(1<<26)

                org     0
Base:           dcb.b   DIAG,0


;
; Startup code
;

Diag:           dc.b    DAC_WORDWIDE|DAC_CONFIGTIME
                dc.b    0
                dc.w    DiagEnd-Diag            ; Part copied to RAM by Kickstart
                dc.w    DiagPoint-Diag
                dc.w    BootPoint-Diag
                dc.w    0                       ; Name
                dc.w    0,0

; a0 = board, a2 = copy of the DiagArea, a3 = ConfigDev, a6 = ExecBase
DiagPoint:      jmp     Install-Base(a0)
BootPoint:      moveq   #0,d0
                rts
                even
DiagEnd:

Install:        movem.l d2-d7/a2-a6,-(sp)
                lea     Vectors(pc),a0
                suba.l  a1,a1
                suba.l  a2,a2
                moveq   #LB_SIZE,d0
                moveq   #0,d1
                jsr     _LVOMakeLibrary(a6)
                tst.l   d0
                beq.s   .done
                move.l  d0,a1
                move.b  #NT_LIBRARY,LN_TYPE(a1)
                lea     CardName(pc),a0
                move.l  a0,LN_NAME(a1)
                move.b  #LIBF_CHANGED|LIBF_SUMUSED,LIB_FLAGS(a1)
                move.w  #1,LIB_VERSION(a1)
                move.w  #0,LIB_REVISION(a1)
                lea     IdString(pc),a0
                move.l  a0,LIB_IDSTRING(a1)
                jsr     _LVOAddLibrary(a6)
.done:          movem.l (sp)+,d2-d7/a2-a6
                moveq   #0,d0                   ; The copy is no longer needed
                rts


;
; Library functions
;

Vectors:        dc.w    -1
                dc.w    LibOpen-Vectors
                dc.w    LibClose-Vectors
                dc.w    LibNull-Vectors         ; Expunge
                dc.w    LibNull-Vectors
                dc.w    FindCard-Vectors
                dc.w    InitCard-Vectors
                dc.w    -1

LibOpen:        addq.w  #1,LIB_OPENCNT(a6)
                move.l  a6,d0
                rts
LibClose:       subq.w  #1,LIB_OPENCNT(a6)
LibNull:        moveq   #0,d0
                rts

; BOOL FindCard(a0 = BoardInfo, a1 = tool types)
FindCard:       moveq   #0,d0
                tst.b   LB_Claimed(a6)
                bne.s   .done
                move.l  VRAMBASE(pc),d1
                beq.s   .done
                move.l  d1,gbi_MemoryBase(a0)
                move.l  d1,gbi_MemorySpaceBase(a0)
                move.l  VRAMSIZE(pc),d1
                move.l  d1,gbi_MemorySize(a0)
                move.l  d1,gbi_MemorySpaceSize(a0)
                lea     Base(pc),a1
                move.l  a1,gbi_RegisterBase(a0)
                st      LB_Claimed(a6)
                moveq   #-1,d0
.done:          rts

; BOOL InitCard(a0 = BoardInfo, a1 = tool types)
InitCard:       movem.l d2-d7/a2-a6,-(sp)
                move.l  a0,a2

                lea     BoardName(pc),a0
                move.l  a0,gbi_BoardName(a2)
                moveq   #BT_uaegfx,d0           ; There is no type for this card
                move.l  d0,gbi_BoardType(a2)
                clr.l   gbi_PaletteChipType(a2)
                clr.l   gbi_GraphicsControllerType(a2)
                move.w  #8,gbi_BitsPerCannon(a2)
                move.w  #FORMATS,gbi_RGBFormats(a2)
                move.l  #200000000,gbi_MemoryClock(a2)

                ; Keep the flags Picasso96 has derived from the tool types
                move.l  gbi_Flags(a2),d0
                and.l   #$FFFF0000,d0
                or.l    #FLAGS,d0
                move.l  d0,gbi_Flags(a2)

                ; Limits
                lea     gbi_MaxHorValue(a2),a0
                moveq   #2*MAXMODES-1,d0
.value:         move.w  #$4000,(a0)+
                dbra    d0,.value
                lea     gbi_MaxHorResolution(a2),a0
                moveq   #2*MAXMODES-1,d0
.resolution:    move.w  #$2000,(a0)+
                dbra    d0,.resolution
                lea     gbi_PixelClockCount(a2),a0
                moveq   #MAXMODES-1,d0
.clock:         move.l  #2000,(a0)+
                dbra    d0,.clock

                move.l  #$2000,$66A(a2)               ; MaxBMWidth
                move.l  #$2000,$66E(a2)               ; MaxBMHeight

                ; Functions
                lea     Functions(pc),a0
                lea     Base(pc),a1
.function:      move.w  (a0)+,d0                ; Offset in the BoardInfo structure
                beq.s   .modes
                move.w  (a0)+,d1                ; Code
                lea     (a1,d1.w),a3
                btst    #0,d0
                beq.s   .set
                bclr    #0,d0                   ; Keep the original as a fallback
                move.l  (a2,d0.w),4(a2,d0.w)
.set:           move.l  a3,(a2,d0.w)
                bra.s   .function

                ; Screen modes
.modes:         move.l  gbi_ExecBase(a2),d0
                bne.s   .exec
                move.l  4.w,d0
.exec:          move.l  d0,a6
                lea     MODES(pc),a3
.nextmode:      tst.w   M_Width(a3)
                beq.w   .done
                move.l  #RES_SIZE+4*MODE_SIZE,d0
                move.l  #MEMF_PUBLIC|MEMF_CLEAR,d1
                jsr     _LVOAllocMem(a6)
                tst.l   d0
                beq.w   .done
                move.l  d0,a4                   ; a4 = LibResolution
                lea     RES_SIZE(a4),a5         ; a5 = ModeInfo

                lea     14(a4),a0               ; P96ID and name
                move.l  a0,LN_NAME(a4)
                lea     M_P96ID(a3),a1
                moveq   #6+22-1,d0
.name:          move.b  (a1)+,(a0)+
                dbra    d0,.name
                move.l  M_DisplayID(a3),42(a4)
                move.l  M_Width(a3),46(a4)      ; Width and height
                move.l  a2,72(a4)

                moveq   #1,d2                   ; CHUNKY, HICOLOR, TRUECOLOR, TRUEALPHA
.mode:          move.w  M_Formats(a3),d0
                btst    d2,d0
                beq.s   .skip
                move.l  a5,52(a4,d2.w*4)
                move.w  #1,16(a5)               ; Active
                move.l  M_Width(a3),18(a5)      ; Width and height
                move.b  Depths(pc,d2.w),22(a5)
                move.w  M_HorTotal(a3),d0
                move.w  d0,24(a5)
                sub.w   M_Width(a3),d0
                move.w  d0,26(a5)               ; Blank size
                lsr.w   #2,d0
                move.w  d0,28(a5)               ; Sync start
                move.w  d0,30(a5)               ; Sync size
                move.w  M_VerTotal(a3),d0
                move.w  d0,34(a5)
                sub.w   M_Height(a3),d0
                move.w  d0,36(a5)
                lsr.w   #2,d0
                move.w  d0,38(a5)
                move.w  d0,40(a5)
                move.l  M_PixelClock(a3),44(a5)
.skip:          lea     MODE_SIZE(a5),a5
                addq.w  #1,d2
                cmp.w   #5,d2
                bne.s   .mode

                ; Add the resolution to the end of the list
                lea     gbi_ResolutionsList+4(a2),a0
                move.l  4(a0),d0
                move.l  a4,4(a0)
                move.l  a0,(a4)
                move.l  d0,4(a4)
                move.l  d0,a0
                move.l  a4,(a0)

                lea     M_SIZE(a3),a3
                bra.w   .nextmode

.done:          movem.l (sp)+,d2-d7/a2-a6
                moveq   #-1,d0
                rts

Depths:         dc.b    0,8,16,24,32
                even


;
; Functions of the board
;

; Executes a command and returns the result in d0
COMMAND         macro
\1:             move.l  CMD+C_\2(pc),d0
                rts
                endm

; Executes a drawing command. If the emulator can't handle the request, the
; original function of Picasso96 takes over.
DRAW            macro
\1:             tst.l   CMD+C_\2(pc)
                bne.s   .\@
                rts
.\@:            move.l  gbi_\1Default(a0),-(sp)
                rts
                endm

                COMMAND SetSwitch,SetSwitch
                COMMAND SetColorArray,SetColors
                COMMAND SetDAC,SetDAC

SetGC:          move.l  a1,gbi_ModeInfo(a0)
                move.w  d0,gbi_Border(a0)
                COMMAND RunSetGC,SetGC

SetPanning:     move.w  d1,gbi_XOffset(a0)
                move.w  d2,gbi_YOffset(a0)
                COMMAND RunSetPanning,SetPanning

                COMMAND CalcBytesPerRow,BytesPerRow
                COMMAND SetDisplay,SetDisplay
                COMMAND SetSprite,SetSprite
                COMMAND SetSpritePosition,SpritePos
                COMMAND SetSpriteImage,SpriteImage
                COMMAND SetSpriteColor,SpriteColor

                DRAW    FillRect,FillRect
                DRAW    InvertRect,InvertRect
                DRAW    BlitRect,BlitRect
                DRAW    BlitRectNoMaskComplete,BlitRectNMC
                DRAW    BlitTemplate,BlitTemplate
                DRAW    BlitPattern,BlitPattern
                DRAW    BlitPlanar2Chunky,Planar2Chunky
                DRAW    BlitPlanar2Direct,Planar2Direct

CalculateMemory:
                move.l  a1,d0
                rts

GetFormats:     move.l  #FORMATS,d0
                rts

; The pixel clock can be selected in steps of 1 MHz
; d0 = frequency, a1 = ModeInfo, returns the index
ResolveClock:   add.l   #500000,d0
                divu.l  #1000000,d0
                subq.l  #1,d0
                bpl.s   .1
                moveq   #0,d0
.1:             cmp.l   #1999,d0
                bls.s   .2
                move.l  #1999,d0
.2:             move.l  d0,d1
                addq.l  #1,d1
                mulu.l  #1000000,d1
                move.l  d1,44(a1)
                rts

; d0 = index, returns the frequency
GetClock:       addq.l  #1,d0
                mulu.l  #1000000,d0
                rts

; Waits for the start of the vertical blank
WaitSync:       move.w  STATUS(pc),d0
                btst    #0,d0
                beq.s   WaitSync
                rts

Nothing:        rts

; Bit 0 of the offset is set if the original function serves as a fallback
FUNC            macro
                dc.w    gbi_\1,\2-Base
                endm
FUNCD           macro
                dc.w    gbi_\1+1,\1-Base
                endm

Functions:      FUNC    SetSwitch,SetSwitch
                FUNC    SetColorArray,SetColorArray
                FUNC    SetDAC,SetDAC
                FUNC    SetGC,SetGC
                FUNC    SetPanning,SetPanning
                FUNC    CalculateBytesPerRow,CalcBytesPerRow
                FUNC    CalculateMemory,CalculateMemory
                FUNC    GetCompatibleFormats,GetFormats
                FUNC    SetDisplay,SetDisplay
                FUNC    ResolvePixelClock,ResolveClock
                FUNC    GetPixelClock,GetClock
                FUNC    SetClock,Nothing
                FUNC    SetMemoryMode,Nothing
                FUNC    SetWriteMask,Nothing
                FUNC    SetClearMask,Nothing
                FUNC    SetReadPlane,Nothing
                FUNC    WaitVerticalSync,WaitSync
                FUNC    WaitBlitter,Nothing
                FUNC    SetSprite,SetSprite
                FUNC    SetSpritePosition,SetSpritePosition
                FUNC    SetSpriteImage,SetSpriteImage
                FUNC    SetSpriteColor,SetSpriteColor
                FUNCD   FillRect
                FUNCD   InvertRect
                FUNCD   BlitRect
                FUNCD   BlitRectNoMaskComplete
                FUNCD   BlitTemplate
                FUNCD   BlitPattern
                FUNCD   BlitPlanar2Chunky
                FUNCD   BlitPlanar2Direct
                dc.w    0

CardName:       dc.b    "vAmigaGfx.card",0
BoardName:      dc.b    "vAmigaGfx",0
IdString:       dc.b    "vAmigaGfx 1.0",13,10,0
                even
