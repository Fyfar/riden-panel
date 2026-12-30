#pragma once
#include "control.h"
extern const char VERSION[], IMAGE[];
void httpBegin(Supply &supply, Control &control);
void httpLoop();    // answers waiting requests
void httpRecord();  // adds the present reading to the history; call once a second
