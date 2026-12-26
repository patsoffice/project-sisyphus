/* $12896: the drive records' script interpreter.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SIS_SCRIPT_H
#define SIS_SCRIPT_H

#include <stdint.h>

#include "mobrec.h"

/* ONE ARGUMENT AND NO ANSWER. $13A7C pushes the record and $13A84 pops
 * eight bytes for this and the sound push together; D0 holds whatever
 * the last arm left in it and every one of the eight callers drops it.
 */
void sis_script_run(struct sis_drive_rec *rec);

#endif /* SIS_SCRIPT_H */
