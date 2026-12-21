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
/* FOR struct sis_player_rec, which sis_scriptereq now takes: the one
 * offset it reached by hand, +$1B, is spawn_attr out of the shared
 * head. */
#include "records.h"

/* Thin wrappers over src/membus.h, matching the t6g, dchain, slots
 * and respawn moves: the byte assembly used to opt this TU out of
 * SIS_NATIVE_MEMBUS at every one of its 120 call sites. Names stay
 * so the diff stays reviewable; they inline to one load or store.
 *
 * NO `mem` ANY MORE, which is what the note below used to argue for
 * keeping: every call site passed the image base and a FULL ADDRESS as
 * the offset - scr_u32(slot + 0x36) - so the base was carrying no
 * information the offset did not already hold, and on the cartridge it
 * is NULL, making every one of them arithmetic on a null pointer. The
 * at_ accessors take the address alone and compile to the ROM's own
 * absolute moves.
 *
 * THE BYTE FORMS ARE NEW, and they are why this reads as a rename
 * rather than a rewrite: the 53 raw `mem[addr]` sites in this file had
 * no wrapper to go through, so they became scr_b and scr_putb instead
 * of 53 separate SIS_AT spellings. */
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

/* Fetch one script word and advance the pointer. */
static int16_t scr_word(uint32_t slot)
{
    uint32_t pc = scr_u32(slot + 0x36);
    int16_t w = (int16_t)scr_u16(pc);

    scr_put32(slot + 0x36, pc + 2);
    return w;
}

/* Fetch the low byte of one script word and advance. */
static uint8_t scr_lowbyte(uint32_t slot)
{
    uint32_t pc = scr_u32(slot + 0x36);
    uint8_t b = scr_b(pc + 1);

    scr_put32(slot + 0x36, pc + 2);
    return b;
}

/* Opcode $00: plant the position longs and the flavor bytes,
 * then publish through the request tables for flavor 1 or
 * queue a spawn record otherwise, with the flavor-6 counter
 * writes and the flavor-3 display fixup on the side. */
static void scr_spawn(uint32_t slot, const struct sis_script *t)
{
    int16_t x = scr_word(slot);
    int16_t y = scr_word(slot);
    int16_t z = scr_word(slot);

    scr_put32(slot + 0x0C, (uint32_t)((int32_t)x << 19));
    scr_put32(slot + 0x10, (uint32_t)((int32_t)y << 19));
    scr_put32(slot + 0x14, (uint32_t)((int32_t)z << 16));
    scr_putb(slot + 0x1E, scr_lowbyte(slot));
    scr_putb(slot + 0x1F, scr_lowbyte(slot));
    scr_put32(slot + 0x42, t->rom0);
    if ((int8_t)scr_b(slot + 0x1E) == 1) {
        uint32_t q = scr_u32(slot + 0x36);

        scr_put16(slot + 0x26, scr_u16(q));
        scr_put32(slot + 0x36, q + 2);
        q = scr_u32(slot + 0x36);
        scr_put16(slot + 0x28, scr_u16(q));
        scr_put32(slot + 0x36, q + 2);
        q = scr_u32(slot + 0x36);
        scr_put32(slot + 0x46, scr_u32(q));
        scr_put32(slot + 0x36, q + 4);
        scr_put32(slot + 0x3E, scr_u32(slot + 0x46));
        sis_pubreq((struct sis_drive_rec *)SIS_AT(slot));
    } else {
        scr_put32(slot + 0x3E, t->rom0);
        sis_spawnrec((int)(int8_t)scr_b(slot + 0x1F),
                     (int)(int8_t)scr_b(slot + 0x19), &t->spawn);
        if ((int8_t)scr_b(slot + 0x1F) == 6) {
            scr_put16(slot + 0x52, 0);
            scr_put16(slot + 0x54, 0x500);
            scr_putb(t->clr75e, 0);
            scr_putb(t->cnt75c, (uint8_t)(scr_b(t->cnt75c) + 1u));
            scr_putb(slot + 0x25, 0);
        }
    }
    if ((int8_t)scr_b(slot + 0x1F) == 3) {
        scr_put32(slot + 0x4E, 0xFFFFFE00u);
        scr_put32(t->w44a, 0x211FEu);
        scr_putb(t->w456, 2);
        scr_put32(t->w44e, 0x2126Eu);
        scr_putb(t->w458, 3);
        scr_put32(t->w452, 0x212B2u);
        scr_putb(t->w45a, 3);
    }
}

void sis_script(uint32_t slot, const struct sis_script *t)
{
    for (;;) {
        uint32_t pc = scr_u32(slot + 0x36);
        int op = (int)(int16_t)scr_u16(pc);
        int cont = 0;

        scr_put32(slot + 0x36, pc + 2);
        if (op >= 0 && op <= 0x12) {
            unsigned int i;
            uint32_t r;

            switch (op) {
            case 0:
                scr_spawn(slot, t);
                cont = 1;
                break;
            case 1:
                scr_put16(slot + 0x1C,
                          scr_u16(scr_u32(slot + 0x36)));
                scr_put32(slot + 0x36,
                          scr_u32(slot + 0x36) + 2);
                scr_putb(slot + 0x21, scr_lowbyte(slot));
                scr_put32(slot + 0x3E,
                          scr_u32(slot + 0x4A));
                scr_putb(slot + 0x20, 0);
                scr_putb(slot + 0x1A, 1);
                break;
            case 2:
                if ((int8_t)scr_b(slot + 0x1F) == 0x0A)
                    sis_sound(t->dis, t->latch, 0x60);
                scr_put16(slot + 0x1C,
                          scr_u16(scr_u32(slot + 0x36)));
                scr_put32(slot + 0x36,
                          scr_u32(slot + 0x36) + 2);
                scr_putb(slot + 0x23, scr_lowbyte(slot));
                scr_put32(slot + 0x3E,
                          scr_u32(slot + 0x46));
                scr_putb(slot + 0x22, 0);
                scr_putb(slot + 0x1A, 2);
                break;
            case 3:
                scr_put16(slot + 0x1C,
                          scr_u16(scr_u32(slot + 0x36)));
                scr_put32(slot + 0x36,
                          scr_u32(slot + 0x36) + 2);
                scr_putb(slot + 0x1A, 0);
                break;
            case 4:
                scr_putb(slot + 0x24, scr_lowbyte(slot));
                scr_put32(slot + 0x2A,
                          scr_u32(slot + 0x36));
                cont = 1;
                break;
            case 5:
                if (scr_b(slot + 0x24) == 0) {
                    scr_put32(slot + 0x36,
                              scr_u32(slot + 0x2A));
                } else {
                    scr_putb(slot + 0x24,
                             (uint8_t)(scr_b(slot + 0x24) - 1u));
                    if (scr_b(slot + 0x24) != 0)
                        scr_put32(slot + 0x36,
                                  scr_u32(slot + 0x2A));
                }
                cont = 1;
                break;
            case 6:
                scr_putb(slot + 0x25, scr_lowbyte(slot));
                scr_put32(slot + 0x2E,
                          scr_u32(slot + 0x36));
                cont = 1;
                break;
            case 7:
                if (scr_b(slot + 0x25) == 0) {
                    scr_put32(slot + 0x36,
                              scr_u32(slot + 0x2E));
                } else {
                    scr_putb(slot + 0x25,
                             (uint8_t)(scr_b(slot + 0x25) - 1u));
                    if (scr_b(slot + 0x25) != 0)
                        scr_put32(slot + 0x36,
                                  scr_u32(slot + 0x2E));
                }
                cont = 1;
                break;
            case 8:
                if (scr_word(slot) == 0) {
                    int found = 0;
                    unsigned int n = scr_u16(t->nslots);

                    for (i = 0; i < n; i++) {
                        int16_t dx;
                        int16_t dy;

                        r = t->base + i * 0xE2u;
                        if (scr_b(r + 0x18) != 1)
                            continue;
                        dx = (int16_t)(((int32_t)scr_u32(r + 0x0C) -
                                        (int32_t)scr_u32(slot + 0x0C))
                                       >> 19);
                        dy = (int16_t)(((int32_t)scr_u32(r + 0x10) -
                                        (int32_t)scr_u32(slot + 0x10))
                                       >> 19);
                        if (dx >= 0 && dx < 3 && dy >= 0 && dy < 3) {
                            found = 1;
                            sis_sound(t->dis, t->latch, 0x31);
                        }
                    }
                    if (found)
                        scr_put32(slot + 0x36,
                                  scr_u32(scr_u32(slot + 0x36)));
                    else
                        scr_put32(slot + 0x36,
                                  scr_u32(slot + 0x36) + 2);
                } else {
                    scr_put32(slot + 0x36,
                              scr_u32(slot + 0x36) + 2);
                }
                cont = 1;
                break;
            case 9:
                scr_put32(slot + 0x36,
                          scr_u32(scr_u32(slot + 0x36)));
                cont = 1;
                break;
            case 0xA:
                r = scr_u32(slot + 0x36);
                scr_put32(slot + 0x36, scr_u32(r));
                scr_put32(slot + 0x32, r + 4);
                cont = 1;
                break;
            case 0xB:
                scr_put32(slot + 0x36,
                          scr_u32(slot + 0x32));
                cont = 1;
                break;
            case 0xC:
                r = scr_u32(scr_u32(slot + 0x36));
                scr_put32(slot + 0x46, r);
                scr_put32(slot + 0x3E, r);
                scr_put32(slot + 0x36,
                          scr_u32(slot + 0x36) + 4);
                cont = 1;
                break;
            case 0xD:
                r = scr_u32(scr_u32(slot + 0x36));
                scr_put32(slot + 0x4A, r);
                scr_put32(slot + 0x3E, r);
                scr_put32(slot + 0x36,
                          scr_u32(slot + 0x36) + 4);
                cont = 1;
                break;
            case 0xE:
                scr_put32(slot,
                          (uint32_t)((int32_t)scr_word(slot) << 8));
                scr_put32(slot + 0x04,
                          (uint32_t)((int32_t)scr_word(slot) << 8));
                cont = 1;
                break;
            case 0xF:
                sis_recctl(slot, 1, 0);
                break;
            case 0x10:
                scr_put32(slot + 0x0C,
                          scr_u32(slot) +
                          scr_u32(slot + 0x0C));
                scr_put32(slot + 0x10,
                          scr_u32(slot + 0x04) +
                          scr_u32(slot + 0x10));
                cont = 1;
                break;
            case 0x11:
                scr_put32(slot + 0x32,
                          scr_u32(slot + 0x36) - 2u);
                scr_putb(slot + 0x1A, 4);
                scr_putb(slot + 0x1B, scr_lowbyte(slot));
                break;
            case 0x12:
                {
                    int alive = 1;
                    unsigned int n = scr_u16(t->nslots);
                    uint32_t me = scr_b(slot + 0x1B);

                    for (i = 0; i < n; i++) {
                        uint32_t o;

                        r = t->base + i * 0xE2u;
                        if (scr_b(r + 0x18) != 1)
                            continue;
                        o = scr_b(r + 0x1B);
                        if (o == me || (o == me + 1 && o >= 0x1E))
                            alive = 0;
                    }
                    if (alive) {
                        uint32_t cls = scr_b(slot + 0x1B);

                        scr_put32(slot + 0x36,
                                  scr_u32(scr_u32(slot + 0x36)));
                        sis_sound(t->dis, t->latch,
                                  (uint8_t)scr_u32(t->stab +
                                                   (cls - 0x1E) * 4u));
                    } else {
                        scr_put32(slot + 0x36,
                                  scr_u32(slot + 0x36) + 4);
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
        for (unsigned int i = 0; i < 25; i++) {
            uint32_t r = t->rec + i * 0x56u;

            if (scr_b(r + 0x18) == 1 && scr_b(r + 0x1A) == 4 &&
                scr_b(r + 0x1B) == attr) {
                /* $13A60 reads the class with move.b then ext.w
                 * and ext.l, so the index is (int8_t)class - $1E
                 * as a SIGNED long. A class under $1E lands on
                 * the same negative offset either way, because
                 * the unsigned subtraction wraps to it in 32
                 * bits, but a class of $80 or over does not:
                 * signed it reads 632 bytes below the table,
                 * unsigned 392 above it. */
                int32_t cls;

                if (scr_b(r + 0x1F) == 0x0B)
                    scr_put32(r + 0x36, t->scr0b);
                if (scr_b(r + 0x1F) == 0x0D)
                    scr_put32(r + 0x36, t->scr0d);
                cls = (int32_t)(int8_t)scr_b(r + 0x1B); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                sis_sound(t->script.dis, t->script.latch,
                          (uint8_t)scr_u32(t->rstab +
                                           (uint32_t)(cls - 0x1E) * 4u));
                sis_script(r, &t->script);
            }
        }
    }
}
