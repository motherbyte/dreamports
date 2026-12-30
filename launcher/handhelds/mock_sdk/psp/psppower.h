/* SPDX-License-Identifier: MIT */
#ifndef DP_MOCK_PSP_POWER_H
#define DP_MOCK_PSP_POWER_H
#include "dp_mock_handheld.h"
static inline int scePowerSetClockFrequency(int pllfreq, int cpufreq, int busfreq) {
  (void)pllfreq; (void)busfreq;
  dp_mock_hh_get()->psp_clock_mhz = cpufreq;
  return cpufreq;
}
#endif
