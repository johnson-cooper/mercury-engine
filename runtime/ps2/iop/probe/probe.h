#ifndef P2E_PROBE_H
#define P2E_PROBE_H

enum { PROBE_RPC = 0x50324d45 };
typedef struct {
    unsigned total, largest, reserved[2];
} ProbeReply;

#endif
