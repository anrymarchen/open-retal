#ifndef ORT_PACE_H
#define ORT_PACE_H

// How far the game moves on for each picture. The graphics driver sometimes gives the program back a few ms late and the next
// time as much too early, while the screen has shown every picture in time. Moving by the time measured, 28 ms and then 6
// instead of 17 and 17, is seen as a jerk. So while the pictures keep step with the screen, the game moves by whole refreshes
// of it, and what that is off by is made up unseen. No pace is kept without vertical sync, or when the screen is too fast.
typedef struct { double usual, owed; } Pace; // all zeros to begin

// ms: measured since the last picture; refresh: ms between two of the screen's, 0 when not known. Returns the ms to move on.
double pace_step(Pace *p, double ms, double refresh);

#endif
