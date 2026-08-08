#ifndef DATA_LOG_H
#define DATA_LOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void DataLog_Init(void);
void DataLog_WriteCsvHeader(void);
void DataLog_WriteSample(uint32_t time_ms,
                         const char *source,
                         uint8_t duty_percent,
                         uint32_t voltage_mv,
                         int32_t rpm_x10);

#ifdef __cplusplus
}
#endif

#endif
