#ifndef IMPACT_SWITCH_H
#define IMPACT_SWITCH_H

#include <stdint.h>
#include "Cane.h"   // for System and system_state

extern System system;


// call once per loop while the state is MID_FALL
void check_impact();

#endif  // IMPACT_SWITCH_H