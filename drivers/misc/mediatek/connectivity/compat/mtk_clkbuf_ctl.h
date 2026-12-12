/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_MTK_CLKBUF_CTL_H_
#define _COMPAT_MTK_CLKBUF_CTL_H_
enum clk_buf_id {
	CLK_BUF_BB_MD = 0,
	CLK_BUF_CONN = 1,
	CLK_BUF_NFC = 2,
	CLK_BUF_RF = 3,
	CLK_BUF_AUDIO = 4,
	CLK_BUF_CHG = 5,
	CLK_BUF_UFS = 6,
};
static inline int clk_buf_ctrl(enum clk_buf_id id, bool onoff) { return 0; }
#endif
