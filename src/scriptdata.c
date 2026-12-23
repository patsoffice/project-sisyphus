/* The drive-record script content, carried as C.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * A WRAPPER, for the same reason src/romdata.c is one: the content is
 * Atari's level data and cannot live in the repo, so tools/scriptgen.py
 * writes it into atari-assets/ and this file is the committed half. It
 * exists so the generated half has exactly one compilation unit and
 * every target that needs the scripts lists one source.
 *
 * WHAT IS COMMITTED IS IN src/scriptdata.h: the nineteen instructions,
 * the six shapes, and the two struct layouts. That is our reading of
 * what $12896 interprets. What is generated is where each object
 * stands, how long it waits, and which level arms it.
 */
#include "scriptdata.h"

/* A .h, not a .c, and included exactly once: the same host link rules
 * tools/romdata.py works around. See tools/scriptgen.py. */
#include "../atari-assets/romdata_script.h"
