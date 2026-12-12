/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_MTK_SPM_RESOURCE_REQ_H
#define _COMPAT_MTK_SPM_RESOURCE_REQ_H

enum {
	SPM_RESOURCE_USER_SPM = 0,
	SPM_RESOURCE_USER_UFS,
	SPM_RESOURCE_USER_SSPM,
	SPM_RESOURCE_USER_AUDIO,
	SPM_RESOURCE_USER_MDSYS,
	SPM_RESOURCE_USER_CONN,
	NF_SPM_RESOURCE_USER
};

#define SPM_RESOURCE_RELEASE		0
#define SPM_RESOURCE_MAINPLL		(1 << 0)
#define SPM_RESOURCE_DRAM		(1 << 1)
#define SPM_RESOURCE_CK_26M		(1 << 2)
#define SPM_RESOURCE_AXI_BUS		(1 << 3)
#define SPM_RESOURCE_ALL		0xFFFFFFFF

static inline bool spm_resource_req(unsigned int user, unsigned int req_mask)
{
	return true;
}

#endif /* _COMPAT_MTK_SPM_RESOURCE_REQ_H */
