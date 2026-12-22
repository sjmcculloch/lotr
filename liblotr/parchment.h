/****************************************************************************

    parchment.h
    messages and menus on a sheet of parchment


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

#ifndef _PARCHMENT_H
#define _PARCHMENT_H

/*
  Setting `scrolls` = original|parchment. With parchment, draw_scroll()
  hands its text over instead of drawing it into the 320x200 screen, and
  the sheet is shown through overlay.c with every frame until
  parchment_clear(): the letters are the menu font's, smoothed, each as
  wide as it is, so nobody else knows where they are but this file.
*/
extern int parchment_enabled;

#define PARCHMENT_COLS 40
#define PARCHMENT_ROWS 28

#define PARCHMENT_CORNER 0      /* bottom right, as wide as the columns */
#define PARCHMENT_FLOAT  1      /* round the scroll's place, as wide as the
                                   text */
#define PARCHMENT_CENTRE 2      /* that, and every line in the middle */

/* shows a sheet: a scroll of `width` columns at x, y (its place on the
   original screen; not used for the corner). tabs: columns of a table
   (0 ends them), used by lines with a blank second character; or NULL.
   Returns 0 if it is too big: draw the original scroll */
extern int parchment_show(int kind, int x, int y, int width, int rows,
                          const char *text[], const int *tabs);

/* the next sheet is somebody's words, or about them: their portrait is
   shown at its left edge */
extern void parchment_face(int id);

/* of the last sheet shown, in screen pixels: all of it; one row; the left
   edge of each character of a row (and the end of the last) */
extern void parchment_area(int *x, int *y, int *w, int *h);
extern void parchment_row(int row, int *x, int *y, int *w, int *h);
extern void parchment_letters(int row, int *xs);

/* is it the row of choices at the foot, each on a plate of its own? The
   letters' edges are the plates' then */
extern int parchment_plates(int row);

/* the screen was drawn from scratch: no sheets */
extern void parchment_clear(void);

/* lists the sheets for overlay.c */
extern void parchment_draw(void);

/* an empty sheet of any size, in screen pixels (the fight screen's) */
extern void parchment_paper(float x, float y, float w, float h);

/* the plate a choice stands on; lit: under the pointer */
extern void parchment_plate(float x, float y, float w, float h, int lit);

extern void parchment_close(void);

#endif /* _PARCHMENT_H */
