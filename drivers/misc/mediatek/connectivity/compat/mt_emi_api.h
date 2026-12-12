/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_MT_EMI_API_H_
#define _COMPAT_MT_EMI_API_H_
#define NO_PROTECTION 0
#define FORBIDDEN 3
#define SET_ACCESS_PERMISSON(lock, d7, d6, d5, d4, d3, d2, d1, d0) 0
static inline int emi_mpu_set_region_protection(unsigned long long start,
						unsigned long long end,
						int region,
						unsigned int access_permission)
{
	return 0;
}
#endif
