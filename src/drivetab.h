/* $12D6E, the scan over sis_drivetab. See src/drivetab.c for why it is
 * not in drive.c beside the three ports that call it. */

#ifndef SIS_DRIVETAB_H
#define SIS_DRIVETAB_H

struct sis_drive_rec;

struct sis_drive_rec *sis_freescan(void);

#endif
