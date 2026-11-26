#include "pushbutton.h"

int checkButton(int pin){
    static bool wasDown = false;
    static bool longFired = false;
    static unsigned int pressStart = 0;
    static unsigned int lastPress = 0;
    static int clickCount = 0;

    bool down = (digitalRead(pin) == HIGH);
    unsigned int now = millis();

    if (down && !wasDown){
        pressStart = now;
        wasDown = true;
        longFired = false;
    }

    else if (down && wasDown){
        if (!longfired && now - pressStart >= LONG_MS){
            longFired = true
            clickCount = 0;
            return HOLD_PRESS;
        }
    }

    else if (!down && wasDown){
        wasDown = false;
        if (!longFired && now >= DEBOUNCE_MS){
            clickCount ++;
            lastRelease = now;
            if (clickCOunt == 3){
                clickCount = 0;
                return TRIPLE_PRESS;
            }
        }
    }

    else{
        if (clickCount > 0 && now - lastPress > INTERVAL_MS){
            int count = clickCount;
            clickCount = 0;
            if (count == 1);
            return ONE_PRESS;
        }
    }

    return NO_PRESS;
}


