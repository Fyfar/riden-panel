#pragma once
#include "log.h"
extern const char VERSION[], IMAGE[];
void httpBegin(Supply &supply, Control &control, Log &log);
void httpLoop();    // answers waiting requests
bool httpWaiting();  // there are more of them
void httpRecord();  // adds the present reading to the history; call once a second
