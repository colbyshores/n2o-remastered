/* Unattended runs on the hardware appliance (AGENTS.md 11.4). */
#ifndef N2O_HW_LOOP_H
#define N2O_HW_LOOP_H

/* Asks Luma's loader to start the appliance's netload stub after this program, so the next build can
 * be pushed. Call it last, then return from main normally: the exit is the hand-over. Never use an
 * application jump, which hangs an Old 3DS. Does nothing on a console without that loader. */
void n2o_hw_return_to_stub(void);

#endif
