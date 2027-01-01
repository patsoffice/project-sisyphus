/* The drive-record script language: instructions and shapes.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT IS COMMITTED HERE AND WHAT IS NOT. This header is the language
 * $12896 interprets, written from reading sis_script: nineteen
 * instructions and the thirteen control-flow shapes the scripts are
 * built from. The scripts' own contents - where each object stands,
 * how long it waits, which frame list it animates - are level data,
 * generated into atari-assets/ by tools/scriptgen.py and not tracked.
 * README.md's reimplementation policy draws that line; see
 * docs/script-format.md for why the measurements put it here.
 *
 * A SHAPE IS A CONTROL-FLOW SKELETON, not a behavior claim. Naming one
 * for what it looks like it does is how a porter's guess ends up
 * structural, so these are named for the opcodes they contain. The one
 * liberty taken is `CYCLE`, which is justified by the
 * interpreter rather than by appearance: opcode 4 stores a count and
 * opcode 5 reads it, and `if (loop_a == 0) script_pc = loop_a_top`
 * makes a count of zero loop forever. Every script using a CYCLE shape
 * carries a zero there, so the tail does not fall through.
 *
 * EVERY MACRO EXPANDS TO A COMMA-SEPARATED WORD LIST, so that one
 * instruction is one line of an initializer and the emitted bytes are
 * the ROM's bytes. That is checked, not assumed: `make check-scriptdata`
 * compiles the generated stream for m68k and compares all 2740 bytes
 * against the staged image. A macro that drops or widens an operand
 * fails there.
 */
#ifndef SIS_SCRIPTDATA_H
#define SIS_SCRIPTDATA_H

#include <stddef.h>
#include <stdint.h>

/* SIS_BE_STRUCT and SIS_CT_ASSERT. struct sis_frame, which the FRAMES
 * operands point at, is declared at the foot of this file now rather
 * than in records.h. */
#include "romabi.h"

/* ---- the instruction set ----------------------------------------
 *
 * Operand widths come from sis_script's own fetches: `scr_word` takes
 * a whole word, `scr_lowbyte` takes the low byte of one and ignores
 * the high byte, and `scr_u32` takes a long across two words. A
 * lowbyte operand is still a word in the stream, which is why the
 * macros below write one.
 */

/* Opcode $00, five words, or nine when flag1e is 1. x, y and z are
 * signed: the port shifts them left by 19, 19 and 16 into pos_x,
 * pos_y and ground. flag and flavor are low bytes. flag1e reaches 2
 * in the shipped data and only 1 takes the long form, so the two
 * macros are separate rather than variadic. */
#define SCR_SPAWN(x, y, z, flag, flavor)                              \
    0x0000, (uint16_t)(int16_t)(x), (uint16_t)(int16_t)(y),           \
        (uint16_t)(int16_t)(z), (uint16_t)(flag), (uint16_t)(flavor)

/* The flag1e == 1 form: two words opcode 0 plants at +$26 and +$28,
 * then a long into head and frame_cur. */
/* NO head ARGUMENT, AND THAT IS THE WHOLE POINT. The nine-word form
 * ends with a pointer to a frame list, which goes into the record's
 * +$3E - the member SCR_FRAMES writes - so it is a pointer member of
 * the stream and tools/scriptgen.py emits it after this macro's words.
 * It could not stay here: SCR_LONG splits its argument with a shift,
 * and the address of a C array is not a constant expression, so the
 * only thing this macro could ever hold was Atari's own address. It
 * held $20C14 for sis_animempty and $16658 for sis_drawreq_16658, both
 * of which we carry as C arrays, and our code read Atari's copies. */
#define SCR_SPAWN_PUB(x, y, z, flag, flavor, w26, w28)                \
    SCR_SPAWN(x, y, z, flag, flavor), (uint16_t)(w26),                \
        (uint16_t)(w28)

/* A long operand, high word first, as the 68010 stores it. */
#define SCR_LONG(a)                                                   \
    (uint16_t)(((uint32_t)(a) >> 16) & 0xFFFFu),                      \
        (uint16_t)((uint32_t)(a) & 0xFFFFu)

/* $01/$02: countdown word then a limit low byte; mode 1 reloads the
 * frame cursor from head_alt, mode 2 from head. */
#define SCR_ANIM_ALT(countdown, limit)                                \
    0x0001, (uint16_t)(countdown), (uint16_t)(limit)
#define SCR_ANIM(countdown, limit)                                    \
    0x0002, (uint16_t)(countdown), (uint16_t)(limit)

/* $03: a countdown word, and mode 0. */
#define SCR_WAIT(countdown) 0x0003, (uint16_t)(countdown)

/* $04/$05 and $06/$07: two independent counted loops. The opening
 * opcode stores the count and records the back edge; the closing one
 * decrements and branches. A count of zero loops forever. $04 counts
 * in loop_a, $06 in tick, which is also a pen index for flavor 6. */
#define SCR_LOOP_A(count) 0x0004, (uint16_t)(count)
#define SCR_NEXT_A() 0x0005
#define SCR_LOOP_B(count) 0x0006, (uint16_t)(count)
#define SCR_NEXT_B() 0x0007

/* $08: a guard word, then a long target taken when a player record is
 * within three units in both axes. The target is a script address. */
#define SCR_IF_NEAR(guard, target) 0x0008, (uint16_t)(guard), SCR_LONG(target)

/* $09/$0A/$0B: jump, call and return. $0A saves the word after its
 * operand; $0B restores it. Nothing in the shipped data calls, and the
 * two returns pair with opcode $11, which saves its own address. */
#define SCR_JUMP(target) 0x0009, SCR_LONG(target)
#define SCR_CALL(target) 0x000A, SCR_LONG(target)
#define SCR_RET() 0x000B

/* $0C/$0D: load a frame list. Both set frame_cur; $0C also sets head
 * and $0D head_alt, which is the list opcode 2 and opcode 1 reload
 * from. The operand points at an array of `struct sis_frame *` ended
 * by -1.
 *
 * THERE IS NO SCR_FRAMES MACRO, and that is the point of the change
 * that removed it: the operand is a POINTER MEMBER of the stream, not
 * two words inside a run, so the generator emits the opcode and lets
 * the member carry the target. A macro here could only write the
 * target with SCR_LONG, which is what kept every frame list an Atari
 * address. See "the stream" below. */

/* $0E: two signed words into vel_x and vel_y, each shifted left by 8.
 * $10 adds the velocity to the position once. */
#define SCR_VEL(vx, vy)                                               \
    0x000E, (uint16_t)(int16_t)(vx), (uint16_t)(int16_t)(vy)
#define SCR_MOVE() 0x0010

/* $0F: retire the record, through sis_recctl sub-op 1. */
#define SCR_KILL() 0x000F

/* $11: save this opcode's OWN address and drop to mode 4, so whatever
 * resumes the record re-executes it. The operand is a low byte into
 * region. */
#define SCR_SLEEP(attr) 0x0011, (uint16_t)(attr)

/* $12: a guard word, then a long target taken when no live player
 * record shares this record's region. */
#define SCR_IF_ALONE(guard, target)                                   \
    0x0012, (uint16_t)(guard), SCR_LONG(target)

/* ---- the shapes -------------------------------------------------
 *
 * Fourteen sequences cover all 81 scripts, and the six with more than
 * one user cover 73. The arguments are every operand of every
 * instruction, in order, so a shape is the skeleton and the generated
 * call supplies the content. The other eight sequences have one user
 * each and get no macro: a shape used once is not a shared skeleton,
 * and naming it would claim a pattern the data does not show.
 *
 * Two scripts are absent from this list on purpose. $1D70E and $1DE9E
 * each contain a jump whose target lies inside the stream, and the
 * stream is cut into struct members at exactly those longs so they can
 * relocate - so those two scripts' words land in more than one member
 * and cannot come from a single macro. The generated file emits them
 * instruction by instruction. docs/script-format.md has the diagram.
 */

/* THE COMMONEST SHAPE BY FAR, and it takes the LONG spawn: 38 scripts
 * are "publish an object here, then wait". A short SPAWN and a long one
 * are different instructions with different operand counts, so they
 * cannot share a shape - conflating them is how the first draft of this
 * header passed nine arguments to a six-argument macro. */
/* EVERY SHAPE IS GONE NOW, and all six went the same way. Each held a
 * pointer to a frame list - five through SCR_FRAMES, the last through
 * opcode 0's head - and a pointer is a member of the stream, not two
 * words of a uint16_t run. A script holding one straddles a cut, so no
 * single macro invocation can write it: 79 of the 81 do.
 * tools/scriptgen.py emits those instruction by instruction and its
 * SHAPES is empty. Leaving the macros behind would have left six
 * descriptions of the data that nothing emits. */

/* ---- the stream -------------------------------------------------
 *
 * One object, cut into word runs at every long that is a pointer: the
 * three that point back into the stream, and the ninety frame list
 * operands of opcodes $0C and $0D. `packed` keeps all of them at their
 * exact offsets, since many sit 2 mod 4 and any padding would move
 * every byte after them.
 *
 * WHY A FRAMES OPERAND IS A POINTER MEMBER. While it sat in a word run
 * it could only be written with SCR_LONG, which splits its argument
 * with a shift, so the operand had to be a constant expression - and
 * the address of a C object is not one. No frame list could become a C
 * array while that held: the stream would link and run and read
 * Atari's frames forever. A pointer member takes `&sis_frames_x` the
 * day the array exists, and until then holds Atari's address, which
 * compiles to the same four bytes the run used to.
 *
 * AN INDEX WAS TRIED FIRST AND WAS WRONG. Resolving the operand
 * through a table made the interpreter indirect, and diff_12896
 * rejects that on the board's own evidence: $0C and $0D take the long
 * AT FACE VALUE. A pointer member keeps that true.
 *
 * NO SIS_BE_STRUCT, AND THAT IS NOT AN OVERSIGHT. Every record in
 * records.h carries it because those structs are OVERLAYS: they are
 * laid over bytes a ROM image already holds, so the storage order has
 * to be the ROM's whichever machine reads them. This object is not an
 * overlay. It is our own data, emitted by our own compiler, and the
 * only build whose bytes have to match Atari's is the m68k one, where
 * big-endian IS the native order and the attribute would do nothing.
 *
 * Putting it on anyway does not merely waste a line, it breaks the
 * host build outright: GCC rejects `&sis_scripts.s1[0]` with "cannot
 * take address of scalar with reverse storage order", because a
 * pointer into a byte-swapped struct has no coherent meaning. The
 * internal jumps ARE such pointers, so the attribute and the whole
 * point of decomposing the data cannot both be had.
 *
 * What keeps the board honest is `make check-scriptdata`, which
 * compares every emitted byte against the image.
 *
 * The pointers are `const uint16_t *` because that is what they point
 * at - an opcode word. On m68k each is four big-endian bytes, which is
 * what the ROM holds. A script target the linker relocates to wherever
 * the stream lands; a frame list operand is an absolute address, so its
 * four bytes are known at generation time and stay under the ordinary
 * byte comparison. On host a pointer is eight bytes and the struct is a
 * different shape, which is the point: a host test dereferences the
 * member instead of reading an offset out of a byte image.
 *
 * THE LAYOUT IS GENERATED, in atari-assets/romdata_script.h, and this
 * is only its forward declaration. Three pointer members could be
 * spelled out here with their offsets asserted by hand; ninety-three
 * cannot, and a hand-written copy of 187 members would be a second
 * description of the same cut list, free to drift from the one that
 * places the data. tools/scriptgen.py emits the layout and its offset
 * asserts from that list, so a drift fails to compile.
 *
 * Nothing outside src/scriptdata.c needs the members, which is what
 * makes an incomplete type enough here.
 */
#define SIS_SCRIPT_P sizeof(const uint16_t *)

/* The frames members point at an array of these; mobrec.h defines it,
 * and the layout needs no more than the name. */
struct sis_frame;

/* BEGIN GENERATED LAYOUT - tools/scriptgen.py --layout */
struct __attribute__((packed)) sis_script_stream {
    uint16_t s0[7];
    const struct sis_frame *const *f0;
    uint16_t s1[5];
    const struct sis_frame *const *f1;
    uint16_t s2[4];
    const struct sis_frame *const *f2;
    uint16_t s3[10];
    const struct sis_frame *const *f3;
    uint16_t s4[5];
    const struct sis_frame *const *f4;
    uint16_t s5[4];
    const struct sis_frame *const *f5;
    uint16_t s6[10];
    const struct sis_frame *const *f6;
    uint16_t s7[5];
    const struct sis_frame *const *f7;
    uint16_t s8[4];
    const struct sis_frame *const *f8;
    uint16_t s9[10];
    const struct sis_frame *const *f9;
    uint16_t s10[5];
    const struct sis_frame *const *f10;
    uint16_t s11[4];
    const struct sis_frame *const *f11;
    uint16_t s12[10];
    const struct sis_frame *const *f12;
    uint16_t s13[5];
    const struct sis_frame *const *f13;
    uint16_t s14[4];
    const struct sis_frame *const *f14;
    uint16_t s15[10];
    const struct sis_frame *const *f15;
    uint16_t s16[5];
    const struct sis_frame *const *f16;
    uint16_t s17[4];
    const struct sis_frame *const *f17;
    uint16_t s18[10];
    const struct sis_frame *const *f18;
    uint16_t s19[5];
    const struct sis_frame *const *f19;
    uint16_t s20[4];
    const struct sis_frame *const *f20;
    uint16_t s21[10];
    const struct sis_frame *const *f21;
    uint16_t s22[5];
    const struct sis_frame *const *f22;
    uint16_t s23[4];
    const struct sis_frame *const *f23;
    uint16_t s24[10];
    const struct sis_frame *const *f24;
    uint16_t s25[7];
    const struct sis_frame *const *f25;
    uint16_t s26[4];
    const struct sis_frame *const *f26;
    uint16_t s27[10];
    const struct sis_frame *const *f27;
    uint16_t s28[7];
    const struct sis_frame *const *f28;
    uint16_t s29[4];
    const struct sis_frame *const *f29;
    uint16_t s30[10];
    const struct sis_frame *const *f30;
    uint16_t s31[7];
    const struct sis_frame *const *f31;
    uint16_t s32[4];
    const struct sis_frame *const *f32;
    uint16_t s33[10];
    const struct sis_frame *const *f33;
    uint16_t s34[5];
    const struct sis_frame *const *f34;
    uint16_t s35[4];
    const struct sis_frame *const *f35;
    uint16_t s36[10];
    const struct sis_frame *const *f36;
    uint16_t s37[5];
    const struct sis_frame *const *f37;
    uint16_t s38[4];
    const struct sis_frame *const *f38;
    uint16_t s39[10];
    const struct sis_frame *const *f39;
    uint16_t s40[7];
    const struct sis_frame *const *f40;
    uint16_t s41[4];
    const struct sis_frame *const *f41;
    uint16_t s42[10];
    const struct sis_frame *const *f42;
    uint16_t s43[7];
    const struct sis_frame *const *f43;
    uint16_t s44[4];
    const struct sis_frame *const *f44;
    uint16_t s45[10];
    const struct sis_frame *const *f45;
    uint16_t s46[7];
    const struct sis_frame *const *f46;
    uint16_t s47[4];
    const struct sis_frame *const *f47;
    uint16_t s48[4];
    const struct sis_frame *const *f48;
    uint16_t s49[5];
    const struct sis_frame *const *f49;
    uint16_t s50[4];
    const struct sis_frame *const *f50;
    uint16_t s51[2];
    const struct sis_frame *const *f51;
    uint16_t s52[6];
    const uint16_t *t0;
    uint16_t s53[1];
    const struct sis_frame *const *f52;
    uint16_t s54[5];
    const struct sis_frame *const *f53;
    uint16_t s55[5];
    const struct sis_frame *const *f54;
    uint16_t s56[4];
    const struct sis_frame *const *f55;
    uint16_t s57[2];
    const struct sis_frame *const *f56;
    uint16_t s58[6];
    const uint16_t *t1;
    uint16_t s59[1];
    const struct sis_frame *const *f57;
    uint16_t s60[11];
    const struct sis_frame *const *f58;
    uint16_t s61[9];
    const struct sis_frame *const *f59;
    uint16_t s62[9];
    const struct sis_frame *const *f60;
    uint16_t s63[9];
    const struct sis_frame *const *f61;
    uint16_t s64[9];
    const struct sis_frame *const *f62;
    uint16_t s65[9];
    const struct sis_frame *const *f63;
    uint16_t s66[12];
    const struct sis_frame *const *f64;
    uint16_t s67[5];
    const struct sis_frame *const *f65;
    uint16_t s68[8];
    const struct sis_frame *const *f66;
    uint16_t s69[11];
    const struct sis_frame *const *f67;
    uint16_t s70[12];
    const struct sis_frame *const *f68;
    uint16_t s71[10];
    const struct sis_frame *const *f69;
    uint16_t s72[12];
    const struct sis_frame *const *f70;
    uint16_t s73[10];
    const struct sis_frame *const *f71;
    uint16_t s74[12];
    const struct sis_frame *const *f72;
    uint16_t s75[10];
    const struct sis_frame *const *f73;
    uint16_t s76[12];
    const struct sis_frame *const *f74;
    uint16_t s77[10];
    const struct sis_frame *const *f75;
    uint16_t s78[12];
    const struct sis_frame *const *f76;
    uint16_t s79[10];
    const struct sis_frame *const *f77;
    uint16_t s80[12];
    const struct sis_frame *const *f78;
    uint16_t s81[12];
    const struct sis_frame *const *f79;
    uint16_t s82[12];
    const struct sis_frame *const *f80;
    uint16_t s83[12];
    const struct sis_frame *const *f81;
    uint16_t s84[11];
    const struct sis_frame *const *f82;
    uint16_t s85[10];
    const struct sis_frame *const *f83;
    uint16_t s86[10];
    const struct sis_frame *const *f84;
    uint16_t s87[10];
    const struct sis_frame *const *f85;
    uint16_t s88[10];
    const struct sis_frame *const *f86;
    uint16_t s89[10];
    const struct sis_frame *const *f87;
    uint16_t s90[10];
    const struct sis_frame *const *f88;
    uint16_t s91[10];
    const struct sis_frame *const *f89;
    uint16_t s92[10];
    const struct sis_frame *const *f90;
    uint16_t s93[10];
    const struct sis_frame *const *f91;
    uint16_t s94[11];
    const uint8_t *const *f92;
    uint16_t s95[4];
    const uint8_t *const *f93;
    uint16_t s96[6];
    const uint8_t *const *f94;
    uint16_t s97[11];
    const uint8_t *const *f95;
    uint16_t s98[1];
    const uint8_t *const *f96;
    uint16_t s99[10];
    const struct sis_frame *const *f97;
    uint16_t s100[5];
    const struct sis_frame *const *f98;
    uint16_t s101[13];
    const struct sis_frame *const *f99;
    uint16_t s102[10];
    const struct sis_frame *const *f100;
    uint16_t s103[10];
    const struct sis_frame *const *f101;
    uint16_t s104[10];
    const struct sis_frame *const *f102;
    uint16_t s105[10];
    const struct sis_frame *const *f103;
    uint16_t s106[10];
    const struct sis_frame *const *f104;
    uint16_t s107[10];
    const struct sis_frame *const *f105;
    uint16_t s108[10];
    const struct sis_frame *const *f106;
    uint16_t s109[10];
    const struct sis_frame *const *f107;
    uint16_t s110[10];
    const struct sis_frame *const *f108;
    uint16_t s111[10];
    const struct sis_frame *const *f109;
    uint16_t s112[10];
    const struct sis_frame *const *f110;
    uint16_t s113[10];
    const struct sis_frame *const *f111;
    uint16_t s114[10];
    const struct sis_frame *const *f112;
    uint16_t s115[10];
    const struct sis_frame *const *f113;
    uint16_t s116[10];
    const struct sis_frame *const *f114;
    uint16_t s117[10];
    const struct sis_frame *const *f115;
    uint16_t s118[10];
    const struct sis_frame *const *f116;
    uint16_t s119[10];
    const struct sis_frame *const *f117;
    uint16_t s120[10];
    const struct sis_frame *const *f118;
    uint16_t s121[10];
    const struct sis_frame *const *f119;
    uint16_t s122[10];
    const struct sis_frame *const *f120;
    uint16_t s123[10];
    const struct sis_frame *const *f121;
    uint16_t s124[10];
    const struct sis_frame *const *f122;
    uint16_t s125[10];
    const struct sis_frame *const *f123;
    uint16_t s126[10];
    const struct sis_frame *const *f124;
    uint16_t s127[10];
    const struct sis_frame *const *f125;
    uint16_t s128[10];
    const struct sis_frame *const *f126;
    uint16_t s129[10];
    const struct sis_frame *const *f127;
    uint16_t s130[10];
    const struct sis_frame *const *f128;
    uint16_t s131[10];
    const struct sis_frame *const *f129;
    uint16_t s132[3];
    const uint8_t *const *f130;
    uint16_t s133[6];
    const uint8_t *const *f131;
    uint16_t s134[14];
    const uint8_t *const *f132;
    uint16_t s135[4];
    const uint16_t *t2;
    uint16_t s136[1];
};

SIS_CT_ASSERT(offsetof(struct sis_script_stream, s0) == 0);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f0) == 14);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s1) == 14 + 1 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f1) == 24 + 1 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s2) == 24 + 2 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f2) == 32 + 2 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s3) == 32 + 3 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f3) == 52 + 3 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s4) == 52 + 4 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f4) == 62 + 4 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s5) == 62 + 5 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f5) == 70 + 5 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s6) == 70 + 6 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f6) == 90 + 6 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s7) == 90 + 7 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f7) == 100 + 7 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s8) == 100 + 8 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f8) == 108 + 8 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s9) == 108 + 9 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f9) == 128 + 9 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s10) == 128 + 10 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f10) == 138 + 10 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s11) == 138 + 11 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f11) == 146 + 11 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s12) == 146 + 12 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f12) == 166 + 12 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s13) == 166 + 13 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f13) == 176 + 13 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s14) == 176 + 14 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f14) == 184 + 14 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s15) == 184 + 15 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f15) == 204 + 15 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s16) == 204 + 16 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f16) == 214 + 16 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s17) == 214 + 17 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f17) == 222 + 17 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s18) == 222 + 18 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f18) == 242 + 18 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s19) == 242 + 19 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f19) == 252 + 19 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s20) == 252 + 20 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f20) == 260 + 20 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s21) == 260 + 21 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f21) == 280 + 21 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s22) == 280 + 22 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f22) == 290 + 22 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s23) == 290 + 23 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f23) == 298 + 23 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s24) == 298 + 24 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f24) == 318 + 24 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s25) == 318 + 25 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f25) == 332 + 25 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s26) == 332 + 26 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f26) == 340 + 26 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s27) == 340 + 27 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f27) == 360 + 27 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s28) == 360 + 28 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f28) == 374 + 28 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s29) == 374 + 29 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f29) == 382 + 29 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s30) == 382 + 30 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f30) == 402 + 30 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s31) == 402 + 31 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f31) == 416 + 31 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s32) == 416 + 32 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f32) == 424 + 32 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s33) == 424 + 33 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f33) == 444 + 33 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s34) == 444 + 34 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f34) == 454 + 34 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s35) == 454 + 35 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f35) == 462 + 35 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s36) == 462 + 36 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f36) == 482 + 36 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s37) == 482 + 37 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f37) == 492 + 37 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s38) == 492 + 38 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f38) == 500 + 38 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s39) == 500 + 39 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f39) == 520 + 39 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s40) == 520 + 40 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f40) == 534 + 40 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s41) == 534 + 41 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f41) == 542 + 41 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s42) == 542 + 42 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f42) == 562 + 42 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s43) == 562 + 43 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f43) == 576 + 43 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s44) == 576 + 44 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f44) == 584 + 44 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s45) == 584 + 45 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f45) == 604 + 45 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s46) == 604 + 46 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f46) == 618 + 46 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s47) == 618 + 47 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f47) == 626 + 47 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s48) == 626 + 48 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f48) == 634 + 48 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s49) == 634 + 49 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f49) == 644 + 49 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s50) == 644 + 50 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f50) == 652 + 50 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s51) == 652 + 51 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f51) == 656 + 51 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s52) == 656 + 52 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, t0) == 668 + 52 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s53) == 668 + 53 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f52) == 670 + 53 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s54) == 670 + 54 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f53) == 680 + 54 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s55) == 680 + 55 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f54) == 690 + 55 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s56) == 690 + 56 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f55) == 698 + 56 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s57) == 698 + 57 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f56) == 702 + 57 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s58) == 702 + 58 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, t1) == 714 + 58 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s59) == 714 + 59 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f57) == 716 + 59 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s60) == 716 + 60 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f58) == 738 + 60 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s61) == 738 + 61 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f59) == 756 + 61 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s62) == 756 + 62 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f60) == 774 + 62 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s63) == 774 + 63 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f61) == 792 + 63 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s64) == 792 + 64 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f62) == 810 + 64 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s65) == 810 + 65 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f63) == 828 + 65 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s66) == 828 + 66 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f64) == 852 + 66 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s67) == 852 + 67 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f65) == 862 + 67 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s68) == 862 + 68 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f66) == 878 + 68 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s69) == 878 + 69 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f67) == 900 + 69 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s70) == 900 + 70 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f68) == 924 + 70 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s71) == 924 + 71 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f69) == 944 + 71 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s72) == 944 + 72 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f70) == 968 + 72 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s73) == 968 + 73 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f71) == 988 + 73 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s74) == 988 + 74 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f72) == 1012 + 74 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s75) == 1012 + 75 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f73) == 1032 + 75 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s76) == 1032 + 76 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f74) == 1056 + 76 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s77) == 1056 + 77 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f75) == 1076 + 77 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s78) == 1076 + 78 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f76) == 1100 + 78 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s79) == 1100 + 79 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f77) == 1120 + 79 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s80) == 1120 + 80 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f78) == 1144 + 80 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s81) == 1144 + 81 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f79) == 1168 + 81 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s82) == 1168 + 82 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f80) == 1192 + 82 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s83) == 1192 + 83 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f81) == 1216 + 83 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s84) == 1216 + 84 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f82) == 1238 + 84 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s85) == 1238 + 85 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f83) == 1258 + 85 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s86) == 1258 + 86 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f84) == 1278 + 86 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s87) == 1278 + 87 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f85) == 1298 + 87 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s88) == 1298 + 88 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f86) == 1318 + 88 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s89) == 1318 + 89 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f87) == 1338 + 89 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s90) == 1338 + 90 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f88) == 1358 + 90 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s91) == 1358 + 91 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f89) == 1378 + 91 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s92) == 1378 + 92 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f90) == 1398 + 92 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s93) == 1398 + 93 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f91) == 1418 + 93 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s94) == 1418 + 94 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f92) == 1440 + 94 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s95) == 1440 + 95 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f93) == 1448 + 95 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s96) == 1448 + 96 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f94) == 1460 + 96 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s97) == 1460 + 97 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f95) == 1482 + 97 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s98) == 1482 + 98 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f96) == 1484 + 98 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s99) == 1484 + 99 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f97) == 1504 + 99 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s100) == 1504 + 100 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f98) == 1514 + 100 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s101) == 1514 + 101 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f99) == 1540 + 101 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s102) == 1540 + 102 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f100) == 1560 + 102 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s103) == 1560 + 103 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f101) == 1580 + 103 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s104) == 1580 + 104 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f102) == 1600 + 104 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s105) == 1600 + 105 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f103) == 1620 + 105 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s106) == 1620 + 106 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f104) == 1640 + 106 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s107) == 1640 + 107 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f105) == 1660 + 107 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s108) == 1660 + 108 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f106) == 1680 + 108 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s109) == 1680 + 109 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f107) == 1700 + 109 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s110) == 1700 + 110 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f108) == 1720 + 110 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s111) == 1720 + 111 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f109) == 1740 + 111 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s112) == 1740 + 112 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f110) == 1760 + 112 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s113) == 1760 + 113 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f111) == 1780 + 113 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s114) == 1780 + 114 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f112) == 1800 + 114 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s115) == 1800 + 115 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f113) == 1820 + 115 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s116) == 1820 + 116 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f114) == 1840 + 116 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s117) == 1840 + 117 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f115) == 1860 + 117 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s118) == 1860 + 118 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f116) == 1880 + 118 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s119) == 1880 + 119 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f117) == 1900 + 119 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s120) == 1900 + 120 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f118) == 1920 + 120 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s121) == 1920 + 121 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f119) == 1940 + 121 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s122) == 1940 + 122 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f120) == 1960 + 122 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s123) == 1960 + 123 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f121) == 1980 + 123 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s124) == 1980 + 124 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f122) == 2000 + 124 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s125) == 2000 + 125 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f123) == 2020 + 125 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s126) == 2020 + 126 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f124) == 2040 + 126 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s127) == 2040 + 127 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f125) == 2060 + 127 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s128) == 2060 + 128 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f126) == 2080 + 128 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s129) == 2080 + 129 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f127) == 2100 + 129 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s130) == 2100 + 130 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f128) == 2120 + 130 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s131) == 2120 + 131 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f129) == 2140 + 131 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s132) == 2140 + 132 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f130) == 2146 + 132 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s133) == 2146 + 133 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f131) == 2158 + 133 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s134) == 2158 + 134 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, f132) == 2186 + 134 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s135) == 2186 + 135 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, t2) == 2194 + 135 * SIS_SCRIPT_P);
SIS_CT_ASSERT(offsetof(struct sis_script_stream, s136) == 2194 + 136 * SIS_SCRIPT_P);
SIS_CT_ASSERT(sizeof(struct sis_script_stream) == 2196 + 136 * SIS_SCRIPT_P);
/* END GENERATED LAYOUT */

/* THE GENERATED OFFSETS ARE ASSERTED IN POINTER WIDTHS, NOT IN BYTES,
 * because only the m68k build has 2740 bytes here: a host pointer is
 * eight, so every member after the first cut slides. Writing `== 876`
 * asserted the board's layout and broke the host build, which is the
 * mistake this spelling exists to stop repeating.
 *
 * What both targets DO share is that there is no padding, and that is
 * the property byte-exactness needs - a pad byte before a 2-mod-4
 * pointer would move every byte after it. So each offset is the words
 * before it plus the pointers before it. The board's actual 2740 bytes
 * are proved where that belongs: `make check-scriptdata` compiles this
 * for m68k and compares every byte against the staged ROM. */

extern const struct sis_script_stream sis_scripts;

/* ---- the spawn tables -------------------------------------------
 *
 * SIX BYTES, AND THE ONLY SPAWNER WHOSE ENTRIES ARE: two span bytes
 * and a script pointer, with no attr byte. The other four spawners use
 * struct sis_spawn_entry, which is eight. sis_transplant walks one of
 * these per level until a -1 in `lo`.
 *
 * A NULL `script` TAKES THE RANDOM ARM, where the LFSR picks one of the
 * four sub-tables and all four of its scripts are planted at once - so
 * one entry arms four. Exactly one entry in the shipped data is null,
 * on level 4.
 *
 * These tables are LEVEL DATA and are generated, not committed: a new
 * level is a new table over the same stream. The format is ours, so it
 * lives here; the contents are Atari's, so they do not.
 */
/* No SIS_BE_STRUCT, for the reason given at the stream above. The one
 * place an entry IS laid over ROM bytes is rom3_12dae, which runs only
 * on the cartridge, where native order already is the ROM's. */
struct __attribute__((packed)) sis_script_entry {
    uint8_t lo;                 /* +$0  trigger span, -> span_lo */
    uint8_t hi;                 /* +$1  trigger span, -> span_hi */
    const uint16_t *script;     /* +$2  -> script_src, or NULL */
};

/* Six bytes on the board, ten on the host: the span bytes plus one
 * pointer, with nothing padding the pointer up to an even multiple.
 * Asserted in pointer widths for the reason given at the stream. */
SIS_CT_ASSERT(offsetof(struct sis_script_entry, script) == 2);
SIS_CT_ASSERT(sizeof(struct sis_script_entry) == 2 + SIS_SCRIPT_P);

/* The terminator: sis_transplant stops on a negative `lo`. */
#define SIS_SCRIPT_END 0xFF

#define SIS_SCRIPT_LEVELS 6
#define SIS_SCRIPT_SUBTABS 4
#define SIS_SCRIPT_SUBTAB_LEN 4

/* One list per level, and the four sub-tables the null entry draws
 * from. Both are generated; see tools/scriptgen.py.
 *
 * INDEXED, NOT OFFSET. $12E0E computes `level * 4` and reads a long,
 * which is what a compiler emits for `levels[level]` over an array of
 * pointers: the six longs at $1DEC0 ARE that array. The multiply was
 * never in Atari's source and is not in ours.
 */
extern const struct sis_script_entry *const
    sis_script_levels[SIS_SCRIPT_LEVELS];
extern const uint16_t *const
    sis_script_subtabs[SIS_SCRIPT_SUBTABS][SIS_SCRIPT_SUBTAB_LEN];

/* THE SIX LISTS THEMSELVES, declared so that something names them. They
 * were static in the generated file and reached only through
 * sis_script_levels, which is fine for the code and wrong for the map:
 * tools/extents.py decides a cell is recovered by matching its name
 * against the extern declarations in src/, so six arrays that nothing
 * declared left six cells looking unconverted and kept 432 bytes of
 * them in the extent.
 *
 * THE COUNTS ARE ATARI'S. Each list is its spawn points and the $FF
 * entry that ends them, and the asserts below tie that count back to
 * the cell length: the ROM entry is six bytes, two for the row pair and
 * four for the script pointer, which is what struct sis_script_entry is
 * packed to on the board. The host's pointer is wider, so the assert
 * divides the cell by the ROM's six rather than comparing sizeof with
 * it. */
#define SIS_SCRIPT_ENTRY_ROM 6u
extern const struct sis_script_entry sis_script_level1[];
extern const struct sis_script_entry sis_script_level2[];
extern const struct sis_script_entry sis_script_level3[];
extern const struct sis_script_entry sis_script_level4[];
extern const struct sis_script_entry sis_script_level5[];
extern const struct sis_script_entry sis_script_level6[];

/* THE SIX ENTRY POINTS ONLY THE PORT NAMES. No table entry reaches
 * any of them, so following the tables cannot find them: region.c
 * plants four by flavor, proxwalk.c one at the goal and drive.c the
 * last through sis_plantrec. Every one was a bare cartridge address
 * in src/ until the stream became an object. $1D854 is 22 bytes
 * inside the script at $1D83E, on a SPAWN.
 *
 * TWO PAIRS FOR THE SAME TWO FLAVORS, both arms of the one script
 * rooted at $1D70E: the kill pair runs two frame lists and reaches
 * SCR_KILL, the other pair loops on IF_ALONE. A reader that assumes
 * one entry per flavor takes the wrong arm. */
extern const uint16_t *const sis_script_kill0b; /* $1D752, flavor $0B */
extern const uint16_t *const sis_script_scr0b;  /* $1D766, flavor $0B */
extern const uint16_t *const sis_script_kill0d; /* $1D798, flavor $0D */
extern const uint16_t *const sis_script_scr0d;  /* $1D7AC, flavor $0D */
extern const uint16_t *const sis_script_plant;  /* $1D854, sis_plantrec */
extern const uint16_t *const sis_script_goal;   /* $1DB80, the goal */

/* FROM src/records.h, which went to old-ports/. These two are ROM
 * data this file's readers walk, so they belong beside them rather
 * than in a shared tower of record types. */
/* ONE ANIMATION FRAME, $C bytes of ROM, reached through a script.
 *
 * A script is an array of longs, each either $FFFFFFFF or the address
 * of one of these, and a record's cursor walks it. $20C14, which the
 * four hammers on level 4 all carry, opens with the terminator and
 * then runs $21A6A, $21A8E and $21A9A three times over.
 *
 * THE BOX AT +$4 IS VERIFIED BY THE ARITHMETIC THAT READS IT, not by
 * its looks. The hammer frame at $21A6A holds `fc fc 08 08`, an
 * origin of (-4, -4) and a size of 8 by 8, and $29CCE's $0C arm turns
 * those four bytes into x in [-7, 7) and y in [-7, 7): the sprite's
 * own box grown by the marble's radius, measured in deltas from the
 * record to the marble. $175C8's acid walk reads the same four bytes
 * and substitutes (-2, -2) and 12 by 12 when the entry is the
 * terminator. All four are SIGNED, because both readers sign extend
 * them: widths come from the instructions, not from the fact that a
 * size is usually positive.
 *
 * +$0 THROUGH +$3 ARE NOT ESTABLISHED. They are two signed and two
 * small unsigned bytes ($21A6A has `fb fe 02 02`, $21386 `f0 fe 04
 * 04`) and no ported routine reads them, because the sprite drawing
 * is still Atari's. A name for them here would be a guess.
 *
 * +$8 IS A ROM ADDRESS and nothing more is claimed: $21A6A's is
 * $2993C. What lives there is not established either. */
/* struct sis_frame IS mobrec.h's, and used to be declared here too.
 * See the note above it there: the two disagreed on the extent and
 * named the same four bytes differently, and nothing included both
 * until $13966. */

/* ---- the spawn list, which is ROM data and not RAM ----
 *
 * FIVE ARRAYS ARE POPULATED THIS WAY, by near-identical routines
 * that index a per-level table with `$400394 * 4` and walk an
 * $FF-terminated list: the drive records, the Munchers, the marbles
 * here, the acid pools and the players. Only the drive records use a
 * 6-byte entry; the rest use this one. docs/record-format.md tables
 * the five. */
struct sis_acid_node;

struct sis_spawn_entry {
    uint8_t lo;              /* +$0  trigger span, -> +$76 */
    uint8_t hi;              /* +$1  trigger span, -> +$78 */
    /* +$2  the route, -> +$6E and +$72. A REAL POINTER: on the 68010 it
     * is the four big-endian bytes it always was, and NULL is the zero
     * that sends the entry down the random arm. */
    const struct sis_acid_node *def;
    uint8_t attr;            /* +$6  -> +$1B region */
    uint8_t pad;             /* +$7  always zero in every list */
};

/* NO RECORD IS DECLARED HERE FOR sis_olist, AND ONE WAS - WRONGLY.
 *
 * The 31 records at $4001DC on a $0E stride, the ones sis_idmap's
 * pointer table indexes, are struct sis_extent_head:
 * `{uint8_t type; uint8_t index; int16_t v[6];}` is exactly 14 bytes. A
 * `struct sis_olist_entry` went in here first with the same two bytes
 * and `unk_02[12]` where that type already names six words: strictly
 * worse, and a second name for one layout.
 *
 * SO THE RULE IS NOT JUST "A STRIDE IS A STRUCT". It is: a stride is a
 * struct, AND the struct may already exist. Search the strides and the
 * field pairs before declaring, which here would have meant noticing
 * that 1 + 1 + 12 is that shape.
 *
 * WHERE IT IS NOW, AND WHY THAT CHANGES THE ADVICE. This comment used
 * to place the type in src/extents.h and credit a cast in
 * src/display.c. Neither file exists: the ports moved, and the
 * declaration is old-ports/extents.h:49, which nothing in src/ includes
 * or uses. Its size assert lives there too and therefore NEVER RUNS,
 * old-ports being outside every build. So a routine substituted into
 * this area does not get to reuse the type; per AGENTS.md it writes it
 * again from the ROM, and the duplicate this comment warns about is a
 * duplicate of something that is not here. The warning still holds for
 * the records.h types, which are live and asserted. */

/* THE EXACT CONDITION, not __m68k__: TIDY_DEFS passes -D__m68k__ but
 * clang-tidy still parses with the host's 64-bit pointer, so the
 * narrower test is the one that is true on the board and false
 * everywhere else. `def` is a real pointer and these are the layout
 * the cartridge has. */
#if __SIZEOF_POINTER__ == 4
SIS_CT_ASSERT(offsetof(struct sis_spawn_entry, def) == 0x2);
SIS_CT_ASSERT(offsetof(struct sis_spawn_entry, attr) == 0x6);
SIS_CT_ASSERT(sizeof(struct sis_spawn_entry) == 0x8);
#endif

#endif /* SIS_SCRIPTDATA_H */
