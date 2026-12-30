#pragma once
#include "scpi.h"
const uint16_t SCPI_PORT = 5025;
void portLoop(Supply &supply, Control &control);  // SCPI over TCP while control.saved.scpiPort allows it
