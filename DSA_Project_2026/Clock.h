#pragma once

inline int& commandTick() {
    static int tick = 0;
    return tick;
}

inline int now() {
    return commandTick();
}

inline void advanceCommandTick() {
    ++commandTick();
}

inline void resetCommandTick() {
    commandTick() = 0;
}
