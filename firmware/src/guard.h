// Who gets a place when many ask at once. Every request takes 3 to 4 KB, and a board without memory restarts, which ends the output.
#pragma once
#include <stdint.h>

enum Ask { ASK_LONG, ASK_SHORT, ASK_OFF };

// Short: commands, and the state that an open page asks for. Long: the page, the history, a log.
// longs and all: requests under way
inline bool admitted(Ask ask, long longs, long all, uint32_t heap) {
  if (ask == ASK_OFF) return true;
  return heap >= 6000 && all < 3 && (ask != ASK_LONG || longs < 2);  // one place is left for the short ones while a chart or log loads
}
