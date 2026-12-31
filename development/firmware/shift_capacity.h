#ifndef ALEONIC_SHIFT_CAPACITY
#define ALEONIC_SHIFT_CAPACITY
/* Select consistently across the UI and recorder. One block is 15 ms. */
#ifndef RL_SHIFT_SECONDS
#define RL_SHIFT_SECONDS 4
#endif
#if RL_SHIFT_SECONDS != 4 && RL_SHIFT_SECONDS != 8
#error "Unsupported Time Shift capacity"
#endif
enum { TS_LIMIT = RL_SHIFT_SECONDS * 1000 / 15 };
#endif
