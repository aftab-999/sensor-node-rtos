#include <string.h>

#include "can_periph.h"
#include "task.h"

void can_periph_init(can_periph_t *periph)
{
    memset(periph, 0, sizeof(*periph));
    periph->online = 1;
}

int can_periph_send(can_periph_t *periph, const can_frame_t *frame)
{
    if (!periph->online || frame == NULL) {
        return -1;
    }
    vTaskWork(CAN_PERIPH_SEND_TICKS);
    periph->last_frame = *frame;
    periph->frames_sent++;
    periph->send_ticks += CAN_PERIPH_SEND_TICKS;
    return 0;
}

void can_periph_self_test(can_periph_t *periph, void (*tick_hook)(void *),
                          void *hook_ctx)
{
    for (uint32_t i = 0; i < CAN_PERIPH_SELF_TEST_TICKS; i++) {
        /* The controller is busy, not the core: the holder waits a tick at a
         * time, which is what lets a pre-emption happen at all. */
        vTaskDelay(1u);
        if (tick_hook != NULL) {
            tick_hook(hook_ctx);
        }
    }
    periph->self_tests++;
}
