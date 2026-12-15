#ifndef P2E_NET_DIAGNOSTIC_H
#define P2E_NET_DIAGNOSTIC_H

void netprobe_step(const char *step);
int netprobe_result(const char *step, int ok, int code);
int netprobe_sample(const char *step, unsigned serial);
int netprobe_run(void);

#endif
