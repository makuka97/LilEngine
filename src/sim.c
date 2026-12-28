#include "sim.h"
#include "config.h"

void SimInit(SimClock *clock) {
    clock->accumulator = 0.0;
    clock->sim_time = 0.0;
    clock->tick_count = 0;
    clock->alpha = 0.0f;
}

int SimAdvance(SimClock *clock, double frame_dt) {
    if (frame_dt < 0.0) {
        frame_dt = 0.0;
    } else if (frame_dt > MAX_FRAME_DT) {
        frame_dt = MAX_FRAME_DT;
    }

    clock->accumulator += frame_dt;

    int ticks_executed = 0;
    while (clock->accumulator >= SIM_DT) {
        clock->accumulator -= SIM_DT;
        clock->sim_time += SIM_DT;
        clock->tick_count++;
        ticks_executed++;
    }

    clock->alpha = (float)(clock->accumulator / SIM_DT);
    return ticks_executed;
}
