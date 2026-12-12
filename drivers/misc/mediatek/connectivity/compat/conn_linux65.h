/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_CONN_LINUX65_H_
#define _COMPAT_CONN_LINUX65_H_

#include <linux/time64.h>
#include <linux/ktime.h>
#include <linux/rtc.h>
#include <linux/io.h>
#include <linux/sched/clock.h>

#ifndef ioremap_nocache
#define ioremap_nocache(addr, size) ioremap((addr), (size))
#ifndef MODULE_SUPPORTED_DEVICE
#define MODULE_SUPPORTED_DEVICE(name)
#endif

#ifndef netif_rx_ni
#define netif_rx_ni(skb) netif_rx(skb)
#endif

#define PM_QOS_GPU_MEMORY_BANDWIDTH 0
#ifndef pm_qos_add_request
#define pm_qos_add_request(req, class, val) do {} while (0)
#define pm_qos_update_request(req, val) do {} while (0)
#define pm_qos_remove_request(req) do {} while (0)
#endif

#endif

#ifndef rtc_time_to_tm
#define rtc_time_to_tm(t, tm) rtc_time64_to_tm((time64_t)(t), (tm))
#ifndef MODULE_SUPPORTED_DEVICE
#define MODULE_SUPPORTED_DEVICE(name)
#endif

#ifndef netif_rx_ni
#define netif_rx_ni(skb) netif_rx(skb)
#endif

#define PM_QOS_GPU_MEMORY_BANDWIDTH 0
#ifndef pm_qos_add_request
#define pm_qos_add_request(req, class, val) do {} while (0)
#define pm_qos_update_request(req, val) do {} while (0)
#define pm_qos_remove_request(req) do {} while (0)
#endif

#endif

#ifndef _COMPAT_TIMEVAL_DEFINED
#define _COMPAT_TIMEVAL_DEFINED
struct compat_timeval {
	long tv_sec;
	long tv_usec;
};
#define timeval compat_timeval
static inline void do_gettimeofday(struct compat_timeval *tv)
{
	struct timespec64 ts;

	ktime_get_real_ts64(&ts);
	tv->tv_sec = (long)ts.tv_sec;
	tv->tv_usec = ts.tv_nsec / 1000;
}
#ifndef MODULE_SUPPORTED_DEVICE
#define MODULE_SUPPORTED_DEVICE(name)
#endif

#ifndef netif_rx_ni
#define netif_rx_ni(skb) netif_rx(skb)
#endif

#define PM_QOS_GPU_MEMORY_BANDWIDTH 0
#ifndef pm_qos_add_request
#define pm_qos_add_request(req, class, val) do {} while (0)
#define pm_qos_update_request(req, val) do {} while (0)
#define pm_qos_remove_request(req) do {} while (0)
#endif

#endif

#ifndef MODULE_SUPPORTED_DEVICE
#define MODULE_SUPPORTED_DEVICE(name)
#endif

#ifndef netif_rx_ni
#define netif_rx_ni(skb) netif_rx(skb)
#endif

#define PM_QOS_GPU_MEMORY_BANDWIDTH 0
#ifndef pm_qos_add_request
#define pm_qos_add_request(req, class, val) do {} while (0)
#define pm_qos_update_request(req, val) do {} while (0)
#define pm_qos_remove_request(req) do {} while (0)
#endif

#endif
