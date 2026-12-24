/* Where a frame's CPU time goes, in builds for measuring only (N2O_PROFILE; the console's: make HW=1 PROFILE=1).
 * n2o_prof(phase) ends what ran since the last call and books it under that phase. */
#ifndef N2O_PROF_H
#define N2O_PROF_H

typedef enum { N2O_PROF_OTHER, N2O_PROF_STEP, N2O_PROF_EVENTS, N2O_PROF_SOUND, N2O_PROF_SHIPS, N2O_PROF_OBJECTS, N2O_PROF_EFFECTS, N2O_PROF_WALLS,
               N2O_PROF_HUD, N2O_PROF_FLUSH, N2O_PROF_WAIT, N2O_PROF_RECORD, N2O_PROF_PHASES } n2o_prof_phase;
#ifdef N2O_PROFILE
void n2o_prof(n2o_prof_phase phase);            /* the target's */
#else
static inline void n2o_prof(n2o_prof_phase phase) { (void)phase; }
#endif

#endif
