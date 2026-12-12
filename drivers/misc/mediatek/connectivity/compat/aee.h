/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_AEE_H_
#define _COMPAT_AEE_H_
#define DB_OPT_DEFAULT 0
#define DB_OPT_FTRACE 0
#define DB_OPT_DUMMY_DUMP 0
#define aee_kernel_exception(mod, msg, ...) do {} while (0)
#define aee_kernel_warning(mod, msg, ...) do {} while (0)
#define aee_kernel_warning_api(file, line, db_opt, mod, msg, ...) do {} while (0)
#define aee_kernel_reminding(mod, msg, ...) do {} while (0)
#define aee_sram_printk(fmt, ...) do {} while (0)
#define aee_kernel_dal_show(msg, ...) do {} while (0)
#define aed_combo_exception(a, b, c, d, e) do {} while (0)
#endif
