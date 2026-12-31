#pragma once
// Register values as decimals. Without floating point, which this chip does in software and the page asks twice a second.
#define X100(x) (unsigned long)(x) / 100, (unsigned long)(x) % 100
#define X1000(x) (unsigned long)(x) / 1000, (unsigned long)(x) % 1000
#define F100 "%lu.%02lu"
#define F1000 "%lu.%03lu"
