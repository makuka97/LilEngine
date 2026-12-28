#ifndef SIM_H
#define SIM_H

#include <stdint.h>

typedef struct SimClock {
    double accumulator;
    double sim_time;
    uint64_t tick_count;
    float alpha;
} SimClock;

void SimInit(SimClock *clock);
int SimAdvance(SimClock *clock, double frame_dt);

#endif // SIM_H
