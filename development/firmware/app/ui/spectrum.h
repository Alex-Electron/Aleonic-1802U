/* The spectrum page. Drawing only: it gets the columns and the waterfall, knows nothing about the radio. Host pictures: test/spectrum_test.py */
#ifndef SPECTRUM_H
#define SPECTRUM_H
#include "pages.h"
#include "../mod/view.h"
enum { SPEC_BOTH,SPEC_GRAPH,SPEC_FALL,SPEC_VIEWS };    /* graph over waterfall; large graph with grid lines; large waterfall */
typedef struct {
    Head h;
    uint32_t hz;                                       /* at the cursor */
    int16_t dbm;                                       /* there, NO_LEVEL = none */
    const char *note;                                  /* second line at the right: the threshold */
    Pair foot; const char *name;                       /* limits of the window; between them the channel at the cursor */
    const View *v;
    const uint8_t *fall; uint8_t fall_rows,fall_top;   /* rows of 160 bytes, 64 rows of relative SDR palette indices; fall_top: the newest */
    int16_t threshold;                                 /* 0.1 dBm */
    int16_t mark,cursor;                               /* columns: the frequency the page was opened on, the cursor; -1 = outside */
    uint8_t view;
} SpecView;
int pmr_axis(const SpecView*);
void page_spectrum(const SpecView*);
#endif
