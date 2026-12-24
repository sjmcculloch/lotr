/****************************************************************************

    hdload.h
    the HD pack's pictures, read ahead by a thread, for hd.c and hdprops.c


    Lord of the Rings game engine

    This code is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

*****************************************************************************/

/*
  The HD pack's pictures, read ahead by a thread of their own, so that
  walking does not stop for the ground and the trees that come into view.

  hd.c and hdprops.c ask for the pictures just beyond the window's edge in
  every frame and get them when they are drawn. A picture nobody asked for
  is read then and there, as without the thread. Only files are read and
  pixels made here: textures belong to the renderer's thread.
*/
#ifndef _HDLOAD_H
#define _HDLOAD_H

/* what is done to a picture's pixels (RGBA) after reading, or NULL */
typedef void (*HdLoadWork)(unsigned char *data, int w, int h);

/* a new frame: pictures no longer asked for may go */
extern void hdload_frame(void);

/* read path soon; asked again each frame while it is wanted */
extern void hdload_ask(const char *path, HdLoadWork work);

/* the pixels of path, NULL if it cannot be read (stbi_failure_reason());
   free with stbi_image_free() */
extern unsigned char *hdload_get(const char *path, HdLoadWork work, int *w,
                                 int *h);

/* forget everything and end the thread */
extern void hdload_flush(void);

#endif
