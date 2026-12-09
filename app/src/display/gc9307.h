#ifndef AD1X_GC9307_H
#define AD1X_GC9307_H

int gc9307_init(void);
int gc9307_begin_frame(void);
int gc9307_begin_rect(unsigned x, unsigned y, unsigned width, unsigned height);
int gc9307_end_frame(void);

#endif
