/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_SYNC_WRITE_H_
#define _COMPAT_SYNC_WRITE_H_
#include <linux/io.h>
#ifndef mt_reg_sync_writel
#define mt_reg_sync_writel(v, a) writel((v), (volatile void __iomem *)(uintptr_t)(a))
#endif
#ifndef mt_reg_sync_writeb
#define mt_reg_sync_writeb(v, a) writeb((v), (volatile void __iomem *)(uintptr_t)(a))
#endif
#endif
