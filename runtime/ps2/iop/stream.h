#ifndef P2E_IOP_STREAM_H
#define P2E_IOP_STREAM_H

#include "audio_rpc.h"

int stream_init(void); // after sceSdInit; 0 on failure
void stream_abort_init(void); // before the RPC service starts only
void stream_set(const StreamRequest *request);
void stream_lock(int lock);
void stream_status(AudioStatus *status);

#endif
