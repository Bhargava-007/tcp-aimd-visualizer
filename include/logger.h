#ifndef LOGGER_H
#define LOGGER_H

#include <stdint.h>

/* Open CSV log at path, write header, and record monotonic start time. */
void logger_open(const char *path);

/* Append one CSV row with t_ms relative to logger_open(). Thread-safe. */
void logger_write(uint32_t flow_id, uint32_t cwnd, uint64_t cwnd_bytes,
                  uint32_t ssthresh, uint32_t rtt_us, uint32_t retrans,
                  const char *event);

/* Flush and close the CSV log file. */
void logger_close(void);

#endif /* LOGGER_H */
