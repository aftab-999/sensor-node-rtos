/* AUTO-GENERATED FILE - DO NOT EDIT.
 * Generated from dbc/vehicle.dbc by tools/dbcgen.py.
 * The DBC file is the single source of truth for identifiers, lengths,
 * bit positions, scaling and offsets. Regenerate with: make codegen
 */
#ifndef DBC_CODECS_H
#define DBC_CODECS_H

#include <stddef.h>
#include <stdint.h>

#define DBC_ENGINE_STATUS_ID 0x100u
#define DBC_ENGINE_STATUS_DLC 8u
#define DBC_ENGINE_STATUS_SIGNALS 3u

typedef struct {
    float engine_speed;            /* rpm, 16 bit, factor 0.25, offset 0 */
    float coolant_temp;            /* degC, 8 bit, factor 1, offset -40 */
    float throttle_pos;            /* %, 8 bit, factor 0.4, offset 0 */
} engine_status_t;

uint8_t dbc_engine_status_pack(uint8_t *data, const engine_status_t *msg);
int dbc_engine_status_unpack(engine_status_t *msg, const uint8_t *data, uint8_t dlc);

#define DBC_BODY_STATUS_ID 0x200u
#define DBC_BODY_STATUS_DLC 2u
#define DBC_BODY_STATUS_SIGNALS 7u

typedef struct {
    float door_fl;                 /* no unit, 1 bit, factor 1, offset 0 */
    float door_fr;                 /* no unit, 1 bit, factor 1, offset 0 */
    float door_rl;                 /* no unit, 1 bit, factor 1, offset 0 */
    float door_rr;                 /* no unit, 1 bit, factor 1, offset 0 */
    float headlights;              /* no unit, 1 bit, factor 1, offset 0 */
    float turn_indicator;          /* no unit, 1 bit, factor 1, offset 0 */
    float seatbelt_buckled;        /* no unit, 1 bit, factor 1, offset 0 */
} body_status_t;

uint8_t dbc_body_status_pack(uint8_t *data, const body_status_t *msg);
int dbc_body_status_unpack(body_status_t *msg, const uint8_t *data, uint8_t dlc);

#define DBC_DASHBOARD_STATUS_ID 0x300u
#define DBC_DASHBOARD_STATUS_DLC 1u
#define DBC_DASHBOARD_STATUS_SIGNALS 2u

typedef struct {
    float warning_lamp;            /* no unit, 1 bit, factor 1, offset 0 */
    float fault_code;              /* no unit, 3 bit, factor 1, offset 0 */
} dashboard_status_t;

uint8_t dbc_dashboard_status_pack(uint8_t *data, const dashboard_status_t *msg);
int dbc_dashboard_status_unpack(dashboard_status_t *msg, const uint8_t *data, uint8_t dlc);

typedef struct {
    const char *message;
    const char *signal;
    uint16_t start;
    uint16_t length;
    float factor;
    float offset;
    const char *unit;
} dbc_signal_meta_t;

typedef struct {
    const char *name;
    uint32_t id;
    uint8_t dlc;
    uint8_t signal_count;
    const char *sender;
} dbc_message_meta_t;

extern const dbc_message_meta_t dbc_messages[];
extern const size_t dbc_message_count;
extern const dbc_signal_meta_t dbc_signals[];
extern const size_t dbc_signal_count;

#endif /* DBC_CODECS_H */
