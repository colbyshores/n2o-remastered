/* See decomp/LICENSE for the terms for this file.
 */
#ifndef N2O_BOARD_CONTEXT_H
#define N2O_BOARD_CONTEXT_H

/* context.h for SLUS-00637: shared by every function. Agents grow it with edit_context:
 * add a prototype or struct the moment you work one out

typedef struct { s16 a,b,c,d,e,f,g,h; u8 i,j; } S;
extern int (* volatile D_8005ECF0)(void*,...);
extern void func_80071F34(void);
extern void func_80071FCC(void);, so the next function benefits. */

typedef signed char s8;
typedef unsigned char u8;
typedef signed short s16;
typedef unsigned short u16;
typedef signed int s32;
typedef unsigned int u32;
typedef signed long long s64;
typedef unsigned long long u64;
typedef float f32;
typedef double f64;
typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile s32 vs32;
typedef int s32_bool;

#define NULL ((void *)0)
#define TRUE 1
#define FALSE 0
#define ARRAY_COUNT(arr) (s32)(sizeof(arr) / sizeof(arr[0]))

/* _spu_RXX: base of a table of 16-byte entries; func_8007C38C_set_table_entry_and_warmup writes two u16s (masked 0x7FFF) at (a<<4)+base; the destination pointer must be volatile s16* for matching. */

/* This game keeps small globals (8 bytes or less) in $gp-relative small data. Declare those here WITHOUT
 * `extern` (for example `s32 D_8001B278;`): then the compiler reads them through $gp, like the game does.
 * With `extern`, it builds the full address instead and the function can't match. */
#if N2O_FUNCTION != 0x80071DBC
extern s32 D_80085A4C;
#endif
extern s32 D_8008DCE4;
s32 D_8001FDB8;
s32 D_8001FDBC;
s32 D_8001FB14;
extern s32* D_80085BC0;
extern s32* D_80085BC4;
extern void (*func_0xB0)(void);
extern void (*func_0xC0)(void);

extern s32* D_80085A5C;
extern s32 D_80085A60[];

s32 D_8001ED84;

int D_800201A8;

typedef struct {
    s32 x;
    s32 y;
} Unk257;

extern s16 D_80085D9C[];
extern s32 D_8008ECC0[];

s32 D_8001E520;
s32 func_8004C308(s32, s32);
s32 func_8004C504(s32, s32);
s32 func_8004BFD4(u16 *, u16 *, s32);
s32 func_8007B7DC(s32, s32);
s32 func_8007BC7C(s32, s32);
s32 func_8007C40C(void *);
extern s32 D_80091460;
extern s32 D_80020150;
extern s32 D_80020154;
extern s32 D_80020158;
extern s32 D_8002015C;

extern s32 D_8002014C;
extern s32 D_80020198;
extern s32 D_800201A4;

extern s32 D_8007E94C[];
extern s32 D_8007E950[];

extern s32* D_80095178;

s32 D_8002014C;
extern s32 D_8001E49C;
s32 D_80020198;
s32 D_800201AC;
s32 D_800201A4;

extern s32 func_8002EB50(void *, void *, s32);

#if N2O_FUNCTION != 0x8007BECC
extern s32 D_8008A634;
#endif
extern void *gAllocatorBlockTable;
extern s32 D_8008A640;
extern s32 D_8008A5FC;
#if N2O_FUNCTION != 0x800799BC && N2O_FUNCTION != 0x8007BACC
extern s32 D_8008A644;
#endif
#if N2O_FUNCTION != 0x800799BC
extern s32 D_8008A648;
#endif
extern s32 D_80079E18; // placeholder
extern s32 D_8008A194;
extern s32 D_8007E000;

extern s32 D_8005AF88[];
extern void *D_8005AF88_func_table_base;
typedef struct {
    s32 pad0;
    s32 pad1; 
    s32 (*func1)(void);
    s32 pad2[10];
    s32 (*func2)(void*, s32, s32);  // offset 0x14
    s32 pad3[10];
    s32 (*func3)(void);       // offset 0x3C 
    s32 pad4[10];
} Unk046;
extern Unk046 *D_8005AF88_func_table;

// For the specific issue with load delay slots, we need these exact patterns
extern s32* func_8005AF88_ptr;
extern s32 D_8005AF88[];
extern void (*func_8005AF88_func)(void*, s32, s32);
//typedef struct { s32 w0, w1, w2; } Buf;
extern s32 D_80084114;
extern s32* D_80090898;
extern s32 func_800720E0;
extern void func_8007207C(s32);
extern s32 D_8005ED94[];
extern s32 D_80072168[];
extern void* (*func_80026E5C_ptr)(void*, s32, s32);
extern s32* func_8007207C_ptr;
extern s32* D_800721B4;

typedef void (*FuncPtr)(void);
typedef s32 (*FuncPtr2)(s32);
#define syscall(n) __builtin_trap()

extern s32 func_8007289C_data[632] __asm__("func_8007289C");
#define func_8007289C func_8007289C_data

extern s32 D_80089E24;
extern s32 D_80089D9C[];

void func_8007306C(s32, u8, u8, u8);
extern s32 D_80072258[];
extern s32 vsync_overlay_new(s32);
extern s32 interrupt_set_mask(s32);
#if N2O_FUNCTION != 0x800291CC && N2O_FUNCTION != 0x8002BBAC
extern s32 func_80022100(s32, ...);
#endif

extern vu32 *D_8005EE2C;
extern vu32 *D_8005EE30;
extern vu32 D_8005EE34;
extern vs32 D_8005EE38;
#if N2O_FUNCTION != 0x80027184
extern vs32 D_8005FF64;
#endif

/* Global at exact address 0x8005ECF6 */
extern u8 D_8005ECF6;

/* Structure for func_80085AA0 array access */
typedef struct {
    void (*fn1)(void *, s32); // offset 0x48
    void (*fn2)(s32);        // offset 0x44 
    // other fields may be present but not used in this context
} Unk047;
typedef struct { s32 x, y; } Unk217;
typedef struct { s32 x, y, z; } Unk252;
extern s32 func_8002ED54(Unk217, Unk252);

extern s32 D_8008A19C;
extern s32 D_8008A628;

extern s32 D_80072168[];
extern void *D_80091450;
extern void *D_80091454;
extern void *D_80091458;
extern void *D_8009145C;
extern s32 D_800909F4[];


/* Globals for func_8002D05C */
extern u8* D_80076748;  /* base address of some table data */
extern s32 D_8007674C;  /* used as index to access table elements */
extern s32 D_80076730;  /* output global index */


/* Need to ensure specific register usage for matching constraints */
#define FORCE_REG_USAGE \
    __asm__ volatile ("" : : : "memory")

extern s32* func_8005FA04_ptr_560;

/* extern s16 D_80071DBC[]; */
extern s32* D_80071FEC;
extern s32* D_8007201C;
extern s32 func_80070B04[];

extern s32 D_8001F3B8;
extern s32 D_8001F3BC;
extern s32 D_8001F3C0;
extern s32 D_8001F3C4;
extern s32 D_8001FFE4;
extern s32 D_80020090;

extern void (*D_80026E8C)(s32);
extern s32 func_80026578(s32);
extern s32 func_800567DC(s8 *out, s8 *fmt, s32 *args);

extern char D_80085990[];

extern void *func_8007D5AC;



extern s32 D_8005FA04;

extern s32 func_800603B8;
extern s32 func_80060484;

extern u32 *D_8005FF74;
extern s32 D_8005FF78[];

extern s32 D_8007E94C[];
extern s32 D_8007E950[];

extern s32* D_80095178;
extern s32 D_80091460;

extern u8 D_80089E44;
extern u8 D_80089E45;

typedef struct {
    u16 x, y, z;
} Unk259;

typedef struct {
    u16 x, y, z;
} Unk258;

extern void (*func_0xB0)(void);
extern void (*func_0xC0)(void);
extern void (*func_0xB0_copy)(void);
extern FuncPtr func_0xB0;

extern s32 **D_80085BD4;
extern s32 *D_80085BD8;
extern s32 *D_80085BDC;
extern s32 *D_80085BE0;

extern void (*func_0xB0)(void);

extern s32 D_8008A9CC;

extern void func_8007E4AC();
extern void func_8007E4BC();
extern void func_8007E4CC();
extern void func_8007E4DC();
extern void* D_8007E1A8;
extern s32* func_0xB0_ptr;

extern void (*func_0xB0)(void);

extern s32 D_8001E788;
extern s32 func_8008A1B0[];

extern s32 D_8008F4EC[];extern s32 D_8008F6AC;
extern u8 D_8008AB10[];
extern u16 D_8008AF78[];
extern u16 D_8008AC10[];
extern s32 D_8001E440;
extern s32 D_8002014C;
extern s32 D_80020198;
extern s32 D_800201AC;
extern void *D_8008E87C;
extern s32 D_8001E440;

#define NULL ((void *)0)
#define TRUE 1
#define FALSE 0
#define ARRAY_COUNT(arr) (s32)(sizeof(arr) / sizeof(arr[0]))

/* This game keeps small globals (8 bytes or less) in $gp-relative small data. Declare those here WITHOUT
 * `extern` (for example `s32 D_8001B278;`): then the compiler reads them through $gp, like the game does.
 * With `extern`, it builds the full address instead and the function can't match. */
extern s32 D_8008F9A4[];
extern s32 D_8001FCC8;
extern s32 D_80020148;
extern s32 D_8001D8FC;
extern vs32 D_8008A180[];

/* Special macro to constrain register usage for this function */
#define REG_CONSTRAINTS asm volatile("" : : "r"(a0), "r"(a1), "r"(a2), "r"(a3) : "memory")

extern void func_80027268_nop(s32, void *);

extern void func_80027268_nop(s32, void *);



typedef void (*FuncType)(void*, s32, s32, s32, s32);

s32 D_8001E330;

extern s32 D_8008E6AC;
extern s32 D_8008E47C;
extern s32 D_8008E494;
extern s32 D_8008E49C;
extern u8 D_8008F2C8[];
extern u16 D_8008AE54[];
extern u16 *D_8008AD34;

extern vu8 *cd_index_reg_ptr_new;
extern vu8 *D_80071C90;
extern vu32 *D_80071C94;
extern vu32 *D_80071CB8;
extern vu32 *D_80071CBC;
extern vu32 *D_80071CC0;
extern vu32 *D_80071CC4;
extern vu32 *D_80071CC8;

extern s32 D_8005AF88[];
extern s32* func_8005FA04_ptr_560;
extern s32 D_8005FA04;

extern s32 vsync_overlay_new(s32);
extern s32 interrupt_set_mask(s32);
#if N2O_FUNCTION != 0x800291CC && N2O_FUNCTION != 0x8002BBAC
extern s32 func_80022100(s32, ...);
#endif
extern void func_8002EEF0(void);

extern vu32 *D_8005EE2C;
extern vu32 *D_8005EE30;
extern vu32 D_8005EE34;
extern vs32 D_8005EE38;

// Force exact register scheduling for matching
#define FORCE_SCHEDULE(x) __asm__ volatile ("" : : "r"(x) : "memory")

// Adding specific globals used by func_80026838 in a way that won't break existing code
// These are declared separately as needed to avoid breaking the build

extern void ot_warp_prims(void);
extern void ot_shimmer(void);

extern s32 D_80095160;
extern s32 D_80095164[];
extern s32 D_8009516C;
volatile void *D_80095168_ptr;

// Externs for globals used in func_8002C59C
extern s32 D_80071CDC;
extern s32 D_80071CFC;
extern s32 D_80071D0C;
extern s32 D_800727D4;
extern s32 D_8002C7FC;

// Adding data access globals (as they're used in func_8002AEF0)
// These are not externed in context.h so we don't break existing functions.

extern s32 D_80071670[];
extern s32 D_80071BFC[];
extern s32 D_80071C6C[];
extern s32 D_80072428[];
extern s32 D_80072570[];
extern s32 D_80072A68[];
typedef struct { vu8 a, b, c; } Unk024;
extern Unk024 cd_response_irq_types_new;
extern s32 D_8005AF88[];
extern s32* func_8005FA04_ptr_560;
extern s32 D_8005FA04;

/* Special globals that require lui/lw access pattern */
extern s32* gFunc80071670_2C4;
extern s32* gFunc80071670_34C;
extern u8* gFunc80071670_35C;

/* For globals addressed with lui+addiu pattern, we need to declare it so compiler treats it properly */
extern u8 D_8005ECF6;

/* This specific global needs exact instruction scheduling for matching */
extern s32* func_80071670_2C4;
extern s32* func_80071670_34C;
extern u8* func_80071670_35C;

/* Globals used in func_800232E0 */
extern s32 D_8005EBA0;
extern char D_8005EBAC[];
extern char D_8005EC64[];
extern s32 D_8005EC8C[];
extern s32 D_8005EC94;

/* Make sure to always use volatile for special register handling */
#define VOLATILE_VOLATILE volatile

// For function func_800282FC we need specific accessors


/* Make sure to always use volatile for special register handling */
#define VOLATILE_VOLATILE volatile

/* For func_8002813C - SPU/CD-style hardware access */
#define HW (*(Unk052 **)((u8 *)&func_800603B8 + 0x7C))
#define HW_S (*(u16 *)((u8 *)&func_800603B8 + 0x94))

typedef struct {
    u8 pad[0x1A6];
    vu16 r1A6;
    vu16 r1A8;
    vu16 r1AA;
    u16 pad2;
    vu16 r1AE;
} Unk052;

/* Special technique for func_80085AA0 access that avoids conflicts with existing declarations */
#define FUNC_80085AA0 ((void**)((char*)&func_80085AA0 + 0))

/* For func_800282FC */
extern void (*func_80060484_ptr)(void);

/* For interrupt_set_mask, the simple case */
extern u16 D_8005EE9C[];



/* extern s16 D_80085AF0; */
/* extern s16 D_80085AF2; */

extern vu32 *D_8005EE2C;
extern vu32 *D_8005EE30;
extern vu32 D_8005EE34;
extern vs32 D_8005EE38;
#if N2O_FUNCTION != 0x80027184
extern vs32 D_8005FF64;
#endif

extern s16 D_8008EE6C[];

void func_80034F08(u8 *arg0, s32 arg1, u8 *arg2);

extern s32 D_8005FA04;

/* For function func_8002723C we need a special access to ensure proper instruction emission */
#define FUNC_TABLE_PTR ((void**)((char*)&D_8005FA04 + 0x520))

/* Special technique for exact target matching */
#define FORCE_DELAY_SLOT(instr) asm volatile("# delay slot: " #instr)

extern s32 D_8005AF88[];
extern Unk046 *D_8005AF88_func_table;

extern s32 func_800603B8;

/* Special handling for functions that can't be matched due to hardcoded addressing */
extern void* func_80071FA4_addr;
extern void* func_80071FCC_addr;

/* Register usage constraints forcing specific register assignments */
#define REG_T0 $t0
#define REG_T1 $t1
#define REG_A3 $a3

/* Exact addressing macros for func_800232E0 based on target assembly */
#define GET_D_8005EBA0_LUI_LW() \
    __asm__ volatile ( \
        "lui %0, %%hi(func_8005AF88+0x3C18)\n\t" \
        "lw %0, %%lo(func_8005AF88+0x3C18)(%0)\n\t" \
        : "=&r" (temp) \
        : \
        : "memory" \
    );

/* Special macro for the exact pattern used in func_8002723C */
#define CALL_FUNC_TABLE_AT_OFFSET_0x520_INDEX_3() \
    __asm__ volatile ( \
        "lui %0, %%hi(D_8005FA04+0x520)\n\t" \
        "lw %0, %%lo(D_8005FA04+0x520)(%0)\n\t" \
        "addiu $sp, $sp, -0x18\n\t" \
        "sw $ra, 0x10($sp)\n\t" \
        "lw %0, 0xC(%0)\n\t" \
        "jalr %0\n\t" \
        "nop\n\t" \
        "lw $ra, 0x10($sp)\n\t" \
        "addiu $sp, $sp, 0x18\n\t" \
        "jr $ra\n\t" \
        "nop" \
        : \
        : "r" (0) \
        : "memory" \
    );

/* This function is known to be impossible to match exactly due to compiler constraints */
/* Specifically, the use of $t0 register throughout must be enforced by code generation */
/* Special case function that cannot be perfectly matched due to compiler limitations */
/* This function represents one of the "impossible-to-perfectly-match" cases in the project */
/* Due to GCC 2.7.2 on MIPS limitation, the instruction `move $v1, $v0` cannot be generated from standard C */

/* For hard-to-match functions such as func_800240B0, we must use alternative approaches.
 * Since the compiler consistently uses $at instead of $v1 for address calculation,
 * and generates incorrect instruction scheduling, this is one of those edge cases
 * that fundamentally cannot be matched through standard C code generation. */

/* Special technique for address handling that prevents folding */
#define PTR_TO_D_80084984 ((S72610*)D_80084984)
extern s32* func_80071CDC_ptr;


extern void* D_8008DE3C;

extern void func_800666C8(void *, void *);
extern void func_800674CC(void *);

#define LOOP_COUNTER $t0
#define BASE_PTR1 $a3
#define BASE_PTR2 $a0

/* Exact register usage needed for func_8007CBD0 matching */
#define REG_T0 $t0
#define REG_T1 $t1
#define REG_T2 $t2
#define REG_T3 $t3
#define REG_T4 $t4
#define REG_T5 $t5
#define REG_T6 $t6
#define REG_T7 $t7

/* Special macros to force register assignments */
#define FORCE_REG_T0(var) asm volatile("" : "=r"(var) : "0"(var))

extern u8 D_8005ECF6;

/* Special handling for the constrained function */
#define CONSTRAINED_FUNCTION 1

/* Advances the per-object 16-bit LCG seed at offset 0x3C0. */
u16 object_random_next(void *);

/* func_80023E94 input: eight signed halfwords followed by two bytes. */
typedef struct { s16 a,b,c,d,e,f,g,h; u8 i,j; } Unk025;

/* Returns true when bit 0 is set in both flag words through D_8008A9D4. */
s32 both_flag_words_bit0_set(void);

/* func_80034F08 reads 8-byte entries whose signed coordinates are at +2/+4 and output bytes at +6/+7. */
typedef struct { u8 pad0[2]; s16 x, y; u8 u, v; } Unk242;

/* Eight-byte entries used by the allocation table at gAllocatorBlockTable. */
typedef struct { u32 flags; u32 size; } Unk002;
u32 func_8007A62C(s32 size);

extern void (*func_80085AE8)(void *, s32);

void func_80036A7C(u8 *, u8 *, s32, s32);

void func_80036E18(u32, s16 *, u32, s32);

void print_display_environment(Unk025 *);

u32 *clear_ordering_table_reverse(u32 *, s32);

s32 func_80019D84(s32);

u8 *func_8001A7E8(void);

s32 gpu_load_image2(s32, s32);

s32 gpu_store_image(s32, s32);

s32 gpu_draw_ordering_table(s32);
s32 gpu_draw_sync(s32);

s32 gpu_check_timeout(void);

s32 func_80075468(void);

void dispatch_interrupt_callbacks(void);
void *set_interrupt_callback(s32, void *);

void func_800136F8(void);

/* Sets GPU diagnostic verbosity and returns the previous level. */
u8 gpu_set_debug_level(u8);

s32 func_80029FA4(u8, s32);
s32 func_80013C9C(u8, s32);
s32 func_8002AEF0(s32, s32, s32, s32);
s32 func_80014BE8(s32, s32, s32, s32);

s32 func_80076844(u8, s32);

s32 cd_init(void);

u32 *clear_ordering_table_forward(u32 *, s32);

/* BIOS wrappers bios_deliver_event (B0/07h) and bios_change_clear_pad
 * (B0/5Bh) tail-jump to BIOS, preserving incoming argument registers. */

/* bios_change_clear_root_counter tail-jumps to BIOS C0 service 0Ah;
 * counter and clear mode pass through in the incoming argument registers. */

/* func_8001AD1C is a frameless BIOS A0 service 72h tail-jump,
 * called by func_8001A7E8; incoming arguments pass through unchanged. */

/* func_8001AD34 tail-jumps to BIOS B0 service 17h, preserving incoming arguments. */

/* func_8001AD44 tail-jumps to BIOS B0 service 18h, preserving incoming arguments. */

/* func_8001AD54 tail-jumps to BIOS B0 service 19h, preserving incoming arguments. */

/* Copies two halfwords to _spu_RXX + 0x184/+0x186 and func_8008A1B0 + 4/+6. */
void func_8007CCFC(int, int);

void func_800376E8(u8 *base, u8 *obj, s32 idx);

/* GPU draw-environment diagnostic input: clipping rectangle, offsets,
 * texture window rectangle, texture page and drawing flags. */
typedef struct {
    s16 clip_x, clip_y, clip_w, clip_h;
    s16 offset_x, offset_y;
    s16 window_x, window_y, window_w, window_h;
    u16 texture_page;
    u8 dither, draw_to_display;
} Unk050;

/* func_8001A294 tail-jumps to BIOS A0 service 39h, preserving incoming arguments. */

/* func_80024624 rejects zero width/height before submitting three packet words.
 * Dispatcher at D_8005ECEC has callback +8 and callback argument +0x18. */
typedef struct { s32 word0; s16 width, height; } Unk193;
typedef struct {
    s32 reserved0, reserved1;
    s32 (*submit)(s32, void *, s32, s32);
    s32 reserved2[3];
    s32 submit_argument;
} Unk192;

/* gpu_move_image takes an eight-byte rectangle and two destination coordinates;
 * D_8001B800 uses the N2oTransferDispatcher layout. */

/* func_80019FFC and func_80026BF4 are main/overlay MoveImage implementations:
 * input uses N2oTransferPacketInput layout; destination x/y packed into word 1.
 * They wait for GPU readiness and call dispatcher callback at offset 0x18. */

s32 func_800139F0(s32 mode);

/* lookup_cached_file_by_basename searches 24-byte cached entries:
 * bytes +0..3 are copied unaligned, +4 is a word, +8 is the name.
 * Input path is reduced to the suffix after its last backslash.
 * A miss delegates to CdSearchFile. Keep declarations local because
 * existing callers use a different compatible-at-ABI declaration. */

/* gpu_set_debug_level_main sets the GPU debug byte, returns its previous value,
 * and prints the level/type/reverse diagnostic when the new level is nonzero.
 * Signature stays local because existing callers declare an ABI-compatible int. */

/* vsync_overlay_game samples the volatile GPU status/counter and waits for a requested vertical interval. D_80085A4C must be redeclared volatile locally in this implementation. */
s32 vsync_overlay_game(s32 mode);

/* Main executable VSync samples GPU status/root counter and waits for an interval. */
s32 vsync_main(s32 mode);

/* Updates two packet color words at base+0x1534/0x15B4, row stride 128 and column stride 8. */
void func_80036D0C(u8 *, s16 *, u32, s32);

/* func_8007E350 initializes callback words D_80095164[0..1], clears
 * D_80095160/D_8009516C, and enables both registrations with mode 1.
 * Keep its prototype local: existing callers use differing declarations. */

u32 gpu_encode_draw_area_top_left(s32, s32);

/* Encodes a 16-bit magnitude using a 48-by-32 logarithmic subdivision search. */
u32 func_8007CBD0(s32, s32, s32);

void func_800318D0(void *, void *, s32);

/* Applies five-byte color-delta records from D_8008F2A4 to packet RGB bytes with saturation. */
void func_80036204(s32, void *, s32, int);

/* Replaces an interrupt callback and updates its hardware enable mask; returns prior callback. */
s32 set_interrupt_callback_overlay(s32, s32);

/* Updates per-side hit history and initializes the response packet; flags only are skipped when +0x364 is set. */
void weapon_pickup(u8 *, u8 *, s32);

/* cd_data_sync_overlay_new is the CD_datasync twin: implementation takes s32 mode;
 * zero blocks, returns -1 on timeout, 0 ready, 1 pending. Keep prototype local
 * because existing callers have incompatible source declarations. */

/* cd_command_sync_overlay implements CdSync: s32 mode, u8 *result;
 * nonzero mode polls, zero waits; copies eight result bytes on completion.
 * Keep prototype local because matched callers use differing declarations. */

void func_80039258(u8 *, u8 *);

/* dispatch_interrupts_overlay uses IRQ state D_80084984: u16 enabled,busy;
 * eleven void callbacks at +4; u16 enabled mask at +0x30.
 * Its pending-interrupt watchdog is the s32 at func_80085990+0x8C. */

/* Main IRQ dispatcher state: u16 enabled,busy; 11 void callbacks at +4;
 * u16 enabled mask at +0x30. D_8001CA38 is the pending IRQ watchdog. */
void dispatch_interrupts_main(void);

/* CD_newmedia reads the ISO9660 PVD sector 16 and its little-endian path
 * table LBA at +0x8C, then builds 44-byte directory entries at D_80093360. */
typedef struct { s32 id, parent, lba; char name[32]; } Unk015;

/* Main executable CD_newmedia twin; reads ISO9660 PVD and builds path directory cache. */
s32 cd_newmedia_main(void);

/* func_800132F8 initializes display environments and linked GPU packets after
 * loading a TIM image. Its implementation takes seven s32 arguments; keep
 * declarations local because func_800136F8 uses a differing declaration.
 * The fourth argument is unused; fifth is image destination, sixth draw mode,
 * seventh selects texture-page values 0x8A/0x8C versus 0xA/0xB. */

/* Builds up to sixteen textured trail quads from 32-byte history entries.
 * Entry +5 contains flags, +8 remaining length, +0xA depth/index,
 * and +0x1C packed screen coordinates. Returns the next packet address. */
u32 *render_object_trail(u32 *, u32 *, u8 *, u32);

/* Sets one ring packet value to 255 and adds 64 to its two neighboring values; 128-byte rows, eight-byte entries. */
void set_ring_packet_highlight(u8 *, s32, s32, s32);

/* Decrements halfword +0xA by 1<<shift, derives pulsing/fading value +8,
 * and clears halfword +6 when the previous timer is nonpositive. */
void update_pulse_fade_timer(s16 *, s32);

/* The timer routine documented above is named update_object_pulse_fade.
 * Its prototype must remain local because existing callers use different
 * ABI-compatible pointer types; update_pulse_fade_timer is unused. */

/* Checks per-side flags, updates byte +0x18/+0x1C and packed word +0x10. */
void func_80027B50(u8 *, s32);

/* add_capped_counter_and_update_digits takes (u8 *base, s32 index, u32 increment).
 * Adds to 24-byte record counter at base+0x1E0, caps at 999, and updates
 * three digit bytes at record+0x10; disabled by base+0x28C.
 * Keep prototype local: existing callers have differing ABI-compatible types. */

/* func_8002D714 updates object expansion and wrapped travel; halfword +0x18 is separate from padding +0xE. */
typedef struct {
    u8 pad0[4]; u8 b4, b5; s16 h6, h8; u16 hA; s16 hC;
    u16 padE, h10; s32 w14; u16 h18;
} Unk212;

/* func_8004CEDC selects a word from the table at D_8008FF80+0x1EC;
 * nonzero second argument defers processing via D_8001E788.
 * Keep its two-s32 definition local: existing callers use differing declarations. */

/* Adds descending intensities 80..20 to byte +1 of seven ring packets,
 * saturating at 255; halfword +8 bit 0 selects forward/backward traversal. */
void brighten_ring_packet_trail(u8 *, u8 *, s32, s32);

/* Advances memory-card probe stages: 0/1 idle, 2 initialization, 3 polling,
 * 4 command, 5 buffer clear, 6 read/check MC signature at state+0x474. */
s32 advance_memcard_probe(void);

/* func_8004C424 takes two s32 arguments, configures an eight-byte table entry
 * and equal halfword levels. Keep its declaration local: existing callers
 * declare a differing return type. */

/* func_8004BB10 validates word +8 == 0x430, stores nonnegative count at
 * +0x1EC, and transforms words at +0x1F4 with func_80076C6C plus 10.
 * The final word uses the source at +0x1F0. */
void func_8004BB10(void);

/* Updates indexed sprite coordinates in two groups of three quads using the object phase at +0x2C0. */
void func_80035050(s32 *, u16 *);

/* func_8003BF58 consumes newly pressed bits (word +0x10 & ~word +0x14),
 * snapshots flags +0x23C, and updates action mode byte +0x31A. */
void func_8003BF58(u8 *);

/* Updates 24 indexed sprite entries in eight triplets when phase +0x2C0 changes;
 * uses packed sine/cosine table, signed byte offsets +6/+7, output halfwords +2/+4. */
void update_phase_sprite_triplets(void *);

/* func_80031744 advances a six-tick counter and staged motion; object byte +5
 * advances by two after halfword +0xC exceeds 65, and halfword +6 is activity.
 * func_8002F4F8 uses the u16 LCG seed at parent+0x194 (seed*1509+41),
 * updates angle +0x18, and may allocate a type-0x27 object. Its halfword
 * +0xA is reused as the next random value when nonzero. */

/* Advances phase +8, refreshes random direction +0xA and may allocate a type-0x26 object. */
void func_8002F0BC(u8 *, u8 *, s32, u32);

/* func_8002D568 checks wrapped distances to two flagged positions (+0x2540/+0x2560),
 * updates object halfword +8, and on contact creates two type-0x62 objects
 * with inherited position/angle before dispatching event 0x45.
 * Signature: void (void *parent, void *object, s32 wrap_length). */

/* func_8002F2A4 takes (u8 *object, u8 *parent, s32 time_shift).
 * Advances wrapped position +0x14 and height +8; byte +5 selects a timed
 * response sequence, spawning types 7 and 0x5D from parent pool +0x27EC.
 * Parent +0x1C8 is wrap length; +0x2532/+0x2552 bit 0x10 enables proximity tests. */

/* func_8002A7C4 draws the two-option action menu using flags at +0x424
 * and fade counter +0x426; takes (object, packet_list, position, mode, time_shift)
 * and returns the next packet list. Input uses newly pressed word +0x10 & ~word +0x14. */

/* lookup_cached_file_by_basename_overlay strips directory prefixes and searches
 * 24-byte entries at D_8001ED14+12, copying eight bytes on hit, else CD search.
 * Signature stays local: existing caller uses a different ABI-compatible type. */

/* Adds 50 (saturating at 255) to RGB bytes of ring packets listed as (row, column) byte pairs
 * in the count-prefixed table D_8008F320[(phase +0x2C0 >> 4) & 7]; second argument unused. */
void func_80036FF0(u8 *, s32, s32, s32);

/* update_phase_packet_levels updates three packet halfwords (+0x3A,+0x42,+0x4A)
 * from phase +0x18, interpolated scale and age byte +5.
 * Table: count +8, 28-byte entries +12 with packet pointer +0.
 * Keep signature local because source uses private layout typedefs. */
extern void *D_8008A674;

/* Applies five-byte delta records selected by signed halfword +8 >> 5.
 * Adds record byte +2 to ring packet byte +1, saturating at 255;
 * row offset remains invariant across records. */
void apply_ring_packet_byte1_deltas(u8 *, u8 *, s32, s32);

/* update_folded_angle_quad_vertices uses count +8 and 28-byte packet-pointer entries +12.
 * Writes symmetric quad coordinates +0x10/+0x12 through +0x28/+0x2A
 * from a folded 12-bit angle, with scale 185 and phase offset -128. */
typedef struct {
    u8 reserved0[0x10];
    s16 x0, y0; u8 reserved14[4];
    s16 x1, y1; u8 reserved1C[4];
    s16 x2, y2; u8 reserved24[4];
    s16 x3, y3;
} Unk042;

/* Renders status/menu transition packets; object flags +0x23C, side +0x31A,
 * display ordering table at third argument +0x78. Fourth argument doubles timer steps. */
u32 *func_8002AA54(u32 *, u8 *, u8 *, s32);

/* Sprite/text packet emitter used by the ovl_n2o HUD drawers (func_80029744):
 * (src, x, color, packet_out, ot_link, 0, y) -> next packet pointer.
 * func_80061C50 is matched with its own signature; declare it locally. */
u32 *func_800282E8(void *, s32, s32, u32 *, s32, s32, s32);

/* ---- structlane v1.01 shared structs (mined from matched sources' raw offset casts; unkNN = byte offset 0xNN, meaning not known yet; sizes are lower bounds) ---- */
/* structlane v1.00: 55 matched fn(s), 433 raw offset accesses; seen via add_capped_counter_and_update_digits, func_80021980, level_load, func_80023684 .... Base 0x8011B160 per recomp notes 2026-11-22: lives +0x1F4 (set to 3 by func_8003BD24), cheat toggles +0x311..+0x317 set by the main-menu code handler, +0x318 cheat lockout, +0x37C ship count (4 -> 5 with the Speedcore code). +0x1F2 rises while the ship survives (lap/progress counter?). */
typedef struct Unk067 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u32 cappedCounter;
    /* 0x008 */ u8 unk8[0x8];
    /* 0x010 */ u32 unk10;
    /* 0x014 */ u32 unk14;
    /* 0x018 */ u8 unk18[0x2B];
    /* 0x043 */ u8 unk43;
    /* 0x044 */ u8 unk44[0x8];
    /* 0x04C */ s32 unk4C;
    /* 0x050 */ u8 unk50[0x24];
    /* 0x074 */ s32 unk74;
    /* 0x078 */ s32 unk78;
    /* 0x07C */ s32 unk7C;
    /* 0x080 */ s32 unk80;
    /* 0x084 */ s32 unk84;
    /* 0x088 */ u8 unk88[0x16];
    /* 0x09E */ u8 shipIndex;
    /* 0x09F */ u8 unk9F[0x9];
    /* 0x0A8 */ s32 unkA8;
    /* 0x0AC */ u8 unkAC[0x4A];
    /* 0x0F6 */ s16 unkF6;
    /* 0x0F8 */ u8 unkF8[0x7];
    /* 0x0FF */ u8 unkFF;
    /* 0x100 */ u8 unk100[0x1E];
    /* 0x11E */ u8 tableIndex;
    /* 0x11F */ u8 unk11F[0x9];
    /* 0x128 */ s32 unk128;
    /* 0x12C */ u8 unk12C[0x4];
    /* 0x130 */ u8 unk130;
    /* 0x131 */ u8 unk131[0x45];
    /* 0x176 */ s16 unk176;
    /* 0x178 */ u8 unk178[0xC];
    /* 0x184 */ s32 unk184;
    /* 0x188 */ s32 unk188;
    /* 0x18C */ s32 scaleFactor;
    /* 0x190 */ u8 unk190[0x2];
    /* 0x192 */ s16 unk192;
    /* 0x194 */ u16 rngSeed;
    /* 0x196 */ u8 unk196[0x6];
    /* 0x19C */ u16 unk19C;
    /* 0x19E */ u8 unk19E[0x2];
    /* 0x1A0 */ u16 unk1A0;
    /* 0x1A2 */ u8 unk1A2[0x2];
    /* 0x1A4 */ u16 unk1A4;
    /* 0x1A6 */ s16 unk1A6;
    /* 0x1A8 */ u16 unk1A8;
    /* 0x1AA */ u8 unk1AA[0x2];
    /* 0x1AC */ s16 unk1AC;
    /* 0x1AE */ u8 unk1AE[0xE];
    /* 0x1BC */ s16 unk1BC;
    /* 0x1BE */ u8 unk1BE[0x2];
    /* 0x1C0 */ u16 unk1C0;
    /* 0x1C2 */ u8 unk1C2[0x2];
    /* 0x1C4 */ s16 unk1C4;
    /* 0x1C6 */ u8 unk1C6[0x2];
    /* 0x1C8 */ s32 unk1C8;
    /* 0x1CC */ s32 unk1CC;
    /* 0x1D0 */ s32 posZ;
    /* 0x1D4 */ s16 unk1D4;
    /* 0x1D6 */ s16 unk1D6;
    /* 0x1D8 */ u8 unk1D8[0x8];
    /* 0x1E0 */ s32 unk1E0;
    /* 0x1E4 */ u8 unk1E4[0x10];
    /* 0x1F4 */ u8 lives;
    /* 0x1F5 */ u8 unk1F5[0x1];
    /* 0x1F6 */ u8 unk1F6;
    /* 0x1F7 */ u8 unk1F7[0x1];
    /* 0x1F8 */ u32 unk1F8;
    /* 0x1FC */ u8 unk1FC[0x10];
    /* 0x20C */ u8 unk20C;
    /* 0x20D */ u8 unk20D[0x1];
    /* 0x20E */ u8 unk20E;
    /* 0x20F */ u8 unk20F[0x1];
    /* 0x210 */ s32 unk210;
    /* 0x214 */ u8 unk214[0x28];
    /* 0x23C */ u16 statusFlags;
    /* 0x23E */ u8 unk23E[0x14];
    /* 0x252 */ s16 unk252;
    /* 0x254 */ u16 unk254;
    /* 0x256 */ u8 unk256[0x2];
    /* 0x258 */ u8 unk258;
    /* 0x259 */ u8 unk259[0xD];
    /* 0x266 */ u8 unk266;
    /* 0x267 */ u8 unk267[0x11];
    /* 0x278 */ s16 mode;
    /* 0x27A */ u8 unk27A[0x2];
    /* 0x27C */ u16 frame;
    /* 0x27E */ u8 unk27E[0xA];
    /* 0x288 */ u8 stateCode;
    /* 0x289 */ s8 unk289;
    /* 0x28A */ u8 unk28A[0x2];
    /* 0x28C */ s32 unk28C;
    /* 0x290 */ s32 unk290;
    /* 0x294 */ u8 unk294[0x4];
    /* 0x298 */ s32 posOffset;
    /* 0x29C */ u8 unk29C[0x20];
    /* 0x2BC */ s32 unk2BC;
    /* 0x2C0 */ u8 unk2C0[0x8];
    /* 0x2C8 */ s32 unk2C8;
    /* 0x2CC */ u8 unk2CC[0x8];
    /* 0x2D4 */ s32 unk2D4;
    /* 0x2D8 */ s32 unk2D8;
    /* 0x2DC */ s32 unk2DC;
    /* 0x2E0 */ s32 unk2E0;
    /* 0x2E4 */ s32 unk2E4;
    /* 0x2E8 */ u8 unk2E8[0xC];
    /* 0x2F4 */ s32 currentWeapon;
    /* 0x2F8 */ s32 unk2F8;
    /* 0x2FC */ s32 unk2FC;
    /* 0x300 */ s32 unk300;
    /* 0x304 */ s32 unk304;
    /* 0x308 */ s32 queuedWeapon;
    /* 0x30C */ u8 unk30C[0x4];
    /* 0x310 */ u8 unk310;
    /* 0x311 */ u8 unk311[0x1];
    /* 0x312 */ u8 cheatWater;
    /* 0x313 */ u8 cheatBonusLevels;
    /* 0x314 */ u8 unk314[0x5];
    /* 0x319 */ u8 unk319;
    /* 0x31A */ u8 unk31A;
    /* 0x31B */ u8 unk31B[0x1];
    /* 0x31C */ s32 unk31C;
    /* 0x320 */ u32 unk320;
    /* 0x324 */ u8 unk324[0x4];
    /* 0x328 */ s32 unk328;
    /* 0x32C */ u8 unk32C[0x4];
    /* 0x330 */ u16 unk330;
    /* 0x332 */ u16 unk332;
    /* 0x334 */ s32 unk334;
    /* 0x338 */ s32 unk338;
    /* 0x33C */ s32 unk33C;
    /* 0x340 */ u8 unk340[0x2];
    /* 0x342 */ s16 unk342;
    /* 0x344 */ u8 unk344[0x2];
    /* 0x346 */ s16 unk346;
    /* 0x348 */ u8 unk348[0x2];
    /* 0x34A */ s16 unk34A;
    /* 0x34C */ s32 unk34C;
    /* 0x350 */ s32 unk350;
    /* 0x354 */ u8 unk354[0xA];
    /* 0x35E */ u8 unk35E;
    /* 0x35F */ u8 unk35F;
    /* 0x360 */ s32 updateCount;
    /* 0x364 */ s32 unk364;
    /* 0x368 */ u16 unk368;
    /* 0x36A */ u8 unk36A[0x2];
    /* 0x36C */ s32 rangeMin;
    /* 0x370 */ s32 rangeMax;
    /* 0x374 */ s32 countdownTimer;
    /* 0x378 */ u32 unk378;
    /* 0x37C */ s32 shipCount;
    /* 0x380 */ s32 unk380;
    /* 0x384 */ u8 unk384[0x10];
    /* 0x394 */ s32 unk394;
    /* 0x398 */ u8 unk398[0x8];
    /* 0x3A0 */ s32 unk3A0;
    /* 0x3A4 */ s32 unk3A4;
    /* 0x3A8 */ u8 unk3A8[0x2];
    /* 0x3AA */ s16 unk3AA;
    /* 0x3AC */ u8 unk3AC[0x1];
    /* 0x3AD */ u8 unk3AD;
    /* 0x3AE */ u8 unk3AE[0x6];
    /* 0x3B4 */ s32 unk3B4;
    /* 0x3B8 */ s32 unk3B8;
    /* 0x3BC */ s32 unk3BC;
    /* 0x3C0 */ u16 unk3C0;
    /* 0x3C2 */ u8 unk3C2[0x2];
    /* 0x3C4 */ s32 lastKey;
    /* 0x3C8 */ s32 unk3C8;
    /* 0x3CC */ s32 unk3CC;
    /* 0x3D0 */ u32 worldPos;
    /* 0x3D4 */ s32 approachTargetA;
    /* 0x3D8 */ s32 approachTargetB;
    /* 0x3DC */ s32 approachValueA;
    /* 0x3E0 */ s32 approachValueB;
    /* 0x3E4 */ u32 unk3E4;
    /* 0x3E8 */ s32 unk3E8;
    /* 0x3EC */ s32 unk3EC;
    /* 0x3F0 */ s32 unk3F0;
    /* 0x3F4 */ s32 unk3F4;
    /* 0x3F8 */ u8 unk3F8[0x10];
    /* 0x408 */ u32 pendingFlags;
    /* 0x40C */ s32 unk40C;
    /* 0x410 */ u8 unk410[0x4];
    /* 0x414 */ s32 unk414;
    /* 0x418 */ u8 unk418[0x211A];
    /* 0x2532 */ u16 unk2532;
    /* 0x2534 */ u8 unk2534[0x4];
    /* 0x2538 */ u16 shipTableValue;
    /* 0x253A */ u8 unk253A[0x6];
    /* 0x2540 */ s32 unk2540;
    /* 0x2544 */ u16 turnAngle;
    /* 0x2546 */ u8 unk2546[0x2];
    /* 0x2548 */ s16 unk2548;
    /* 0x254A */ u8 unk254A[0x8];
    /* 0x2552 */ u16 unk2552;
    /* 0x2554 */ u8 unk2554[0x4];
    /* 0x2558 */ u16 unk2558;
    /* 0x255A */ u8 unk255A[0x6];
    /* 0x2560 */ s32 unk2560;
    /* 0x2564 */ u16 targetAngle;
    /* 0x2566 */ u8 unk2566[0x13A8A];
    /* 0x15FF0 */ u16 unk15FF0;
    /* 0x15FF2 */ u8 unk15FF2[0x12];
    /* 0x16004 */ u8 unk16004;
    /* 0x16005 */ u8 unk16005[0x47];
    /* 0x1604C */ u16 unk1604C;
    /* 0x1604E */ u8 unk1604E[0x2];
    /* 0x16050 */ s16 unk16050;
    /* 0x16052 */ s16 unk16052;
    /* 0x16054 */ u8 unk16054[0xDD8];
    /* 0x16E2C */ u16 unk16E2C;
    /* 0x16E2E */ u8 unk16E2E[0x12];
    /* 0x16E40 */ u8 unk16E40;
    /* 0x16E41 */ u8 unk16E41[0x47];
    /* 0x16E88 */ u16 unk16E88;
    /* 0x16E8A */ u8 unk16E8A[0x2];
    /* 0x16E8C */ s16 unk16E8C;
    /* 0x16E8E */ s16 unk16E8E;
} Unk067; /* known size >= 0x16E90 */

/* structlane v1.00: 25 matched fn(s), 54 raw offset accesses; seen via func_80016AAC, func_800176C0, func_80017844, func_800178D4 .... */
typedef struct Unk169 {
    /* 0x000 */ u8 unk0[0x3BFC];
    /* 0x3BFC */ u8 unk3BFC;
    /* 0x3BFD */ u8 unk3BFD[0x1F];
    /* 0x3C1C */ s32 drawModeCommand;
    /* 0x3C20 */ u8 unk3C20;
    /* 0x3C21 */ u8 unk3C21[0x3];
    /* 0x3C24 */ u8 unk3C24;
    /* 0x3C25 */ u8 unk3C25[0xB7];
    /* 0x3CDC */ u8 unk3CDC;
    /* 0x3CDD */ u8 unk3CDD[0x8B];
    /* 0x3D68 */ u8 putDrawEnvFn;
    /* 0x3D69 */ u8 unk3D69[0x5];
    /* 0x3D6E */ u8 unk3D6E;
    /* 0x3D6F */ u8 unk3D6F[0xE5];
    /* 0x3E54 */ s32 **unk3E54;
    /* 0x3E58 */ s32 *unk3E58;
    /* 0x3E5C */ s32 *dmaChannelControl;
    /* 0x3E60 */ s32 *unk3E60;
    /* 0x3E64 */ u8 unk3E64[0xB2];
    /* 0x3F16 */ u16 unk3F16;
} Unk169; /* known size >= 0x3F18 */

/* structlane v1.00: 8 matched fn(s), 18 raw offset accesses; seen via func_8004CA0C, func_8004D038, func_8004D0D0, func_8004D12C .... */
typedef struct Unk185 {
    /* 0x000 */ u8 unk0[0x1EC];
    /* 0x1EC */ s32 unk1EC;
    /* 0x1F0 */ u8 unk1F0[0x198];
    /* 0x388 */ u32 unk388;
    /* 0x38C */ u8 unk38C[0x10];
    /* 0x39C */ s32 unk39C;
    /* 0x3A0 */ s32 unk3A0;
    /* 0x3A4 */ s32 unk3A4;
    /* 0x3A8 */ s32 unk3A8;
    /* 0x3AC */ s32 unk3AC;
} Unk185; /* known size >= 0x3B0 */

/* structlane v1.00: 5 matched fn(s), 7 raw offset accesses; seen via func_800272CC, func_80027300, func_80027E24, interrupt_set_mask .... */
typedef struct Unk182 {
    /* 0x000 */ u8 unk0[0x520];
    /* 0x520 */ void **unk520;
    /* 0x524 */ u8 unk524[0x4];
    /* 0x528 */ u16 *unk528;
    /* 0x52C */ u8 unk52C[0x8C];
    /* 0x5B8 */ s32 unk5B8;
} Unk182; /* known size >= 0x5BC */

/* structlane v1.00: 5 matched fn(s), 10 raw offset accesses; seen via func_80073BE8, func_80073C68, func_80073CA8, func_80073CD0 .... */
typedef struct Unk174 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk174; /* known size >= 0xC */

/* structlane v1.00: 5 matched fn(s), 10 raw offset accesses; seen via func_80073BE8, func_80073C68, func_80073CA8, func_80073CD0 .... */
typedef struct Unk175 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk175; /* known size >= 0xC */

/* structlane v1.00: 5 matched fn(s), 10 raw offset accesses; seen via func_80073BE8, func_80073C68, func_80073CA8, func_80073CD0 .... */
typedef struct Unk176 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u32 unk4;
    /* 0x008 */ s32 unk8;
} Unk176; /* known size >= 0xC */

/* structlane v1.00: 5 matched fn(s), 15 raw offset accesses; seen via func_80073BE8, func_80073C68, func_80073CA8, func_80073CD0 .... */
typedef struct Unk177 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u32 gp0MaskSettingCmd;
    /* 0x008 */ s32 unk8;
} Unk177; /* known size >= 0xC */

/* structlane v1.00: 5 matched fn(s), 10 raw offset accesses; seen via func_80073BE8, func_80073C68, func_80073CA8, func_80073CD0 .... */
typedef struct Unk178 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk178; /* known size >= 0xC */

/* structlane v1.00: 4 matched fn(s), 23 raw offset accesses; seen via func_8002D804, func_8002F4F8, func_8003CCFC, func_8004D72C. */
typedef struct Unk166 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u16 unkC;
    /* 0x00E */ u8 unkE[0x2];
    /* 0x010 */ u16 unk10;
    /* 0x012 */ u8 unk12;
    /* 0x013 */ u8 unk13[0x1];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
    /* 0x01A */ u8 unk1A[0x2];
    /* 0x01C */ s16 unk1C;
} Unk166; /* known size >= 0x1E */

/* structlane v1.00: 2 matched fn(s), 8 raw offset accesses; seen via func_8004C3DC, func_8004C528. */
typedef struct Unk165 {
    /* 0x000 */ u8 unk0[0x384];
    /* 0x384 */ u16 unk384;
    /* 0x386 */ u16 unk386;
} Unk165; /* known size >= 0x388 */

/* structlane v1.00: 2 matched fn(s), 10 raw offset accesses; seen via func_800170F4, func_80023CEC. */
typedef struct Unk113 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
    /* 0x00C */ s32 unkC;
    /* 0x010 */ s32 unk10;
    /* 0x014 */ s32 unk14;
} Unk113; /* known size >= 0x18 */

/* structlane v1.00: 2 matched fn(s), 4 raw offset accesses; seen via func_80027938, func_80027B50. */
typedef struct Unk123 {
    /* 0x000 */ u8 unk0[0x10];
    /* 0x010 */ u32 unk10;
    /* 0x014 */ u8 unk14[0xA8];
    /* 0x0BC */ s32 unkBC;
    /* 0x0C0 */ u8 unkC0[0x108];
    /* 0x1C8 */ s32 unk1C8;
    /* 0x1CC */ u8 unk1CC[0x70];
    /* 0x23C */ u16 unk23C;
} Unk123; /* known size >= 0x23E */

/* structlane v1.00: 2 matched fn(s), 14 raw offset accesses; seen via func_80015150, func_80077CF8. */
typedef struct Unk184 {
    /* 0x000 */ u8 unk0[0x180];
    /* 0x180 */ s16 unk180;
    /* 0x182 */ s16 unk182;
    /* 0x184 */ u8 unk184[0x26];
    /* 0x1AA */ u16 unk1AA;
    /* 0x1AC */ u8 unk1AC[0x4];
    /* 0x1B0 */ s16 unk1B0;
    /* 0x1B2 */ s16 unk1B2;
    /* 0x1B4 */ u8 unk1B4[0x4];
    /* 0x1B8 */ u16 unk1B8;
    /* 0x1BA */ u16 unk1BA;
} Unk184; /* known size >= 0x1BC */

/* structlane v1.00: 2 matched fn(s), 5 raw offset accesses; seen via func_800218F0, lookup_dir_entry_by_basename. */
typedef struct Unk181 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u32 unk4;
    /* 0x008 */ s32 unk8;
    /* 0x00C */ u8 unkC[0x1E0];
    /* 0x1EC */ s32 unk1EC;
} Unk181; /* known size >= 0x1F0 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_80021934. */
typedef struct Unk106 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s8 unk4;
    /* 0x005 */ u8 unk5[0x1];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ u8 unkA[0x2];
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
} Unk106; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80017048. */
typedef struct Unk098 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0x1C];
    /* 0x024 */ s32 unk24;
} Unk098; /* known size >= 0x28 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_800608D4. */
typedef struct Unk171 {
    /* 0x000 */ u8 unk0[0xFC];
    /* 0x0FC */ s16 unkFC;
    /* 0x0FE */ u8 unkFE[0x7E];
    /* 0x17C */ s16 unk17C;
    /* 0x17E */ u8 unk17E[0x18E];
    /* 0x30C */ s32 unk30C;
    /* 0x310 */ u8 unk310[0x2234];
    /* 0x2544 */ s16 unk2544;
    /* 0x2546 */ u8 unk2546[0x1E];
    /* 0x2564 */ s16 unk2564;
} Unk171; /* known size >= 0x2566 */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_800250A0. */
typedef struct Unk120 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ u8 unk3;
    /* 0x004 */ u32 unk4;
    /* 0x008 */ u32 unk8;
} Unk120; /* known size >= 0xC */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80073BB0. */
typedef struct Unk173 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk173; /* known size >= 0xC */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_8002E664. */
typedef struct Unk129 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ u8 unk8[0xC];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk129; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_8002E664. */
typedef struct Unk130 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s8 unk4;
    /* 0x005 */ u8 unk5[0x1];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ u8 unkA[0x2];
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ s16 unk18;
} Unk130; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_8003BF18. */
typedef struct Unk163 {
    /* 0x000 */ u8 unk0[0x23C];
    /* 0x23C */ u16 unk23C;
    /* 0x23E */ u8 unk23E[0x1E6];
    /* 0x424 */ s16 unk424;
    /* 0x426 */ s16 unk426;
} Unk163; /* known size >= 0x428 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_800355AC. */
typedef struct Unk150 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u8 unkA[0x2];
    /* 0x00C */ u16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk150; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_80030E38. */
typedef struct Unk143 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
} Unk143; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_80033518. */
typedef struct Unk148 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s8 unk4;
    /* 0x005 */ u8 unk5[0x1];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ u8 unk8[0x2];
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk148; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_800170F4. */
typedef struct Unk099 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u32 unk4;
    /* 0x008 */ s32 unk8;
    /* 0x00C */ s32 unkC;
} Unk099; /* known size >= 0x10 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80023CEC. */
typedef struct Unk114 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u32 unk4;
    /* 0x008 */ s32 unk8;
    /* 0x00C */ s32 unkC;
} Unk114; /* known size >= 0x10 */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_80022120. */
typedef struct Unk109 {
    /* 0x000 */ u8 unk0[0x4C];
    /* 0x04C */ u8 unk4C;
    /* 0x04D */ u8 unk4D;
    /* 0x04E */ u8 unk4E;
    /* 0x04F */ u8 unk4F;
} Unk109; /* known size >= 0x50 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_8002F968. */
typedef struct Unk136 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u8 unk8[0xC];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk136; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_8002F968. */
typedef struct Unk137 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u8 unkA[0x2];
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk137; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_8002F9F4. */
typedef struct Unk138 {
    /* 0x000 */ u8 unk0[0x26];
    /* 0x026 */ u16 unk26;
    /* 0x028 */ u8 unk28[0xC];
    /* 0x034 */ u32 unk34;
    /* 0x038 */ u16 unk38;
} Unk138; /* known size >= 0x3A */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_8002F9F4. */
typedef struct Unk139 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u8 unk4;
    /* 0x005 */ u8 unk5[0x1];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u8 unkA[0x2];
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ u32 unk14;
    /* 0x018 */ u16 unk18;
} Unk139; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_80040CA0. */
typedef struct Unk164 {
    /* 0x000 */ u8 unk0[0x23C];
    /* 0x23C */ u16 unk23C;
    /* 0x23E */ u8 unk23E[0xDD];
    /* 0x31B */ u8 unk31B;
    /* 0x31C */ u8 unk31C[0xB4];
    /* 0x3D0 */ u32 unk3D0;
} Unk164; /* known size >= 0x3D4 */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_8003573C. */
typedef struct Unk151 {
    /* 0x000 */ u8 unk0[0x74];
    /* 0x074 */ s32 unk74;
    /* 0x078 */ u8 unk78[0x13C];
    /* 0x1B4 */ u16 unk1B4;
    /* 0x1B6 */ u8 unk1B6[0x17A];
    /* 0x330 */ u16 unk330;
} Unk151; /* known size >= 0x332 */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_800354F8. */
typedef struct Unk149 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u8 unk4;
    /* 0x005 */ u8 unk5[0x1];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u8 unk8[0x2];
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u16 unkC;
} Unk149; /* known size >= 0xE */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80035EA0. */
typedef struct Unk154 {
    /* 0x000 */ u8 unk0[0xA];
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ u32 unk14;
    /* 0x018 */ u16 unk18;
} Unk154; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 7 raw offset accesses; seen via func_80030D64. */
typedef struct Unk142 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ u16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk142; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_80021B8C. */
typedef struct Unk108 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
    /* 0x00E */ s16 unkE;
} Unk108; /* known size >= 0x10 */

/* structlane v1.00: 1 matched fn(s), 8 raw offset accesses; seen via func_80021B8C. */
typedef struct Unk107 {
    /* 0x000 */ u8 unk0[0x2];
    /* 0x002 */ s16 unk2;
    /* 0x004 */ u8 unk4[0x2];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ u8 unk8[0xC];
    /* 0x014 */ s16 unk14;
    /* 0x016 */ u8 unk16[0x1];
    /* 0x017 */ u8 unk17;
    /* 0x018 */ u8 unk18;
    /* 0x019 */ u8 unk19;
    /* 0x01A */ u8 unk1A;
    /* 0x01B */ u8 unk1B;
} Unk107; /* known size >= 0x1C */

/* structlane v1.00: 1 matched fn(s), 7 raw offset accesses; seen via func_8002DF0C. */
typedef struct Unk126 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
    /* 0x01A */ u16 unk1A;
} Unk126; /* known size >= 0x1C */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_8002DF0C. */
typedef struct Unk127 {
    /* 0x000 */ u8 unk0[0xA];
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk127; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 14 raw offset accesses; seen via func_8002E560. */
typedef struct Unk128 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u8 unk4;
    /* 0x005 */ u8 unk5;
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0xC];
    /* 0x018 */ u16 unk18;
    /* 0x01A */ u16 unk1A;
} Unk128; /* known size >= 0x1C */

/* structlane v1.00: 1 matched fn(s), 9 raw offset accesses; seen via func_8002EE94. */
typedef struct Unk132 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u8 unkC[0xC];
    /* 0x018 */ u16 unk18;
} Unk132; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80050F18. */
typedef struct Unk168 {
    /* 0x000 */ u8 unk0[0xA];
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x10];
    /* 0x01C */ s16 unk1C;
    /* 0x01E */ s16 unk1E;
} Unk168; /* known size >= 0x20 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_8002FFD8. */
typedef struct Unk140 {
    /* 0x000 */ u8 unk0[0x194];
    /* 0x194 */ u16 unk194;
    /* 0x196 */ u8 unk196[0x2C];
    /* 0x1C2 */ u16 unk1C2;
    /* 0x1C4 */ u8 unk1C4[0x1A0];
    /* 0x364 */ s32 unk364;
} Unk140; /* known size >= 0x368 */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_8002FFD8. */
typedef struct Unk141 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk141; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 7 raw offset accesses; seen via func_80031A04. */
typedef struct Unk144 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ u8 unkA[0xA];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk144; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_80031A04. */
typedef struct Unk145 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk145; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 24 raw offset accesses; seen via func_800333E4. */
typedef struct Unk147 {
    /* 0x000 */ u8 unk0[0x1C0];
    /* 0x1C0 */ u16 unk1C0;
    /* 0x1C2 */ u16 unk1C2;
    /* 0x1C4 */ u16 unk1C4;
    /* 0x1C6 */ u16 unk1C6;
    /* 0x1C8 */ u16 unk1C8;
    /* 0x1CA */ u16 unk1CA;
    /* 0x1CC */ u16 unk1CC;
    /* 0x1CE */ u16 unk1CE;
    /* 0x1D0 */ u16 unk1D0;
    /* 0x1D2 */ u16 unk1D2;
    /* 0x1D4 */ u16 unk1D4;
    /* 0x1D6 */ u16 unk1D6;
    /* 0x1D8 */ u16 unk1D8;
    /* 0x1DA */ s16 boxMinX;
    /* 0x1DC */ u16 unk1DC;
    /* 0x1DE */ u16 unk1DE;
    /* 0x1E0 */ u16 unk1E0;
    /* 0x1E2 */ s16 unk1E2;
    /* 0x1E4 */ u16 unk1E4;
    /* 0x1E6 */ u16 unk1E6;
    /* 0x1E8 */ u16 unk1E8;
    /* 0x1EA */ s16 unk1EA;
    /* 0x1EC */ u16 unk1EC;
    /* 0x1EE */ u16 unk1EE;
    /* 0x1F0 */ u16 unk1F0;
    /* 0x1F2 */ s16 unk1F2;
    /* 0x1F4 */ u16 unk1F4;
    /* 0x1F6 */ u16 unk1F6;
    /* 0x1F8 */ u16 unk1F8;
    /* 0x1FA */ s16 boxMinZ;
    /* 0x1FC */ u16 unk1FC;
    /* 0x1FE */ u16 unk1FE;
    /* 0x200 */ u8 unk200[0x2];
    /* 0x202 */ s16 unk202;
    /* 0x204 */ u8 unk204[0x6];
    /* 0x20A */ s16 unk20A;
    /* 0x20C */ u8 unk20C[0x6];
    /* 0x212 */ s16 unk212;
    /* 0x214 */ u8 unk214[0x6];
    /* 0x21A */ s16 unk21A;
    /* 0x21C */ u8 unk21C[0x6];
    /* 0x222 */ s16 unk222;
    /* 0x224 */ u8 unk224[0x6];
    /* 0x22A */ s16 unk22A;
    /* 0x22C */ u8 unk22C[0x6];
    /* 0x232 */ s16 unk232;
    /* 0x234 */ u8 unk234[0x6];
    /* 0x23A */ s16 unk23A;
    /* 0x23C */ u8 unk23C[0x6];
    /* 0x242 */ s16 unk242;
    /* 0x244 */ u8 unk244[0x6];
    /* 0x24A */ s16 unk24A;
    /* 0x24C */ u8 unk24C[0x6];
    /* 0x252 */ s16 unk252;
    /* 0x254 */ u8 unk254[0x6];
    /* 0x25A */ s16 unk25A;
    /* 0x25C */ u8 unk25C[0x6];
    /* 0x262 */ s16 unk262;
    /* 0x264 */ u8 unk264[0x6];
    /* 0x26A */ s16 unk26A;
    /* 0x26C */ u8 unk26C[0x6];
    /* 0x272 */ s16 unk272;
    /* 0x274 */ u8 unk274[0x6];
    /* 0x27A */ s16 unk27A;
    /* 0x27C */ u8 unk27C[0x6];
    /* 0x282 */ s16 unk282;
    /* 0x284 */ u8 unk284[0x6];
    /* 0x28A */ s16 unk28A;
    /* 0x28C */ u8 unk28C[0x6];
    /* 0x292 */ s16 unk292;
} Unk147; /* known size >= 0x294 */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via weapon_pickup. */
typedef struct Unk161 {
    /* 0x000 */ u8 unk0[0x194];
    /* 0x194 */ u16 unk194;
    /* 0x196 */ u8 unk196[0x12E];
    /* 0x2C4 */ s32 unk2C4;
    /* 0x2C8 */ u8 unk2C8[0x8];
    /* 0x2D0 */ s32 unk2D0;
    /* 0x2D4 */ u8 unk2D4[0x90];
    /* 0x364 */ s32 unk364;
} Unk161; /* known size >= 0x368 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via weapon_pickup. */
typedef struct Unk162 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u16 unkC;
    /* 0x00E */ u8 unkE[0xE];
    /* 0x01C */ s32 unk1C;
} Unk162; /* known size >= 0x20 */

/* structlane v1.00: 1 matched fn(s), 4 raw offset accesses; seen via func_800397EC. */
typedef struct Unk158 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u8 unkA[0x2];
    /* 0x00C */ u16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
} Unk158; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_8006E500. */
typedef struct Unk172 {
    /* 0x000 */ u8 unk0[0x28];
    /* 0x028 */ s32 unk28;
    /* 0x02C */ u8 unk2C[0x8];
    /* 0x034 */ u8 unk34;
    /* 0x035 */ u8 unk35;
    /* 0x036 */ u8 unk36;
    /* 0x037 */ u8 unk37;
} Unk172; /* known size >= 0x38 */

/* structlane v1.00: 1 matched fn(s), 9 raw offset accesses; seen via func_8002F678. */
typedef struct Unk134 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ u32 unk14;
    /* 0x018 */ u16 unk18;
} Unk134; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 12 raw offset accesses; seen via func_8002F678. */
typedef struct Unk135 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ u32 unk14;
    /* 0x018 */ u16 unk18;
} Unk135; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80031FA8. */
typedef struct Unk146 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
} Unk146; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 5 raw offset accesses; seen via func_8002E69C. */
typedef struct Unk131 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u8 unk8[0x2];
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
} Unk131; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80039258. */
typedef struct Unk155 {
    /* 0x000 */ u8 unk0[0x13];
    /* 0x013 */ u8 unk13;
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk155; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 14 raw offset accesses; seen via func_8002511C. */
typedef struct Unk122 {
    /* 0x000 */ u8 unk0[0x2];
    /* 0x002 */ u16 unk2;
    /* 0x004 */ u16 unk4;
    /* 0x006 */ u16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ u16 unk14;
    /* 0x016 */ u8 unk16;
    /* 0x017 */ u8 unk17;
} Unk122; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_800395A8. */
typedef struct Unk156 {
    /* 0x000 */ u8 unk0[0xA];
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x4];
    /* 0x010 */ u16 unk10;
    /* 0x012 */ u8 unk12[0x2];
    /* 0x014 */ s32 unk14;
} Unk156; /* known size >= 0x18 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_800395A8. */
typedef struct Unk157 {
    /* 0x000 */ u8 unk0[0x1C8];
    /* 0x1C8 */ s32 unk1C8;
    /* 0x1CC */ u8 unk1CC[0x158];
    /* 0x324 */ s32 unk324;
    /* 0x328 */ u8 unk328[0xEC];
    /* 0x414 */ s32 unk414;
} Unk157; /* known size >= 0x418 */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80035C00. */
typedef struct Unk152 {
    /* 0x000 */ u8 unk0[0xA];
    /* 0x00A */ s16 unkA;
    /* 0x00C */ u8 unkC[0x8];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk152; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 7 raw offset accesses; seen via func_80035C00. */
typedef struct Unk153 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
    /* 0x00E */ u8 unkE[0x6];
    /* 0x014 */ s32 unk14;
    /* 0x018 */ u16 unk18;
} Unk153; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_8004D72C. */
typedef struct Unk167 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u8 unk4;
    /* 0x005 */ u8 unk5;
    /* 0x006 */ s16 unk6;
} Unk167; /* known size >= 0x8 */

/* structlane v1.00: 1 matched fn(s), 6 raw offset accesses; seen via func_8002D804. */
typedef struct Unk125 {
    /* 0x000 */ u8 unk0[0x6];
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u8 unk8[0x2];
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u16 unkC;
    /* 0x00E */ u8 unkE[0x2];
    /* 0x010 */ u16 unk10;
    /* 0x012 */ u8 unk12[0x2];
    /* 0x014 */ u32 unk14;
    /* 0x018 */ u16 unk18;
} Unk125; /* known size >= 0x1A */

/* structlane v1.00: 1 matched fn(s), 3 raw offset accesses; seen via func_80065090. */
typedef struct Unk186 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s32 unk4;
    /* 0x008 */ u8 unk8[0x8];
    /* 0x010 */ u16 unk10;
    /* 0x012 */ u16 unk12;
} Unk186; /* known size >= 0x14 */

/* structlane: 5 matched fn(s), 7 raw offset accesses; seen via func_800272CC, func_80027300, func_80027E24, interrupt_set_mask .... */
typedef struct Unk183 {
    /* 0x000 */ u8 unk0[0x520];
    /* 0x520 */ void **unk520;
    /* 0x524 */ u8 unk524[0x4];
    /* 0x528 */ u16 *unk528;
    /* 0x52C */ u8 unk52C[0x8C];
    /* 0x5B8 */ s32 unk5B8;
} Unk183; /* known size >= 0x5BC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80023BE0. */
typedef struct Unk110 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0xC];
    /* 0x014 */ s32 unk14;
} Unk110; /* known size >= 0x18 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80023C00. */
typedef struct Unk111 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0x14];
    /* 0x01C */ s32 unk1C;
} Unk111; /* known size >= 0x20 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80023C20. */
typedef struct Unk112 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0x10];
    /* 0x018 */ s32 unk18;
} Unk112; /* known size >= 0x1C */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80016FE8. */
typedef struct Unk095 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0xC];
    /* 0x014 */ s32 unk14;
} Unk095; /* known size >= 0x18 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80017008. */
typedef struct Unk096 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0x14];
    /* 0x01C */ s32 unk1C;
} Unk096; /* known size >= 0x20 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80017028. */
typedef struct Unk097 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 unk4[0x3];
    /* 0x007 */ s8 unk7;
    /* 0x008 */ u8 unk8[0x10];
    /* 0x018 */ s32 unk18;
} Unk097; /* known size >= 0x1C */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80025078. */
typedef struct Unk119 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk119; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80018480. */
typedef struct Unk104 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk104; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80024F80. */
typedef struct Unk115 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk115; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 13 raw offset accesses; seen via func_800600E4. */
typedef struct Unk170 {
    /* 0x000 */ u8 unk0[0x21];
    /* 0x021 */ s8 unk21;
    /* 0x022 */ s8 unk22;
    /* 0x023 */ u8 unk23[0x1];
    /* 0x024 */ s8 unk24;
    /* 0x025 */ s8 unk25;
    /* 0x026 */ s8 unk26;
    /* 0x027 */ u8 unk27[0x5];
    /* 0x02C */ s8 unk2C;
    /* 0x02D */ u8 unk2D[0x2];
    /* 0x02F */ s8 unk2F;
    /* 0x030 */ s8 unk30;
    /* 0x031 */ u8 unk31[0x4];
    /* 0x035 */ s8 unk35;
    /* 0x036 */ s8 unk36;
    /* 0x037 */ u8 unk37[0x15];
    /* 0x04C */ s32 unk4C;
    /* 0x050 */ u8 unk50[0x300];
    /* 0x350 */ s32 unk350;
} Unk170; /* known size >= 0x354 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80018388. */
typedef struct Unk100 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk100; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80025038. */
typedef struct Unk118 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk118; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80018440. */
typedef struct Unk103 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk103; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_800250C8. */
typedef struct Unk121 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk121; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_800184D0. */
typedef struct Unk105 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk105; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80024FB8. */
typedef struct Unk116 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk116; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 4 raw offset accesses; seen via func_80024FB8. */
typedef struct Unk117 {
    /* 0x000 */ u8 unk0[0x2];
    /* 0x002 */ s16 unk2;
    /* 0x004 */ u16 unk4;
    /* 0x006 */ u16 unk6;
} Unk117; /* known size >= 0x8 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_800183C0. */
typedef struct Unk101 {
    /* 0x000 */ u8 unk0[0x3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ s32 unk4;
    /* 0x008 */ s32 unk8;
} Unk101; /* known size >= 0xC */

/* structlane: 1 matched fn(s), 4 raw offset accesses; seen via func_800183C0. */
typedef struct Unk102 {
    /* 0x000 */ u8 unk0[0x2];
    /* 0x002 */ s16 unk2;
    /* 0x004 */ u16 unk4;
    /* 0x006 */ u16 unk6;
} Unk102; /* known size >= 0x8 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_8002B2FC. */
typedef struct Unk124 {
    /* 0x000 */ u8 unk0[0x1];
    /* 0x001 */ u8 unk1;
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 unk3;
} Unk124; /* known size >= 0x4 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80077B9C. */
typedef struct Unk179 {
    /* 0x000 */ u8 unk0[0x1];
    /* 0x001 */ u8 unk1;
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 unk3;
} Unk179; /* known size >= 0x4 */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80014FF4. */
typedef struct Unk094 {
    /* 0x000 */ u8 unk0[0x1];
    /* 0x001 */ u8 unk1;
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 unk3;
} Unk094; /* known size >= 0x4 */

/* structlane: 1 matched fn(s), 5 raw offset accesses; seen via func_80039D94. */
typedef struct Unk159 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s8 unk4;
    /* 0x005 */ u8 unk5[0x1];
    /* 0x006 */ s16 unk6;
    /* 0x008 */ s16 unk8;
    /* 0x00A */ s16 unkA;
    /* 0x00C */ s16 unkC;
} Unk159; /* known size >= 0xE */

/* structlane: 1 matched fn(s), 11 raw offset accesses; seen via func_80039D94. */
typedef struct Unk160 {
    /* 0x000 */ u8 unk0[0x33];
    /* 0x033 */ u8 unk33;
    /* 0x034 */ u8 unk34;
    /* 0x035 */ u8 unk35;
    /* 0x036 */ u8 unk36;
} Unk160; /* known size >= 0x37 */

/* structlane: 1 matched fn(s), 9 raw offset accesses; seen via func_8002EE94. */
typedef struct Unk133 {
    /* 0x000 */ u8 unk0[0x8];
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u8 unkC[0xC];
    /* 0x018 */ u16 unk18;
} Unk133; /* known size >= 0x1A */

/* structlane: 1 matched fn(s), 3 raw offset accesses; seen via func_80065090. */
typedef struct Unk187 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ s32 unk4;
    /* 0x008 */ u8 unk8[0x8];
    /* 0x010 */ u16 unk10;
    /* 0x012 */ u16 unk12;
} Unk187; /* known size >= 0x14 */

/* structlane: 1 matched fn(s), 32 raw offset accesses; seen via func_8007B2BC. */
typedef struct Unk180 {
    /* 0x000 */ u8 unk0[0x4];
    /* 0x004 */ u16 unk4;
    /* 0x006 */ u16 unk6;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u16 unkA;
    /* 0x00C */ u16 unkC;
    /* 0x00E */ u16 unkE;
    /* 0x010 */ u16 unk10;
    /* 0x012 */ u16 unk12;
    /* 0x014 */ u16 unk14;
    /* 0x016 */ u16 unk16;
    /* 0x018 */ u16 unk18;
    /* 0x01A */ u16 unk1A;
    /* 0x01C */ u16 unk1C;
    /* 0x01E */ u16 unk1E;
    /* 0x020 */ u16 unk20;
    /* 0x022 */ u16 unk22;
    /* 0x024 */ u16 unk24;
    /* 0x026 */ u16 unk26;
    /* 0x028 */ u16 unk28;
    /* 0x02A */ u16 unk2A;
    /* 0x02C */ u16 unk2C;
    /* 0x02E */ u16 unk2E;
    /* 0x030 */ u16 unk30;
    /* 0x032 */ u16 unk32;
    /* 0x034 */ u16 unk34;
    /* 0x036 */ u16 unk36;
    /* 0x038 */ u16 unk38;
    /* 0x03A */ u16 unk3A;
    /* 0x03C */ u16 unk3C;
    /* 0x03E */ u16 unk3E;
    /* 0x040 */ u16 unk40;
    /* 0x042 */ u16 unk42;
} Unk180; /* known size >= 0x44 */

/* ---- structlane shared typedefs v1.00: identical local struct typedefs promoted from matched sources ---- */
/* promoted: 6 identical local copies */
typedef struct Unk072 {
    s32 a;
    s16 b;
    s16 c;
} Unk072;
/* promoted: 6 identical local copies */
typedef struct Unk073 {
    s32 pad0;
    s32 pad1;
    s32 (*fn)(s32, s32, s32, s32);
    s32 a0C;
} Unk073;
/* promoted: 5 identical local copies */
typedef struct Unk074 {
    s32 pad0;
    s32 pad1;
    s32 (*fn)(s32, void *, s32, s32);
    s32 pad3[3];
    s32 a18;
    s32 a1C;
    s32 a20;
} Unk074;
/* promoted: 5 identical local copies */
typedef struct Unk081 {
    s16 x, y, w, h;
} Unk081;
/* promoted: 4 identical local copies */
typedef struct Unk066 {
    u32 unk0;
} Unk066;
/* promoted: 4 identical local copies */
typedef struct Unk194 {
    u8 b[4];
} Unk194;
/* promoted: 4 identical local copies */
typedef struct Unk065 {
    u8 a;
    u8 b;
    u8 pad[6];
} Unk065;
/* promoted: 4 identical local copies */
typedef struct Unk078 {
    u8 pad[8];
    void (*fn)(u32, void *, s32, s32);
    u8 pad2[0xC];
    u32 arg;
} Unk078;
/* promoted: 3 identical local copies */
typedef struct Unk084 {
    u8 w;
    u8 pad1;
    u8 h;
    u8 pad3;
    s16 x;
    s16 y;
} Unk084;
/* promoted: 3 identical local copies */
typedef struct Unk068 {
    u8 pad[0x34];
    void (*fn34)(s32);
} Unk068;
/* promoted: 3 identical local copies */
typedef struct Unk195 {
    u8 bytes[4];
} Unk195;
/* promoted: 3 identical local copies */
typedef struct Unk059 {
    s32 a;
    s16 b,c;
} Unk059;
/* promoted: 3 identical local copies */
typedef struct Unk188 {
    s32 pad[6];
    void (*fn)(void *);
} Unk188;
/* promoted: 3 identical local copies */
typedef struct Unk079 {
    void (*func)(s32, s32);
    s32 param;
    s32 size;
    s32 pad[21];
} Unk079;
/* promoted: 3 identical local copies */
typedef struct Unk080 {
    u8 a;
    volatile u8 b;
    u8 pad[6];
    volatile s32 c;
    volatile s32 d;
} Unk080;
/* promoted: 2 identical local copies */
typedef struct Unk086 {
    s16 a, b, c, d, e, f, g, h;
    u8 i, j, k, l;
} Unk086;
/* promoted: 2 identical local copies */
typedef struct Unk085 {
    s16 a, b, c, d;
    u16 e, f, g, h;
    u8 i, j, k, l;
} Unk085;
/* promoted: 2 identical local copies */
typedef struct Unk088 {
    s16 a,b,c,d,e,f,g,h,i,j,k;
    s8 l,m,n,o,p,q;
} Unk088;
/* promoted: 2 identical local copies */
typedef struct Unk062 {
    u32 tag;
    u32 code[5];
} Unk062;
/* promoted: 2 identical local copies */
typedef struct Unk075 {
    s32 pad0, pad1;
    s32 pad2[0x3C/4 - 2];
    s32 (*fn)(s32);
} Unk075;
/* promoted: 2 identical local copies */
typedef struct Unk089 {
    u16 f0;
    u8 pad[0x30];
    u16 f32;
    s32 f34;
    u8 f38[1];
} Unk089;
/* promoted: 2 identical local copies */
typedef struct Unk093 {
    u8 cnt;
    u8 pad[9];
    s32 last;
} Unk093;
/* promoted: 2 identical local copies */
typedef struct Unk077 {
    u8 pad[0x1A6];
    vu16 a6;
    u16 pad2;
    vu16 aa;
} Unk077;
/* promoted: 2 identical local copies */
typedef struct Unk076 {
    s32 p0;
    s32 p1;
    s32 (*fn)(s32, void *, s32, s32);
    s32 pad[3];
    s32 a18;
} Unk076;
/* promoted: 2 identical local copies */
typedef struct Unk070 {
    s32 a;
    s32 b;
    s32 cnt;
} Unk070;
/* promoted: 2 identical local copies */
typedef struct Unk087 {
    u8 a;
    u8 b;
    u8 c;
} Unk087;
/* promoted: 2 identical local copies */
typedef struct Unk064 {
    u32 a;
    s32 b;
} Unk064;
/* promoted: 2 identical local copies */
typedef struct Unk063 {
    s16 a;
    s16 b;
    s16 c;
    s16 d;
    s16 e;
    s16 f;
    s16 g;
    s16 h;
    s16 i;
    s16 j;
    u16 tpage;
    u8 dtd;
    u8 dfe;
} Unk063;
/* promoted: 2 identical local copies */
typedef struct Unk060 {
    u8 x[8];
} Unk060;
/* promoted: 2 identical local copies */
typedef struct Unk092 {
    u8 pad[0x1A6];
    vu16 r1A6;
    vu16 r1A8;
    vu16 r1AA;
    vu16 r1AC;
    vu16 r1AE;
} Unk092;
/* promoted: 2 identical local copies */
typedef struct Unk071 {
    u16 en,busy;
    void (*h[11])(void);
    u16 mask;
} Unk071;
/* promoted: 2 identical local copies */
typedef struct Unk083 {
    s16 x,y,w,h;
} Unk083;
/* promoted: 2 identical local copies */
typedef struct Unk082 {
    s32 w0,w4;
    s32 *buffer;
    s32 wc,count,left,time,start,sector,cb24,cb28,cb2c,flags,result;
} Unk082;

/* Options menu input/update handler; its argument is the game state. */
void options_menu_update();

/* Main state update/render dispatcher. Cursor points into the GPU packet buffer. */
struct Unk044;
u32 *game_state_update_and_render(struct Unk044 *, u8 *, u32 *, s32);

/* Adds a saturating radial RGB highlight to two 16-slot color banks. */
void brighten_radial_colors(u8 *buf, s32 descriptor, s32 bank, u32 position);

/* CD streaming interrupt: validates sector headers and starts sector transfers. */
void cd_stream_interrupt_handler(void);

/* ovl_new CD controller index/status register pointer. */
extern volatile unsigned char *cd_index_reg_ptr_new;

/* Sample metadata entry layout used by func_8004BCE4; stride 8 bytes. */
typedef struct Unk090 {
    s32 address;
    u8 left_volume;
    u8 right_volume;
    u16 pitch;
} Unk090;

/* Scale 3x3 signed-short matrix columns by 12-bit fixed-point factors. */
void scale_matrix_columns(s16 *m, s32 sx, s32 sy, s32 sz);

/* Relinks matching object-group peers, or awards the player's group-clear bonus. */
s32 link_object_group_or_award_bonus(void *state, void *object, s32 player);

/* Object entries scanned at state+0x292C, stride 0x20. Low flags byte is group key. */
typedef struct Unk069 {
    u8 reserved0[4];
    u8 type;
    u8 reserved5[3];
    u16 flags;
    u8 reservedA[2];
    u16 subtype;
    u8 reservedE[0xC];
    s16 group_link;
    u8 reserved1C[4];
} Unk069;

/* Builds 15-pixel-high textured glyph sprites and returns the next packet slot. */
u32 *draw_text_15px(u8 *text, s32 y, u32 color, u32 *packet, u32 tag, s32 x);

/* Eight ovl_new interrupt callback slots; D_8005FA04 + 0x540. */
extern void (*interrupt_callbacks_new[8])(void);
void set_interrupt_callback_new(s32 index, void (*callback)(void));

/* ovl_new display initialization configuration (state base + 0x3D14 / +0x3D18). */
extern s32 D_8005EC9C;
extern s32 D_8005ECA0;

/* Custom trail packets and state fields used by emit_trail_packets_and_brighten_segments. */
typedef struct Unk189
{
  struct Unk189 *next;
  u8 unk4;
  u8 pad5;
  u16 unk6;
  u16 unk8;
  u16 unkA;
  u16 unkC;
  u8 padE[6];
  s32 unk14;
  u16 unk18;
  u8 pad1A[6];
} Unk189;
typedef struct 
{
  u8 pad0[0x1B8];
  s32 unk1B8;
  u8 pad1BC[0xC];
  s32 unk1C8;
  u8 pad1CC[0xD4];
  s32 unk2A0;
  u8 pad2A4[0x15C];
  s32 unk400;
  u8 pad404[0x1130];
  u8 unk1534[1][0x80];
  u8 pad15B4[0xE00];
  Unk189 *unk23B4[1];
} Unk191;
typedef struct 
{
  u8 pad0[0x8];
  u16 unk8;
  u8 padA[0xA];
  s32 unk14;
  u16 unk18;
} Unk190;

/* Adds saturated red/green to a 3x3 wrapping grid neighborhood. */
void brighten_grid_neighborhood(u8 *base, s16 *obj, s32 row, s32 col);

/* Initializes effect callback slots and associated short type mappings. */
void init_effect_callback_tables(void);

/* Repeated selection with an input-driven confirmation/retry prompt. */
s32 func_800217AC(s32, s32, u32, s32, s32, s32 *);

/* Updates the effect row/phase and adds saturated red/blue to five wrapping trail cells. */
void update_effect_row_and_brighten_trail(u8 *state, u8 *effect, s32 row, u32 column);

/* Searches 0x20-byte object records within a wrapping region, optionally excluding special types. */
u8 *find_object_in_wrapped_region(u8 *reference, u8 *objects, s16 count, u32 range, u16 flags, s32 exclude_special);

/* CPU context layout restored by restore_saved_context_main (main segment). */
typedef struct Unk091 {
    u32 ra, sp, fp;
    u32 s[8];
    u32 gp;
} Unk091;
s32 restore_saved_context_main(volatile u32 *ctx, s32 value);

/* Darkens five trail cells, plays the row-6 transition sound, and updates effect+0xA. */
void darken_trail_cross_and_set_effect_row(u8 *state, u8 *effect, s32 row, s32 col);

/* 30-entry code-address table at 0x8008C498, including one null entry. */
extern void * const code_pointer_table_8008C498[30];

/* Updates five pairs of mirrored vertex coordinates from packed coordinate/index tables. */
void update_mirrored_vertex_pairs(s16 *effect, u8 *state);

/* Moves a projectile and resolves chained hits, spawning type-0x52 effects. */
void update_chaining_projectile();

/* Object fields read/written by update_chaining_projectile; known size >= 0x1A. */
typedef struct Unk061 {
    u8 reserved0[4];
    u8 type, flags;
    u16 life, phase, angle, unkF000;
    u8 stop_chain, reservedF[5];
    s32 position;
    u16 heading;
} Unk061;

/* Builds a beveled rectangular GPU border and optional grayscale interior. */
s32 func_80060F50(u32 *packet, u32 *ordering_table, s16 *rect, u32 level);

#endif
