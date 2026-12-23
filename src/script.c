/* Slot script interpreter and requester.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One loop iteration fetches one sign-extended opcode word and
 * dispatches on $00-$12; anything else ends the run. Opcodes
 * that continue set cont, the rest fall out and return,
 * matching the ROM tst/bne tail.
 */
#include "script.h"

#include "membus.h"
/* FOR struct sis_drive_rec AND struct sis_player_rec, which are now
 * what this file walks: the record it interprets and the array its
 * two scan opcodes search. */
#include "records.h"

/* Thin wrappers over src/membus.h, matching the t6g, dchain, slots
 * and respawn moves: the byte assembly used to opt this TU out of
 * SIS_NATIVE_MEMBUS at every one of its call sites. They inline to
 * one load or store.
 *
 * WHAT IS LEFT FOR THEM IS THE SCRIPT STREAM AND THE CONTEXT CELLS,
 * which is the point. The record's own fields used to come through
 * here too, as `scr_u32(slot + 0x36)` and 121 siblings, because the
 * routine took a bare `uint32_t slot`. Those are member access now.
 * What still needs an address is genuinely addressed: the opcode and
 * operand words at the program counter, the frame pointers a cursor
 * names, and the fixed work-RAM cells the context carries.
 *
 * NO `mem`: every call site passed the image base and a FULL ADDRESS
 * as the offset, so the base was carrying no information the offset
 * did not already hold, and on the cartridge it is NULL, making every
 * one of them arithmetic on a null pointer. The at_ accessors take
 * the address alone and compile to the ROM's own absolute moves. */
static inline uint16_t scr_u16(uint32_t off)
{
    return at_u16(off);
}

static inline uint32_t scr_u32(uint32_t off)
{
    return at_u32(off);
}

static inline uint8_t scr_b(uint32_t off)
{
    return at_b(off);
}

static inline void scr_put32(uint32_t off, uint32_t v)
{
    at_put32(off, v);
}

static inline void scr_put16(uint32_t off, uint16_t v)
{
    at_put16(off, v);
}

static inline void scr_putb(uint32_t off, uint8_t v)
{
    *SIS_AT(off) = v;
}

/* Fetch one script word and advance the program counter. */
static int16_t scr_word(struct sis_drive_rec *rec)
{
    uint32_t pc = rec->script_pc;
    int16_t w = (int16_t)scr_u16(pc);

    rec->script_pc = pc + 2;
    return w;
}

/* Fetch the low byte of one script word and advance. */
static uint8_t scr_lowbyte(struct sis_drive_rec *rec)
{
    uint32_t pc = rec->script_pc;
    uint8_t b = scr_b(pc + 1);

    rec->script_pc = pc + 2;
    return b;
}

/* Opcode $00: plant the position longs and the flavor bytes,
 * then publish through the request tables for flavor 1 or
 * queue a spawn record otherwise, with the flavor-6 counter
 * writes and the flavor-3 display fixup on the side. */
static void scr_spawn(struct sis_drive_rec *rec, const struct sis_script *t)
{
    int16_t x = scr_word(rec);
    int16_t y = scr_word(rec);
    int16_t z = scr_word(rec);

    rec->h.pos_x.all = (uint32_t)((int32_t)x << 19);
    rec->h.pos_y.all = (uint32_t)((int32_t)y << 19);
    rec->h.ground.all = (uint32_t)((int32_t)z << 16);
    rec->flag1e = scr_lowbyte(rec);
    rec->flavor = scr_lowbyte(rec);
    rec->frame_pub = t->rom0;
    if ((int8_t)rec->flag1e == 1) {
        uint32_t q = rec->script_pc;

        rec->unk_26 = scr_u16(q);
        rec->script_pc = q + 2;
        q = rec->script_pc;
        rec->unk_28 = scr_u16(q);
        rec->script_pc = q + 2;
        q = rec->script_pc;
        rec->head = scr_u32(q);
        rec->script_pc = q + 4;
        rec->frame_cur = rec->head;
        sis_pubreq(rec);
    } else {
        rec->frame_cur = t->rom0;
        sis_spawnrec((int)(int8_t)rec->flavor,
                     (int)(int8_t)rec->h.index);
        if ((int8_t)rec->flavor == 6) {
            rec->span_lo = 0;
            rec->span_hi = 0x500;
            scr_putb(t->clr75e, 0);
            scr_putb(t->cnt75c, (uint8_t)(scr_b(t->cnt75c) + 1u));
            rec->tick = 0;
        }
    }
    if ((int8_t)rec->flavor == 3) {
        /* ONE LONG STORE AT +$4E, WHICH IS THE PUBLISHED PAIR. $12A94
         * writes `#$FFFFFE00` as a single move.l across both words,
         * and records.h's note is that a long two routines assemble
         * and split as two words was never a long. Spelled as the
         * pair, it is pub_x = -1 and pub_y = -512. */
        rec->pub_x = -1;
        rec->pub_y = -512;
        scr_put32(t->w44a, 0x211FEu);
        scr_putb(t->w456, 2);
        scr_put32(t->w44e, 0x2126Eu);
        scr_putb(t->w458, 3);
        scr_put32(t->w452, 0x212B2u);
        scr_putb(t->w45a, 3);
    }
}

void sis_script(struct sis_drive_rec *rec, const struct sis_script *t)
{
    for (;;) {
        uint32_t pc = rec->script_pc;
        int op = (int)(int16_t)scr_u16(pc);
        int cont = 0;

        rec->script_pc = pc + 2;
        if (op >= 0 && op <= 0x12) {
            unsigned int i;
            uint32_t r;

            switch (op) {
            case 0:
                scr_spawn(rec, t);
                cont = 1;
                break;
            case 1:
                rec->countdown = scr_u16(rec->script_pc);
                rec->script_pc += 2;
                rec->limit_a = scr_lowbyte(rec);
                rec->frame_cur = rec->head_alt;
                rec->count_a = 0;
                rec->h.mode = 1;
                break;
            case 2:
                if ((int8_t)rec->flavor == 0x0A)
                    sis_sound(t->dis, t->latch, 0x60);
                rec->countdown = scr_u16(rec->script_pc);
                rec->script_pc += 2;
                rec->limit_b = scr_lowbyte(rec);
                rec->frame_cur = rec->head;
                rec->count_b = 0;
                rec->h.mode = 2;
                break;
            case 3:
                rec->countdown = scr_u16(rec->script_pc);
                rec->script_pc += 2;
                rec->h.mode = 0;
                break;
            case 4:
                rec->loop_a = scr_lowbyte(rec);
                rec->loop_a_top = rec->script_pc;
                cont = 1;
                break;
            case 5:
                if (rec->loop_a == 0) {
                    rec->script_pc = rec->loop_a_top;
                } else {
                    rec->loop_a = (uint8_t)(rec->loop_a - 1u);
                    if (rec->loop_a != 0)
                        rec->script_pc = rec->loop_a_top;
                }
                cont = 1;
                break;
            case 6:
                rec->tick = scr_lowbyte(rec);
                rec->loop_b_top = rec->script_pc;
                cont = 1;
                break;
            case 7:
                if (rec->tick == 0) {
                    rec->script_pc = rec->loop_b_top;
                } else {
                    rec->tick = (uint8_t)(rec->tick - 1u);
                    if (rec->tick != 0)
                        rec->script_pc = rec->loop_b_top;
                }
                cont = 1;
                break;
            case 8:
                if (scr_word(rec) == 0) {
                    const struct sis_player_rec *tab =
                        SIS_AS_CONST(struct sis_player_rec, t->base);
                    int found = 0;
                    unsigned int n = scr_u16(t->nslots);

                    for (i = 0; i < n; i++) {
                        const struct sis_player_rec *p = tab + i;
                        int16_t dx;
                        int16_t dy;

                        if (p->h.status != 1)
                            continue;
                        dx = (int16_t)(((int32_t)p->h.pos_x.all -
                                        (int32_t)rec->h.pos_x.all)
                                       >> 19);
                        dy = (int16_t)(((int32_t)p->h.pos_y.all -
                                        (int32_t)rec->h.pos_y.all)
                                       >> 19);
                        if (dx >= 0 && dx < 3 && dy >= 0 && dy < 3) {
                            found = 1;
                            sis_sound(t->dis, t->latch, 0x31);
                        }
                    }
                    if (found)
                        rec->script_pc = scr_u32(rec->script_pc);
                    else
                        rec->script_pc += 2;
                } else {
                    rec->script_pc += 2;
                }
                cont = 1;
                break;
            case 9:
                rec->script_pc = scr_u32(rec->script_pc);
                cont = 1;
                break;
            case 0xA:
                r = rec->script_pc;
                rec->script_pc = scr_u32(r);
                rec->ret_pc = r + 4;
                cont = 1;
                break;
            case 0xB:
                rec->script_pc = rec->ret_pc;
                cont = 1;
                break;
            case 0xC:
                r = scr_u32(rec->script_pc);
                rec->head = r;
                rec->frame_cur = r;
                rec->script_pc += 4;
                cont = 1;
                break;
            case 0xD:
                r = scr_u32(rec->script_pc);
                rec->head_alt = r;
                rec->frame_cur = r;
                rec->script_pc += 4;
                cont = 1;
                break;
            case 0xE:
                rec->h.vel_x.all = (uint32_t)((int32_t)scr_word(rec) << 8);
                rec->h.vel_y.all = (uint32_t)((int32_t)scr_word(rec) << 8);
                cont = 1;
                break;
            case 0xF:
                /* sis_recctl IS STILL A BARE SLOT, and it is now the
                 * only one this file hands an address to. SIS_OFF is
                 * the seam until that routine takes the record. */
                sis_recctl(SIS_OFF(rec), 1, 0);
                break;
            case 0x10:
                rec->h.pos_x.all = rec->h.vel_x.all + rec->h.pos_x.all;
                rec->h.pos_y.all = rec->h.vel_y.all + rec->h.pos_y.all;
                cont = 1;
                break;
            case 0x11:
                rec->ret_pc = rec->script_pc - 2u;
                rec->h.mode = 4;
                rec->h.spawn_attr = scr_lowbyte(rec);
                break;
            case 0x12:
                {
                    const struct sis_player_rec *tab =
                        SIS_AS_CONST(struct sis_player_rec, t->base);
                    int alive = 1;
                    unsigned int n = scr_u16(t->nslots);
                    uint32_t me = rec->h.spawn_attr;

                    for (i = 0; i < n; i++) {
                        const struct sis_player_rec *p = tab + i;
                        uint32_t o;

                        if (p->h.status != 1)
                            continue;
                        o = p->h.spawn_attr;
                        if (o == me || (o == me + 1 && o >= 0x1E))
                            alive = 0;
                    }
                    if (alive) {
                        uint32_t cls = rec->h.spawn_attr;

                        rec->script_pc = scr_u32(rec->script_pc);
                        sis_sound(t->dis, t->latch,
                                  (uint8_t)scr_u32(t->stab +
                                                   (cls - 0x1E) * 4u));
                    } else {
                        rec->script_pc += 4;
                    }
                }
                cont = 1;
                break;
            default:
                break;
            }
        }
        if (!cont)
            return;
    }
}

/* `mem` IS GONE, AND THE TIER THE OLD NOTE WAITED FOR WAS ALREADY
 * EMPTY. It said the base survived "for one call: the sis_spawn3
 * below. That routine reaches foe_rand, sis_pubrec and sis_unqueue,
 * each of which still takes a base" - and none of the three does any
 * more. foe_rand is a static on the rand state, sis_unqueue is
 * `(int bank, int iden)`, and sis_pubrec takes a row record, so
 * sis_spawn3 dropped its base and this followed with nothing left
 * holding it. Everything else here already reached memory absolutely.
 *
 * AND THE SLOT IS A TYPED RECORD. $259A6 pushes A2 and nothing else;
 * the one offset this reached by hand, +$1B, is spawn_attr out of the
 * shared head. */
void sis_scriptereq(const struct sis_player_rec *rec,
                    const struct sis_scriptereq *t)
{
    uint8_t attr = rec->h.spawn_attr;

    if (scr_u16(t->state) == 4) {
        if (attr == 5 && !(scr_b(t->flags) & 1)) {
            sis_sound(t->script.dis, t->script.latch, 0x15);
            scr_putb(t->flags, (uint8_t)(scr_b(t->flags) | 1u));
        } else if (attr == 6 && !(scr_b(t->flags) & 2)) {
            sis_sound(t->script.dis, t->script.latch, 0x16);
            scr_putb(t->flags, (uint8_t)(scr_b(t->flags) | 2u));
        }
    }
    if (scr_u16(t->state) == 3) {
        /* THE $56 STRIDE WAS A MISSING TYPE, which is the whole of
         * what this loop used to spell by hand: `t->rec + i * 0x56u`
         * and then eight offsets off it. It is the drive array. */
        struct sis_drive_rec *tab = SIS_AS(struct sis_drive_rec, t->rec);

        if (attr == 0x14 && !(scr_b(t->flags) & 1)) {
            sis_sound(t->script.dis, t->script.latch, 0x0F);
            scr_putb(t->flags, (uint8_t)(scr_b(t->flags) | 1u));
        } else if ((attr == 7 || attr == 6) &&
                   !(scr_b(t->flags) & 2)) {
            sis_sound(t->script.dis, t->script.latch, 0x12);
            scr_putb(t->flags, (uint8_t)(scr_b(t->flags) | 2u));
            scr_put16(t->timer, 0x3C);
        }
        sis_spawn3(&t->sp3);
        for (unsigned int i = 0; i < SIS_DRIVE_COUNT; i++) {
            struct sis_drive_rec *d = tab + i;

            if (d->h.status == 1 && d->h.mode == 4 &&
                d->h.spawn_attr == attr) {
                /* $13A60 reads the class with move.b then ext.w
                 * and ext.l, so the index is (int8_t)class - $1E
                 * as a SIGNED long. A class under $1E lands on
                 * the same negative offset either way, because
                 * the unsigned subtraction wraps to it in 32
                 * bits, but a class of $80 or over does not:
                 * signed it reads 632 bytes below the table,
                 * unsigned 392 above it. */
                int32_t cls;

                if (d->flavor == 0x0B)
                    d->script_pc = t->scr0b;
                if (d->flavor == 0x0D)
                    d->script_pc = t->scr0d;
                cls = (int32_t)(int8_t)d->h.spawn_attr; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                sis_sound(t->script.dis, t->script.latch,
                          (uint8_t)scr_u32(t->rstab +
                                           (uint32_t)(cls - 0x1E) * 4u));
                sis_script(d, &t->script);
            }
        }
    }
}
