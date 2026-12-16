#ifndef PS2_PROFILE_H
#define PS2_PROFILE_H

#include "renderer.h"

#if P2E_PROFILE

enum { PROFILE_BUILD, PROFILE_READY, PROFILE_MEM, PROFILE_HEADERS };
void profile_log(unsigned slot, const char *format, ...) __attribute__((format(printf, 2, 3)));
enum { PROFILE_SAVE, PROFILE_LOAD, PROFILE_REPORT, PROFILE_GIF, PROFILE_FINISH, PROFILE_TIMERS };
void present_time(unsigned timer, uint64_t ticks);
void present_frame(unsigned frame, unsigned scene, uint64_t gap, int late,
                   unsigned dropped, const RenderStats *stats);
void present_print(void);
int present_write(int fd);
int profile_write_line(int fd, const char *line);
// Returns nonzero only on the frame that attempted a save.
int profile_pad(unsigned buttons);
int profile_notice(void); // +1 saved, -1 failed, 0 hidden
void profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                   uint64_t audio, uint64_t draw, const RenderStats *stats, int saving, unsigned dropped);
#else
#define profile_log(slot, ...) printf(__VA_ARGS__)
#endif

#endif
