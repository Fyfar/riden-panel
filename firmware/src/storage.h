#pragma once
#include "control.h"
void loadSaved(Saved &out);  // leaves the defaults when nothing valid is stored
void storeSaved(const Saved &s);
