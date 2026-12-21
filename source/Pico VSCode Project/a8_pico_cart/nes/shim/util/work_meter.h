// Upstream's per-line work meter (pico_shared util/work_meter.h): nothing measured here, the calls compile away
// (InfoNES.cpp defines the MARKER_* values it passes)
#ifndef __WORK_METER_H__
#define __WORK_METER_H__
#include <stdint.h>
namespace util {
inline void WorkMeterMark(uint16_t) {}
inline void WorkMeterReset() {}
}
#endif
