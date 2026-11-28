#pragma once

#include "StoredCodes.h"

struct EcuState {
    StoredCodes storedCodes;

    int rpm = 0;
    int speed = 0;
    int coolantTemp = 40;
    int engineLoad = 0;
    int throttlePosition = 0;
};
