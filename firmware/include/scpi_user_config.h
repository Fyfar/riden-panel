// Settings for the scpi-parser library. The texts of all standard errors would take 5 KB of RAM, so only those in use.
#pragma once
#define USE_FULL_ERROR_LIST 0
#define USE_USER_ERROR_LIST 1
#define USE_DEVICE_DEPENDENT_ERROR_INFORMATION 1
#define USE_MEMORY_ALLOCATION_FREE 1
#define USE_UNITS_TIME 1
#define USE_UNITS_POWER 0
#define USE_UNITS_FREQUENCY 0
#define LIST_OF_USER_ERRORS \
  X(SCPI_ERROR_SETTINGS_CONFLICT, -221, "Settings conflict") \
  X(SCPI_ERROR_HARDWARE_ERROR, -240, "Hardware error") \
  X(SCPI_ERROR_HARDWARE_MISSING, -241, "Hardware missing")
