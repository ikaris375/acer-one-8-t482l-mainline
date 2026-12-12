/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_CPU_CTRL_H_
#define _COMPAT_CPU_CTRL_H_
#define CPU_KIR_WIFI 0
struct ppm_limit_data {
	int min;
	int max;
};
static inline int update_userlimit_cpu_freq(int kicker, int num_cluster,
					    struct ppm_limit_data *freq_limit)
{
	return 0;
}
#endif
