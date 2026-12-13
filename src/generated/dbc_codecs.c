/* AUTO-GENERATED FILE - DO NOT EDIT.
 * Generated from dbc/vehicle.dbc by tools/dbcgen.py.
 */
#include <string.h>

#include "dbc_codecs.h"

/* Intel (little-endian) bit packing: bit 0 is the least significant
 * bit of byte 0, and the signal runs upward through the frame. */
static void set_bits(uint8_t *data, uint16_t start, uint16_t length, uint32_t value)
{
    for (uint16_t i = 0; i < length; i++) {
        uint16_t bit = (uint16_t)(start + i);
        uint8_t mask = (uint8_t)(1u << (bit % 8u));
        if ((value >> i) & 1u) {
            data[bit / 8u] |= mask;
        } else {
            data[bit / 8u] &= (uint8_t)~mask;
        }
    }
}

static uint32_t get_bits(const uint8_t *data, uint16_t start, uint16_t length)
{
    uint32_t value = 0u;
    for (uint16_t i = 0; i < length; i++) {
        uint16_t bit = (uint16_t)(start + i);
        if (data[bit / 8u] & (uint8_t)(1u << (bit % 8u))) {
            value |= (uint32_t)1u << i;
        }
    }
    return value;
}

static uint32_t raw_from_physical(float physical, float factor, float offset,
                                   uint16_t length)
{
    float raw = (physical - offset) / factor;
    float maximum = (length >= 32) ? 4294967295.0f
                                   : (float)(((uint32_t)1u << length) - 1u);
    if (raw < 0.0f) {
        raw = 0.0f;
    }
    if (raw > maximum) {
        raw = maximum;
    }
    return (uint32_t)(raw + 0.5f);
}

uint8_t dbc_engine_status_pack(uint8_t *data, const engine_status_t *msg)
{
    memset(data, 0, DBC_ENGINE_STATUS_DLC);
    set_bits(data, 0u, 16u, raw_from_physical(msg->engine_speed, 0.25f, 0.0f, 16u));
    set_bits(data, 16u, 8u, raw_from_physical(msg->coolant_temp, 1.0f, -40.0f, 8u));
    set_bits(data, 24u, 8u, raw_from_physical(msg->throttle_pos, 0.4f, 0.0f, 8u));
    return DBC_ENGINE_STATUS_DLC;
}

int dbc_engine_status_unpack(engine_status_t *msg, const uint8_t *data, uint8_t dlc)
{
    if (msg == NULL || data == NULL || dlc != DBC_ENGINE_STATUS_DLC) {
        return -1;
    }
    msg->engine_speed = (float)get_bits(data, 0u, 16u) * 0.25f + 0.0f;
    msg->coolant_temp = (float)get_bits(data, 16u, 8u) * 1.0f + -40.0f;
    msg->throttle_pos = (float)get_bits(data, 24u, 8u) * 0.4f + 0.0f;
    return 0;
}

uint8_t dbc_body_status_pack(uint8_t *data, const body_status_t *msg)
{
    memset(data, 0, DBC_BODY_STATUS_DLC);
    set_bits(data, 0u, 1u, raw_from_physical(msg->door_fl, 1.0f, 0.0f, 1u));
    set_bits(data, 1u, 1u, raw_from_physical(msg->door_fr, 1.0f, 0.0f, 1u));
    set_bits(data, 2u, 1u, raw_from_physical(msg->door_rl, 1.0f, 0.0f, 1u));
    set_bits(data, 3u, 1u, raw_from_physical(msg->door_rr, 1.0f, 0.0f, 1u));
    set_bits(data, 4u, 1u, raw_from_physical(msg->headlights, 1.0f, 0.0f, 1u));
    set_bits(data, 5u, 1u, raw_from_physical(msg->turn_indicator, 1.0f, 0.0f, 1u));
    set_bits(data, 6u, 1u, raw_from_physical(msg->seatbelt_buckled, 1.0f, 0.0f, 1u));
    return DBC_BODY_STATUS_DLC;
}

int dbc_body_status_unpack(body_status_t *msg, const uint8_t *data, uint8_t dlc)
{
    if (msg == NULL || data == NULL || dlc != DBC_BODY_STATUS_DLC) {
        return -1;
    }
    msg->door_fl = (float)get_bits(data, 0u, 1u) * 1.0f + 0.0f;
    msg->door_fr = (float)get_bits(data, 1u, 1u) * 1.0f + 0.0f;
    msg->door_rl = (float)get_bits(data, 2u, 1u) * 1.0f + 0.0f;
    msg->door_rr = (float)get_bits(data, 3u, 1u) * 1.0f + 0.0f;
    msg->headlights = (float)get_bits(data, 4u, 1u) * 1.0f + 0.0f;
    msg->turn_indicator = (float)get_bits(data, 5u, 1u) * 1.0f + 0.0f;
    msg->seatbelt_buckled = (float)get_bits(data, 6u, 1u) * 1.0f + 0.0f;
    return 0;
}

uint8_t dbc_dashboard_status_pack(uint8_t *data, const dashboard_status_t *msg)
{
    memset(data, 0, DBC_DASHBOARD_STATUS_DLC);
    set_bits(data, 0u, 1u, raw_from_physical(msg->warning_lamp, 1.0f, 0.0f, 1u));
    set_bits(data, 1u, 3u, raw_from_physical(msg->fault_code, 1.0f, 0.0f, 3u));
    return DBC_DASHBOARD_STATUS_DLC;
}

int dbc_dashboard_status_unpack(dashboard_status_t *msg, const uint8_t *data, uint8_t dlc)
{
    if (msg == NULL || data == NULL || dlc != DBC_DASHBOARD_STATUS_DLC) {
        return -1;
    }
    msg->warning_lamp = (float)get_bits(data, 0u, 1u) * 1.0f + 0.0f;
    msg->fault_code = (float)get_bits(data, 1u, 3u) * 1.0f + 0.0f;
    return 0;
}

const dbc_message_meta_t dbc_messages[] = {
    { "ENGINE_STATUS", 0x100u, 8u, 3u, "ENGINE" },
    { "BODY_STATUS", 0x200u, 2u, 7u, "BODY" },
    { "DASHBOARD_STATUS", 0x300u, 1u, 2u, "DASHBOARD" },
};
const size_t dbc_message_count = sizeof(dbc_messages) / sizeof(dbc_messages[0]);

const dbc_signal_meta_t dbc_signals[] = {
    { "ENGINE_STATUS", "ENGINE_SPEED", 0u, 16u, 0.25f, 0.0f, "rpm" },
    { "ENGINE_STATUS", "COOLANT_TEMP", 16u, 8u, 1.0f, -40.0f, "degC" },
    { "ENGINE_STATUS", "THROTTLE_POS", 24u, 8u, 0.4f, 0.0f, "%" },
    { "BODY_STATUS", "DOOR_FL", 0u, 1u, 1.0f, 0.0f, "" },
    { "BODY_STATUS", "DOOR_FR", 1u, 1u, 1.0f, 0.0f, "" },
    { "BODY_STATUS", "DOOR_RL", 2u, 1u, 1.0f, 0.0f, "" },
    { "BODY_STATUS", "DOOR_RR", 3u, 1u, 1.0f, 0.0f, "" },
    { "BODY_STATUS", "HEADLIGHTS", 4u, 1u, 1.0f, 0.0f, "" },
    { "BODY_STATUS", "TURN_INDICATOR", 5u, 1u, 1.0f, 0.0f, "" },
    { "BODY_STATUS", "SEATBELT_BUCKLED", 6u, 1u, 1.0f, 0.0f, "" },
    { "DASHBOARD_STATUS", "WARNING_LAMP", 0u, 1u, 1.0f, 0.0f, "" },
    { "DASHBOARD_STATUS", "FAULT_CODE", 1u, 3u, 1.0f, 0.0f, "" },
};
const size_t dbc_signal_count = sizeof(dbc_signals) / sizeof(dbc_signals[0]);
