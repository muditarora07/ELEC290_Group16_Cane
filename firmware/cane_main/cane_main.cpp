// ELEC 290 Group 16 - smart walking cane
#include "Cane.h"

System system; //the current state of the system

uint64_t millis() { 
    static auto start = std::chrono::steady_clock::now(); //steady clock is monotonic (referenced from a set point in time)
    auto now = std::chrono::steady_clock::now(); //each subsequent call retrieves the now time
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count(); //returns the current timestamp relative to "start"
}

int setup() {
  printf("Cane Booting...");
  millis();
  system.state = INITIILIZATION;

  if(IMU_init() == 0) {
    printf("IMU Init Failed");
    return 0;
  }
}


int main_runtime() {
  if (setup() == 1) {
    system.state = EVALUATION_PERIOD;
    printf("Setup Successfull");
  } else {
    printf("Setup Failed");
    return 0; //system failed
  }

  int evaluation_timeout = EVALUATION_PERIOD_TIMEOUT;
  uint64_t evaluation_timeout_begin_timestamp = millis();

  while(system.state = EVALUATION_PERIOD) {
    IMU_retreive_data();

    if ((millis() - evaluation_timeout_begin_timestamp) > evaluation_timeout) {
      system.state = NORMAL_WALKING;
    }
      
    

  }

  while(1) {
    if(system.state == NORMAL_WALKING){
      stationary_Check();
      Fall_test();
    }
    else if(system.state == STATIONARY){
      stationary_Check();
    }
    else if (system.state == MID_FALL){
      check_impact();
    }
    else if (system.state == IMPACT){

    }
    else if (system.state == EMERGENCY){

    }
    else if (system.state == EMERGENCY_TIMEOUT){

    }
  }

}
