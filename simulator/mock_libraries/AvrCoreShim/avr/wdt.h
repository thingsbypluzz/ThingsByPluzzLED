#ifndef SIM_AVR_WDT_H
#define SIM_AVR_WDT_H

// Host has no real watchdog timer. WDTO_4S's value is irrelevant here since
// wdt_enable() is a no-op that ignores it - it's only kept so firmware's
// wdt_enable(WATCHDOG_TIMEOUT) call compiles unchanged.
#define WDTO_4S 8

#ifdef __cplusplus
extern "C" {
#endif

// simHeartbeat() is called once per firmware loop() iteration, right after
// wdt_reset() - it's the only place in the firmware that unconditionally
// runs every pass regardless of menu/demo/diag state, so we piggyback the
// simulator's own per-iteration work (draining injected input events,
// throttling loop rate) onto it instead of adding a hook to the .ino itself.
void simHeartbeat(void);

static inline void wdt_disable(void) {}
static inline void wdt_enable(int) {}
static inline void wdt_reset(void) { simHeartbeat(); }

#ifdef __cplusplus
}
#endif

#endif
