/* The node's CAN peripheral, modelled: one transmit mailbox, one send taking
 * one tick, and a controller self-test that takes fifteen ticks and blocks the
 * mailbox while it runs. Both are used with the shared lock held, which is what
 * makes the lock a contended resource. */
#ifndef CAN_PERIPH_H
#define CAN_PERIPH_H

#include "FreeRTOS.h"

#define CAN_PERIPH_SELF_TEST_TICKS 15u
#define CAN_PERIPH_SEND_TICKS 1u

typedef struct {
    uint32_t id;
    uint8_t dlc;
    uint8_t data[8];
} can_frame_t;

typedef struct {
    uint32_t frames_sent;
    uint32_t self_tests;
    uint32_t send_ticks;
    can_frame_t last_frame;
    int online;
} can_periph_t;

void can_periph_init(can_periph_t *periph);

/* Caller must hold the CAN lock. Takes CAN_PERIPH_SEND_TICKS. */
int can_periph_send(can_periph_t *periph, const can_frame_t *frame);

/* Caller must hold the CAN lock. Takes CAN_PERIPH_SELF_TEST_TICKS and calls
 * tick_hook after every tick so the caller can watch its own priority. */
void can_periph_self_test(can_periph_t *periph, void (*tick_hook)(void *),
                          void *hook_ctx);

#endif /* CAN_PERIPH_H */
