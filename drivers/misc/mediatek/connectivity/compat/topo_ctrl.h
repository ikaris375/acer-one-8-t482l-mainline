/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _COMPAT_TOPO_CTRL_H_
#define _COMPAT_TOPO_CTRL_H_
static inline int is_MT6761(void) { return 1; }
static inline int is_MT6765(void) { return 0; }
static inline int topo_ctrl_get_nr_clusters(void) { return 1; }
#endif
