#pragma once

inline int& commandTick() {// stores the current tick of the system
    static int tick = 0;
    return tick;
}

inline int now() {// returns the current tick value
    return commandTick();
}

inline void advanceCommandTick() {
    ++commandTick();
}

inline void resetCommandTick() {// resets the tick back to zero
    commandTick() = 0;
}
