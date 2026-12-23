/* The particle pair: declarations for src/particles.c.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * These came out of src/slots.h with the routines they declare. The
 * (FUN_000xxxxx) tags below are what tools/coverage.py attributes the
 * ports by: the names stopped encoding their addresses when they became
 * sis_ring_step and sis_trail_step, and neither is grandfathered in
 * UNTAGGED_OK, so removing a tag here fails `make audit`.
 */
#ifndef SIS_PARTICLES_H
#define SIS_PARTICLES_H

#include <stdint.h>

#include "records.h"

/* Particle ring (FUN_00013ADE): eight particles laid out around
 * a ring whose angle advances $32 of 402 steps each time, from
 * a sine table folded through four quadrants and a per-particle
 * offset pair.
 *
 * A +0x57 byte of $64, $65 or $66 is a REQUEST rather than a
 * count: it reseeds to $30, $18 or $24 and zeroes the angle at
 * +0x2E. The byte is then decremented whatever it held, and the
 * answer is 1 only when that leaves zero.
 *
 * Mode $0B at +0x1A runs the radius BACKWARDS, the working
 * count becoming $24 minus itself, so the ring grows rather
 * than shrinks.
 *
 * The two output arrays are CROSSED: accepted particles 0 to 3
 * are written at +0xA4 and 4 upwards at +0x38, which is the
 * reverse of the order the arrays appear in. The index counts
 * ACCEPTED particles, so one failing the screen bounds does not
 * advance it.
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. There was a context of three -
 * a base, the sine table $1EDA2 that sis_orient also reads, and the
 * ring offsets $1EF32 - and both tables were named in the map already,
 * so the routine takes the record alone and its shim is a jmp. */
int sis_ring_step(struct sis_player_rec *rec);

/* Particle trail (FUN_00013D38): sis_ring_step's sibling, sharing
 * its offset table, its crossed output arrays and its answer.
 * Where the ring puts eight particles around a circle, this
 * strings them along a path from the record's own position to a
 * target slot's, in THREE segments: before the path, the first
 * half, the second.
 *
 * The target comes through two indirections: the byte at +0x58
 * indexes `ptrs`, and the slot that names supplies the
 * destination in its +0x4E long. Its +0x1F byte of $0D picks
 * one of two offset pairs, the only branch in the setup.
 *
 * THE PHASE RUNS BACKWARDS: the working value is $20 less the
 * +0x57 count, less twice the particle number. Particles ahead
 * of the phase sit at the source, those past 8 are skipped, and
 * the rest interpolate. A SKIPPED particle still advances the
 * offset table by two, which is the easy thing to drop. */
/* `slot_table` IS THE ONE ROM TABLE THE TRAIL STILL REACHES THROUGH THE
 * CARTRIDGE, and it is sis_drivetab at $1F016: big-endian 32-bit record
 * addresses indexed by the class byte at +$58, so
 * `rd_be32(slot_table + cls * 4)` names the slot the trail runs toward.
 * That slot's own pub_x/pub_y pair is the destination proper, which puts
 * the target two indirections away.
 *
 * A BYTE CURSOR AND NOT A TYPED ARRAY, because there is no type that
 * works in both worlds. The entries are big-endian longs: on the board
 * they ARE pointers, on the host they are offsets to rebase through
 * SIS_AT, and host pointers are not even four bytes wide. rd_be32 over a
 * const uint8_t * is the only reading of them that is right on both
 * legs, so the cursor stays a cursor and SIS_AS_CONST turns the answer
 * into a record the moment it is read.
 *
 * IT WAS A ONE-MEMBER struct sis_trail_tables UNTIL THE SUBSTITUTION,
 * which is the point at which a context stops being free. That struct
 * held exactly this pointer and nothing else, so passing it cost the
 * shim the same push plus the routine a load to get through it; the
 * `tables` plural had been accurate when it also carried the offset
 * pairs, and those are sis_partoffs now. Collapsing it is the same move
 * rom3_13ade's note records, one member further along.
 *
 * A PARAMETER AND NOT SIS_AT($1F016) INSIDE THE ROUTINE, which is where
 * this one parts company with sis_ring_step. The ring's two tables
 * became our own compiled arrays and so could go; this one cannot
 * follow, because its entries are addresses the caller has to be able
 * to aim somewhere else. tests/test_particles.c passes an eight-byte
 * array of its own and stages one 512-byte slot, where reaching $1F016
 * through SIS_AT would oblige it to allocate 127 KB of image to hold a
 * single long. The shim pays one push for that. */
int sis_trail_step(struct sis_player_rec *rec, const uint8_t *slot_table);

#endif /* SIS_PARTICLES_H */
