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

/* Thin wrappers over src/membus.h, matching the t6g, dchain, slots
 * and respawn moves: the byte assembly used to opt this TU out of
 * SIS_NATIVE_MEMBUS at every one of its 120 call sites. Names stay
 * so the diff stays reviewable; they inline to one load or store.
 *
 * Over the base-plus-offset forms rather than the pointer ones,
 * because every call site here passes the image base and a full
 * address as the offset - scr_u32(mem, slot + 0x36), scr_u16(mem,
 * pc) - so the audit sees the true address. slots.c needed the
 * pointer forms for the opposite reason. */
static inline uint16_t scr_u16(const uint8_t *mem, uint32_t off)
{
    return rd_w(mem, off);
}

static inline uint32_t scr_u32(const uint8_t *mem, uint32_t off)
{
    return rd_l(mem, off);
}

static inline void scr_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    wr_l(mem, off, v);
}

static inline void scr_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    wr_w(mem, off, v);
}

/* Fetch one script word and advance the pointer. */
static int16_t scr_word(uint8_t *mem, uint32_t slot)
{
    uint32_t pc = scr_u32(mem, slot + 0x36);
    int16_t w = (int16_t)scr_u16(mem, pc);

    scr_put32(mem, slot + 0x36, pc + 2);
    return w;
}

/* Fetch the low byte of one script word and advance. */
static uint8_t scr_lowbyte(uint8_t *mem, uint32_t slot)
{
    uint32_t pc = scr_u32(mem, slot + 0x36);
    uint8_t b = mem[pc + 1];

    scr_put32(mem, slot + 0x36, pc + 2);
    return b;
}

/* Opcode $00: plant the position longs and the flavor bytes,
 * then publish through the request tables for flavor 1 or
 * queue a spawn record otherwise, with the flavor-6 counter
 * writes and the flavor-3 display fixup on the side. */
static void scr_spawn(uint8_t *mem, uint32_t slot,
                      const struct sis_script *t)
{
    int16_t x = scr_word(mem, slot);
    int16_t y = scr_word(mem, slot);
    int16_t z = scr_word(mem, slot);

    scr_put32(mem, slot + 0x0C, (uint32_t)((int32_t)x << 19));
    scr_put32(mem, slot + 0x10, (uint32_t)((int32_t)y << 19));
    scr_put32(mem, slot + 0x14, (uint32_t)((int32_t)z << 16));
    mem[slot + 0x1E] = scr_lowbyte(mem, slot);
    mem[slot + 0x1F] = scr_lowbyte(mem, slot);
    scr_put32(mem, slot + 0x42, t->rom0);
    if ((int8_t)mem[slot + 0x1E] == 1) {
        uint32_t q = scr_u32(mem, slot + 0x36);

        scr_put16(mem, slot + 0x26, scr_u16(mem, q));
        scr_put32(mem, slot + 0x36, q + 2);
        q = scr_u32(mem, slot + 0x36);
        scr_put16(mem, slot + 0x28, scr_u16(mem, q));
        scr_put32(mem, slot + 0x36, q + 2);
        q = scr_u32(mem, slot + 0x36);
        scr_put32(mem, slot + 0x46, scr_u32(mem, q));
        scr_put32(mem, slot + 0x36, q + 4);
        scr_put32(mem, slot + 0x3E, scr_u32(mem, slot + 0x46));
        sis_pubreq(mem, slot, &t->pub);
    } else {
        scr_put32(mem, slot + 0x3E, t->rom0);
        sis_spawnrec(mem, (int)(int8_t)mem[slot + 0x1F],
                     (int)(int8_t)mem[slot + 0x19], &t->spawn);
        if ((int8_t)mem[slot + 0x1F] == 6) {
            scr_put16(mem, slot + 0x52, 0);
            scr_put16(mem, slot + 0x54, 0x500);
            mem[t->clr75e] = 0;
            mem[t->cnt75c] = (uint8_t)(mem[t->cnt75c] + 1u);
            mem[slot + 0x25] = 0;
        }
    }
    if ((int8_t)mem[slot + 0x1F] == 3) {
        scr_put32(mem, slot + 0x4E, 0xFFFFFE00u);
        scr_put32(mem, t->w44a, 0x211FEu);
        mem[t->w456] = 2;
        scr_put32(mem, t->w44e, 0x2126Eu);
        mem[t->w458] = 3;
        scr_put32(mem, t->w452, 0x212B2u);
        mem[t->w45a] = 3;
    }
}

void sis_script(uint8_t *mem, uint32_t slot,
                const struct sis_script *t)
{
    for (;;) {
        uint32_t pc = scr_u32(mem, slot + 0x36);
        int op = (int)(int16_t)scr_u16(mem, pc);
        int cont = 0;

        scr_put32(mem, slot + 0x36, pc + 2);
        if (op >= 0 && op <= 0x12) {
            unsigned int i;
            uint32_t r;

            switch (op) {
            case 0:
                scr_spawn(mem, slot, t);
                cont = 1;
                break;
            case 1:
                scr_put16(mem, slot + 0x1C,
                          scr_u16(mem, scr_u32(mem, slot + 0x36)));
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, slot + 0x36) + 2);
                mem[slot + 0x21] = scr_lowbyte(mem, slot);
                scr_put32(mem, slot + 0x3E,
                          scr_u32(mem, slot + 0x4A));
                mem[slot + 0x20] = 0;
                mem[slot + 0x1A] = 1;
                break;
            case 2:
                if ((int8_t)mem[slot + 0x1F] == 0x0A)
                    sis_sound(mem, t->dis, t->latch, 0x60);
                scr_put16(mem, slot + 0x1C,
                          scr_u16(mem, scr_u32(mem, slot + 0x36)));
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, slot + 0x36) + 2);
                mem[slot + 0x23] = scr_lowbyte(mem, slot);
                scr_put32(mem, slot + 0x3E,
                          scr_u32(mem, slot + 0x46));
                mem[slot + 0x22] = 0;
                mem[slot + 0x1A] = 2;
                break;
            case 3:
                scr_put16(mem, slot + 0x1C,
                          scr_u16(mem, scr_u32(mem, slot + 0x36)));
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, slot + 0x36) + 2);
                mem[slot + 0x1A] = 0;
                break;
            case 4:
                mem[slot + 0x24] = scr_lowbyte(mem, slot);
                scr_put32(mem, slot + 0x2A,
                          scr_u32(mem, slot + 0x36));
                cont = 1;
                break;
            case 5:
                if (mem[slot + 0x24] == 0) {
                    scr_put32(mem, slot + 0x36,
                              scr_u32(mem, slot + 0x2A));
                } else {
                    mem[slot + 0x24] =
                        (uint8_t)(mem[slot + 0x24] - 1u);
                    if (mem[slot + 0x24] != 0)
                        scr_put32(mem, slot + 0x36,
                                  scr_u32(mem, slot + 0x2A));
                }
                cont = 1;
                break;
            case 6:
                mem[slot + 0x25] = scr_lowbyte(mem, slot);
                scr_put32(mem, slot + 0x2E,
                          scr_u32(mem, slot + 0x36));
                cont = 1;
                break;
            case 7:
                if (mem[slot + 0x25] == 0) {
                    scr_put32(mem, slot + 0x36,
                              scr_u32(mem, slot + 0x2E));
                } else {
                    mem[slot + 0x25] =
                        (uint8_t)(mem[slot + 0x25] - 1u);
                    if (mem[slot + 0x25] != 0)
                        scr_put32(mem, slot + 0x36,
                                  scr_u32(mem, slot + 0x2E));
                }
                cont = 1;
                break;
            case 8:
                if (scr_word(mem, slot) == 0) {
                    int found = 0;
                    unsigned int n = scr_u16(mem, t->nslots);

                    for (i = 0; i < n; i++) {
                        int16_t dx;
                        int16_t dy;

                        r = t->base + i * 0xE2u;
                        if (mem[r + 0x18] != 1)
                            continue;
                        dx = (int16_t)(((int32_t)scr_u32(mem, r + 0x0C) -
                                        (int32_t)scr_u32(mem, slot + 0x0C))
                                       >> 19);
                        dy = (int16_t)(((int32_t)scr_u32(mem, r + 0x10) -
                                        (int32_t)scr_u32(mem, slot + 0x10))
                                       >> 19);
                        if (dx >= 0 && dx < 3 && dy >= 0 && dy < 3) {
                            found = 1;
                            sis_sound(mem, t->dis, t->latch, 0x31);
                        }
                    }
                    if (found)
                        scr_put32(mem, slot + 0x36,
                                  scr_u32(mem,
                                          scr_u32(mem, slot + 0x36)));
                    else
                        scr_put32(mem, slot + 0x36,
                                  scr_u32(mem, slot + 0x36) + 2);
                } else {
                    scr_put32(mem, slot + 0x36,
                              scr_u32(mem, slot + 0x36) + 2);
                }
                cont = 1;
                break;
            case 9:
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, scr_u32(mem, slot + 0x36)));
                cont = 1;
                break;
            case 0xA:
                r = scr_u32(mem, slot + 0x36);
                scr_put32(mem, slot + 0x36, scr_u32(mem, r));
                scr_put32(mem, slot + 0x32, r + 4);
                cont = 1;
                break;
            case 0xB:
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, slot + 0x32));
                cont = 1;
                break;
            case 0xC:
                r = scr_u32(mem, scr_u32(mem, slot + 0x36));
                scr_put32(mem, slot + 0x46, r);
                scr_put32(mem, slot + 0x3E, r);
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, slot + 0x36) + 4);
                cont = 1;
                break;
            case 0xD:
                r = scr_u32(mem, scr_u32(mem, slot + 0x36));
                scr_put32(mem, slot + 0x4A, r);
                scr_put32(mem, slot + 0x3E, r);
                scr_put32(mem, slot + 0x36,
                          scr_u32(mem, slot + 0x36) + 4);
                cont = 1;
                break;
            case 0xE:
                scr_put32(mem, slot,
                          (uint32_t)((int32_t)scr_word(mem, slot) << 8));
                scr_put32(mem, slot + 0x04,
                          (uint32_t)((int32_t)scr_word(mem, slot) << 8));
                cont = 1;
                break;
            case 0xF:
                sis_recctl(mem, slot, 1, 0, &t->rec);
                break;
            case 0x10:
                scr_put32(mem, slot + 0x0C,
                          scr_u32(mem, slot) +
                          scr_u32(mem, slot + 0x0C));
                scr_put32(mem, slot + 0x10,
                          scr_u32(mem, slot + 0x04) +
                          scr_u32(mem, slot + 0x10));
                cont = 1;
                break;
            case 0x11:
                scr_put32(mem, slot + 0x32,
                          scr_u32(mem, slot + 0x36) - 2u);
                mem[slot + 0x1A] = 4;
                mem[slot + 0x1B] = scr_lowbyte(mem, slot);
                break;
            case 0x12:
                {
                    int alive = 1;
                    unsigned int n = scr_u16(mem, t->nslots);
                    uint32_t me = mem[slot + 0x1B];

                    for (i = 0; i < n; i++) {
                        uint32_t o;

                        r = t->base + i * 0xE2u;
                        if (mem[r + 0x18] != 1)
                            continue;
                        o = mem[r + 0x1B];
                        if (o == me || (o == me + 1 && o >= 0x1E))
                            alive = 0;
                    }
                    if (alive) {
                        uint32_t cls = mem[slot + 0x1B];

                        scr_put32(mem, slot + 0x36,
                                  scr_u32(mem,
                                          scr_u32(mem, slot + 0x36)));
                        sis_sound(mem, t->dis, t->latch,
                                  (uint8_t)scr_u32(mem,
                                                   t->stab +
                                                   (cls - 0x1E) * 4u));
                    } else {
                        scr_put32(mem, slot + 0x36,
                                  scr_u32(mem, slot + 0x36) + 4);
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

void sis_scriptereq(uint8_t *mem, uint32_t slot,
                    const struct sis_scriptereq *t)
{
    if (scr_u16(mem, t->state) == 4) {
        if (mem[slot + 0x1B] == 5 && !(mem[t->flags] & 1)) {
            sis_sound(mem, t->script.dis, t->script.latch, 0x15);
            mem[t->flags] = (uint8_t)(mem[t->flags] | 1u);
        } else if (mem[slot + 0x1B] == 6 && !(mem[t->flags] & 2)) {
            sis_sound(mem, t->script.dis, t->script.latch, 0x16);
            mem[t->flags] = (uint8_t)(mem[t->flags] | 2u);
        }
    }
    if (scr_u16(mem, t->state) == 3) {
        if (mem[slot + 0x1B] == 0x14 && !(mem[t->flags] & 1)) {
            sis_sound(mem, t->script.dis, t->script.latch, 0x0F);
            mem[t->flags] = (uint8_t)(mem[t->flags] | 1u);
        } else if ((mem[slot + 0x1B] == 7 || mem[slot + 0x1B] == 6) &&
                   !(mem[t->flags] & 2)) {
            sis_sound(mem, t->script.dis, t->script.latch, 0x12);
            mem[t->flags] = (uint8_t)(mem[t->flags] | 2u);
            scr_put16(mem, t->timer, 0x3C);
        }
        sis_spawn3(mem, &t->sp3);
        for (unsigned int i = 0; i < 25; i++) {
            uint32_t r = t->rec + i * 0x56u;

            if (mem[r + 0x18] == 1 && mem[r + 0x1A] == 4 &&
                mem[r + 0x1B] == mem[slot + 0x1B]) {
                /* $13A60 reads the class with move.b then ext.w
                 * and ext.l, so the index is (int8_t)class - $1E
                 * as a SIGNED long. A class under $1E lands on
                 * the same negative offset either way, because
                 * the unsigned subtraction wraps to it in 32
                 * bits, but a class of $80 or over does not:
                 * signed it reads 632 bytes below the table,
                 * unsigned 392 above it. */
                int32_t cls;

                if (mem[r + 0x1F] == 0x0B)
                    scr_put32(mem, r + 0x36, t->scr0b);
                if (mem[r + 0x1F] == 0x0D)
                    scr_put32(mem, r + 0x36, t->scr0d);
                cls = (int32_t)(int8_t)mem[r + 0x1B]; // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
                sis_sound(mem, t->script.dis, t->script.latch,
                          (uint8_t)scr_u32(mem,
                                           t->rstab +
                                           (uint32_t)(cls - 0x1E) * 4u));
                sis_script(mem, r, &t->script);
            }
        }
    }
}
