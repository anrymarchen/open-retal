#ifndef ORT_SCALE_H
#define ORT_SCALE_H

enum { PICTURE_W = 320, PICTURE_H = 200 };

// Where the original picture goes in a window, in real screen pixels.
typedef struct { int x, y, w, h, sx, sy; } Placement;

// Whole-number scaling, centred. The original's pixels are 1.2 times as tall as wide; from four
// screen pixels a row the nearest whole-number shape is kept (4x5 on Full HD, 3x4 below it).
// Smaller windows get square pixels.
Placement place_picture(int window_w, int window_h);

#endif
