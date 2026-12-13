#!/usr/bin/env python3
"""Generate C codecs from a DBC file.

The DBC file is the single source of truth: message identifiers, data lengths,
signal bit positions, scaling and offsets all come from it, and the generated
codecs are what the firmware and the tests use. Nothing in the C sources hard
codes a bit position.

Usage:
  tools/dbcgen.py dbc/vehicle.dbc --h include/dbc_codecs.h --c src/generated/dbc_codecs.c
  tools/dbcgen.py dbc/vehicle.dbc --h /tmp/x.h --c /tmp/x.c     (drift check)
"""
import argparse
import re
import sys

BO_RE = re.compile(r'^BO_\s+(\d+)\s+(\w+)\s*:\s*(\d+)\s+(\w+)')
SG_RE = re.compile(
    r'^SG_\s+(\w+)\s*:\s*(\d+)\|(\d+)@([01])([+-])\s*'
    r'\(([-0-9.eE+]+)\s*,\s*([-0-9.eE+]+)\)\s*'
    r'\[([-0-9.eE+]*)\|([-0-9.eE+]*)\]\s*"([^"]*)"')


def parse(path):
    messages = []
    current = None
    with open(path, encoding='utf-8') as handle:
        for line in handle:
            line = line.strip()
            match = BO_RE.match(line)
            if match:
                current = {
                    'id': int(match.group(1)),
                    'name': match.group(2),
                    'dlc': int(match.group(3)),
                    'sender': match.group(4),
                    'signals': [],
                }
                messages.append(current)
                continue
            match = SG_RE.match(line)
            if match and current is not None:
                if match.group(4) != '1' or match.group(5) != '+':
                    raise SystemExit('unsupported signal layout: %s' % line)
                current['signals'].append({
                    'name': match.group(1),
                    'start': int(match.group(2)),
                    'length': int(match.group(3)),
                    'factor': float(match.group(6)),
                    'offset': float(match.group(7)),
                    'unit': match.group(10),
                })
    if not messages:
        raise SystemExit('no messages found in %s' % path)
    for message in messages:
        if not message['signals']:
            raise SystemExit('message %s has no signals' % message['name'])
        if message['dlc'] > 8:
            raise SystemExit('message %s is longer than 8 bytes' % message['name'])
        for signal in message['signals']:
            if signal['start'] + signal['length'] > message['dlc'] * 8:
                raise SystemExit('signal %s runs past the end of %s'
                                 % (signal['name'], message['name']))
            if signal['length'] > 32:
                raise SystemExit('signal %s is wider than 32 bits' % signal['name'])
    return messages


def cf(value):
    """C float literal: %g alone turns 1.0 into "1", which is not a float."""
    text = ('%g' % value)
    if ('.' not in text) and ('e' not in text) and ('E' not in text):
        text += '.0'
    return text


def header(messages, source):
    out = []
    out.append('/* AUTO-GENERATED FILE - DO NOT EDIT.')
    out.append(' * Generated from %s by tools/dbcgen.py.' % source)
    out.append(' * The DBC file is the single source of truth for identifiers, lengths,')
    out.append(' * bit positions, scaling and offsets. Regenerate with: make codegen')
    out.append(' */')
    out.append('#ifndef DBC_CODECS_H')
    out.append('#define DBC_CODECS_H')
    out.append('')
    out.append('#include <stddef.h>')
    out.append('#include <stdint.h>')
    out.append('')
    for message in messages:
        macro = message['name'].upper()
        out.append('#define DBC_%s_ID 0x%03Xu' % (macro, message['id']))
        out.append('#define DBC_%s_DLC %du' % (macro, message['dlc']))
        out.append('#define DBC_%s_SIGNALS %du' % (macro, len(message['signals'])))
        out.append('')
        out.append('typedef struct {')
        for signal in message['signals']:
            out.append('    float %s;%s/* %s, %g bit, factor %g, offset %g */'
                       % (signal['name'].lower(), ' ' * max(1, 24 - len(signal['name'].lower())),
                          signal['unit'] or 'no unit', signal['length'],
                          signal['factor'], signal['offset']))
        out.append('} %s_t;' % message['name'].lower())
        out.append('')
        out.append('uint8_t dbc_%s_pack(uint8_t *data, const %s_t *msg);'
                   % (message['name'].lower(), message['name'].lower()))
        out.append('int dbc_%s_unpack(%s_t *msg, const uint8_t *data, uint8_t dlc);'
                   % (message['name'].lower(), message['name'].lower()))
        out.append('')
    out.append('typedef struct {')
    out.append('    const char *message;')
    out.append('    const char *signal;')
    out.append('    uint16_t start;')
    out.append('    uint16_t length;')
    out.append('    float factor;')
    out.append('    float offset;')
    out.append('    const char *unit;')
    out.append('} dbc_signal_meta_t;')
    out.append('')
    out.append('typedef struct {')
    out.append('    const char *name;')
    out.append('    uint32_t id;')
    out.append('    uint8_t dlc;')
    out.append('    uint8_t signal_count;')
    out.append('    const char *sender;')
    out.append('} dbc_message_meta_t;')
    out.append('')
    out.append('extern const dbc_message_meta_t dbc_messages[];')
    out.append('extern const size_t dbc_message_count;')
    out.append('extern const dbc_signal_meta_t dbc_signals[];')
    out.append('extern const size_t dbc_signal_count;')
    out.append('')
    out.append('#endif /* DBC_CODECS_H */')
    return '\n'.join(out) + '\n'


def source_file(messages, source):
    out = []
    out.append('/* AUTO-GENERATED FILE - DO NOT EDIT.')
    out.append(' * Generated from %s by tools/dbcgen.py.' % source)
    out.append(' */')
    out.append('#include <string.h>')
    out.append('')
    out.append('#include "dbc_codecs.h"')
    out.append('')
    out.append('/* Intel (little-endian) bit packing: bit 0 is the least significant')
    out.append(' * bit of byte 0, and the signal runs upward through the frame. */')
    out.append('static void set_bits(uint8_t *data, uint16_t start, uint16_t length, uint32_t value)')
    out.append('{')
    out.append('    for (uint16_t i = 0; i < length; i++) {')
    out.append('        uint16_t bit = (uint16_t)(start + i);')
    out.append('        uint8_t mask = (uint8_t)(1u << (bit % 8u));')
    out.append('        if ((value >> i) & 1u) {')
    out.append('            data[bit / 8u] |= mask;')
    out.append('        } else {')
    out.append('            data[bit / 8u] &= (uint8_t)~mask;')
    out.append('        }')
    out.append('    }')
    out.append('}')
    out.append('')
    out.append('static uint32_t get_bits(const uint8_t *data, uint16_t start, uint16_t length)')
    out.append('{')
    out.append('    uint32_t value = 0u;')
    out.append('    for (uint16_t i = 0; i < length; i++) {')
    out.append('        uint16_t bit = (uint16_t)(start + i);')
    out.append('        if (data[bit / 8u] & (uint8_t)(1u << (bit % 8u))) {')
    out.append('            value |= (uint32_t)1u << i;')
    out.append('        }')
    out.append('    }')
    out.append('    return value;')
    out.append('}')
    out.append('')
    out.append('static uint32_t raw_from_physical(float physical, float factor, float offset,')
    out.append('                                   uint16_t length)')
    out.append('{')
    out.append('    float raw = (physical - offset) / factor;')
    out.append('    float maximum = (length >= 32) ? 4294967295.0f')
    out.append('                                   : (float)(((uint32_t)1u << length) - 1u);')
    out.append('    if (raw < 0.0f) {')
    out.append('        raw = 0.0f;')
    out.append('    }')
    out.append('    if (raw > maximum) {')
    out.append('        raw = maximum;')
    out.append('    }')
    out.append('    return (uint32_t)(raw + 0.5f);')
    out.append('}')
    out.append('')
    for message in messages:
        lower = message['name'].lower()
        out.append('uint8_t dbc_%s_pack(uint8_t *data, const %s_t *msg)' % (lower, lower))
        out.append('{')
        out.append('    memset(data, 0, DBC_%s_DLC);' % message['name'].upper())
        for signal in message['signals']:
            out.append('    set_bits(data, %du, %du, raw_from_physical(msg->%s, %sf, %sf, %du));'
                       % (signal['start'], signal['length'], signal['name'].lower(),
                          cf(signal['factor']), cf(signal['offset']), signal['length']))
        out.append('    return DBC_%s_DLC;' % message['name'].upper())
        out.append('}')
        out.append('')
        out.append('int dbc_%s_unpack(%s_t *msg, const uint8_t *data, uint8_t dlc)' % (lower, lower))
        out.append('{')
        out.append('    if (msg == NULL || data == NULL || dlc != DBC_%s_DLC) {'
                   % message['name'].upper())
        out.append('        return -1;')
        out.append('    }')
        for signal in message['signals']:
            out.append('    msg->%s = (float)get_bits(data, %du, %du) * %sf + %sf;'
                       % (signal['name'].lower(), signal['start'], signal['length'],
                          cf(signal['factor']), cf(signal['offset'])))
        out.append('    return 0;')
        out.append('}')
        out.append('')
    out.append('const dbc_message_meta_t dbc_messages[] = {')
    for message in messages:
        out.append('    { "%s", 0x%03Xu, %du, %du, "%s" },'
                   % (message['name'], message['id'], message['dlc'],
                      len(message['signals']), message['sender']))
    out.append('};')
    out.append('const size_t dbc_message_count = sizeof(dbc_messages) / sizeof(dbc_messages[0]);')
    out.append('')
    out.append('const dbc_signal_meta_t dbc_signals[] = {')
    for message in messages:
        for signal in message['signals']:
            out.append('    { "%s", "%s", %du, %du, %sf, %sf, "%s" },'
                       % (message['name'], signal['name'], signal['start'],
                          signal['length'], cf(signal['factor']), cf(signal['offset']),
                          signal['unit']))
    out.append('};')
    out.append('const size_t dbc_signal_count = sizeof(dbc_signals) / sizeof(dbc_signals[0]);')
    return '\n'.join(out) + '\n'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('dbc')
    parser.add_argument('--h', required=True)
    parser.add_argument('--c', required=True)
    args = parser.parse_args()
    messages = parse(args.dbc)
    with open(args.h, 'w', encoding='utf-8') as handle:
        handle.write(header(messages, args.dbc))
    with open(args.c, 'w', encoding='utf-8') as handle:
        handle.write(source_file(messages, args.dbc))
    total = sum(len(m['signals']) for m in messages)
    print('%s: %d messages, %d signals -> %s, %s'
          % (args.dbc, len(messages), total, args.h, args.c))


if __name__ == '__main__':
    main()
