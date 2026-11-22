
#ifndef BUZZER_H
#define BUZZER_H

// Initialize the buzzer on GPIO17
bool Buzzer_init();

// Turn the buzzer ON
void Buzzer_on();

// Turn the buzzer OFF
void Buzzer_off();

// Release the GPIO resources
void Buzzer_cleanup();

#endif

