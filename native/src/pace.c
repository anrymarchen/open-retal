#include "pace.h"

#include <math.h>
#include <stdbool.h>

double pace_step(Pace *p, double ms, double refresh) {
  if (!(refresh > 0)) return ms;
  if (p->usual <= 0) p->usual = ms;
  p->usual += (fmin(ms, 3 * refresh) - p->usual) * 0.05; // one long wait says nothing about the usual ones
  const bool steady = fabs(p->usual / refresh - 1) < 0.15 && ms < 6 * refresh;
  p->owed += ms;
  if (!steady) { // the time as measured, and what was still owed
    const double all = fmax(0, p->owed);
    p->owed -= all;
    return all;
  }
  // One picture late may be early the next time, or the screen really missed one: that is made up over the next second, 3 %
  // faster, which nobody sees. More than that at once.
  const double whole = refresh * fmax(1, floor(p->owed / refresh - 0.88));
  p->owed -= whole;
  const double little = fmax(-0.03, fmin(0.03, p->owed / refresh * 0.03)) * refresh;
  p->owed -= little;
  return whole + little;
}
