#include <lk/memu.h>

/* Android input events are unavailable after its kernel exits. Stock corot
 * maps volume-down through kp@1c00e000, but power/volume-up through MT6363
 * PMIC keys over SPMI. The bare-metal transport and inherited keypad state
 * still need verification; do not guess registers or reuse /dev/input. */
int lk_device_memu_input_init(void) { return -2; }
enum lk_memu_key lk_device_memu_poll(void) { return LK_MEMU_NONE; }
