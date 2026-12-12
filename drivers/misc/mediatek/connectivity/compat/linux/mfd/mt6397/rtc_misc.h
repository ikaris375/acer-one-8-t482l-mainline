/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_RTC_MISC_H_
#define _COMPAT_RTC_MISC_H_
static inline int rtc_gpio_enable_32k(int user) { return 0; }
static inline int rtc_gpio_disable_32k(int user) { return 0; }
#define RTC_GPIO_USER_WIFI 0
#define RTC_GPIO_USER_GPS 1
#define RTC_GPIO_USER_BT 2
#define RTC_GPIO_USER_FM 3
#endif
