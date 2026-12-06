/*
 * Copyright (C) 2015 MediaTek Inc.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pm_runtime.h>
#include <linux/sched.h>
#include "mtk_mfgsys.h"
#if !defined(MTK_BRINGUP) && !defined(PVR_MAINLINE)
#include <mtk_gpufreq.h>
#endif

#ifndef PVR_MAINLINE
#include <mtk_boot.h>
#endif
#include "rgxdevice.h"
#include "osfunc.h"
#include "pvrsrv.h"
#include "rgxhwperf.h"
#include "device.h"
#include "ospvr_gputrace.h"
#include "rgxinit.h"
#include "pvr_dvfs.h"
#include "pvr_notifier.h"

#ifndef PVR_MAINLINE
#include "ged_dvfs.h"
#include "ged_log.h"
#include "ged_base.h"

#include "ged_fdvfs.h"
#endif

#include <linux/platform_device.h>
#include <linux/clk.h>
#include <linux/regulator/consumer.h>

#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_address.h>


#define mt_gpufreq_get_frequency_by_level mt_gpufreq_get_freq_by_idx

/* MTK: disable 6795 DVFS temporarily, fix and remove me */

#ifdef CONFIG_MTK_HIBERNATION
#include "sysconfig.h"
#include <mach/mtk_hibernate_dpm.h>
#include <mach/mt_irq.h>
#include <mach/irqs.h>
#endif

#if !defined(MTK_BRINGUP) && !defined(PVR_MAINLINE)
#include <trace/events/mtk_events.h>
#endif
#ifndef PVR_MAINLINE
#include <mtk_gpu_utility.h>
#include "mtk_mfg_counter.h"
#endif

#define mfg_readl(addr) readl(addr)
#define mfg_writel(val, addr) \
	do { writel(val, addr); wmb(); } while (0) /* sync_write */

void __iomem *topck_base;
#define TOPCK_CLK2 (topck_base + 0x0120)

#if !defined(MTK_BRINGUP) && !defined(PVR_MAINLINE)
#define MTK_GPU_DVFS					1
#endif
#define MTK_DEFER_DVFS_WORK_MS		  10000
#define MTK_DVFS_SWITCH_INTERVAL_MS	 50
#define MTK_SYS_BOOST_DURATION_MS	   50
#define MTK_WAIT_FW_RESPONSE_TIMEOUT_US 5000
#define MTK_GPIO_REG_OFFSET			 0x30
#define MTK_GPU_FREQ_ID_INVALID		 0xFFFFFFFF
#define MTK_RGX_DEVICE_INDEX_INVALID	-1

static IMG_HANDLE g_RGXutilUser;
static IMG_HANDLE g_hDVFSTimer;
static POS_LOCK ghDVFSTimerLock;
static POS_LOCK ghDVFSLock;

static IMG_CPU_PHYADDR gsRegsPBase;


static void *g_pvRegsKM;
#ifdef MTK_CAL_POWER_INDEX
static void *g_pvRegsBaseKM;
#endif

static IMG_BOOL g_bTimerEnable = IMG_FALSE;
static IMG_BOOL g_bExit = IMG_TRUE;
static IMG_INT32 g_iSkipCount;
static IMG_UINT32 g_sys_dvfs_time_ms;

static IMG_UINT32 g_bottom_freq_id;
static IMG_UINT32 gpu_bottom_freq;
static IMG_UINT32 g_cust_boost_freq_id;
static IMG_UINT32 gpu_cust_boost_freq;
static IMG_UINT32 g_cust_upbound_freq_id;
static IMG_UINT32 gpu_cust_upbound_freq;

static IMG_UINT32 gpu_power;
static IMG_UINT32 gpu_dvfs_enable;
static IMG_UINT32 boost_gpu_enable;
static IMG_UINT32 gpu_debug_enable;
static IMG_UINT32 gpu_dvfs_force_idle;
static IMG_UINT32 gpu_dvfs_cb_force_idle;

static IMG_UINT32 gpu_pre_loading;
static IMG_UINT32 gpu_loading;
static IMG_UINT32 gpu_block;
static IMG_UINT32 gpu_idle;
static IMG_UINT32 gpu_freq;

static IMG_BOOL g_bDeviceInit = IMG_FALSE;

static IMG_BOOL g_bUnsync = IMG_FALSE;
static IMG_UINT32 g_ui32_unsync_freq_id;


struct clk *mfg_clk_top;
struct clk *mfg_clk_off;
struct clk *mfg_clk_on;

struct clk *mtcmos_mfg0;
struct clk *mtcmos_mfg1;

#ifdef PVR_MAINLINE
static struct device *g_pvr_dev;
static DEFINE_MUTEX(g_mfg_power_lock);
static bool g_mfg_powered;
static bool g_mfg_vcore_enabled;
static bool g_mfg_clk_enabled;
static bool g_mfg_keep_powered_for_bringup;
static struct clk *g_mfg_clk;
static struct clk *g_mfgpll_clk;
static struct regulator *g_vcore_reg;
#endif

unsigned int _mtk_ged_log;
unsigned int _track_ged_log;
unsigned int _mpu_ged_log;

#ifdef CONFIG_MTK_SEGMENT_TEST
static IMG_UINT32 efuse_mfg_enable;
#endif

#ifdef CONFIG_MTK_HIBERNATION
int gpu_pm_restore_noirq(struct device *device)
{
#if defined(MTK_CONFIG_OF) && defined(CONFIG_OF)
	int irq = MTKSysGetIRQ();
#else
	int irq = SYS_MTK_RGX_IRQ;
#endif
	mt_irq_set_sens(irq, MT_LEVEL_SENSITIVE);
	mt_irq_set_polarity(irq, MT_POLARITY_LOW);
	return 0;
}
#endif

static PVRSRV_DEVICE_NODE *MTKGetRGXDevNode(void)
{
	PVRSRV_DATA *psPVRSRVData = PVRSRVGetPVRSRVData();
	IMG_UINT32 i;

	if (psPVRSRVData) {
		for (i = 0; i < psPVRSRVData->ui32RegisteredDevices; i++) {
			PVRSRV_DEVICE_NODE *psDeviceNode =
			&psPVRSRVData->psDeviceNodeList[i];

			if (psDeviceNode && psDeviceNode->psDevConfig)
				return psDeviceNode;
		}
	}
	return NULL;
}

static IMG_UINT32 MTKGetRGXDevIdx(void)
{
	static IMG_UINT32 ms_ui32RGXDevIdx = MTK_RGX_DEVICE_INDEX_INVALID;

	if (ms_ui32RGXDevIdx == MTK_RGX_DEVICE_INDEX_INVALID) {
		PVRSRV_DATA *psPVRSRVData = PVRSRVGetPVRSRVData();
		IMG_UINT32 i;

		for (i = 0; i < psPVRSRVData->ui32RegisteredDevices; i++) {
			PVRSRV_DEVICE_NODE *psDeviceNode =
			&psPVRSRVData->psDeviceNodeList[i];

			if (psDeviceNode && psDeviceNode->psDevConfig) {
				ms_ui32RGXDevIdx = i;
				break;
			}
		}
	}
	return ms_ui32RGXDevIdx;
}


/* extern void ged_log_trace_counter(char *name, int count); */
static void MTKWriteBackFreqToRGX(PVRSRV_DEVICE_NODE *psDevNode,
		IMG_UINT32 ui32NewFreq)
{
	PVRSRV_DATA *psPVRSRVData = PVRSRVGetPVRSRVData();
	RGX_DATA *psRGXData = (RGX_DATA *)psDevNode->psDevConfig->hDevData;

	/* kHz to Hz write to RGX as the same unit */
	psRGXData->psRGXTimingInfo->ui32CoreClockSpeed = ui32NewFreq * 1000;
}


#ifndef MTK_BRINGUP
#define MTKCLK_prepare_enable(clk) \
	do { \
	if (clk) { \
	if (clk_prepare_enable(clk)) \
	pr_debug("PVR_K: clk_prepare_enable failed when enabling " #clk); } \
	} while (0)

#define MTKCLK_disable_unprepare(clk) \
	do { \
		if (clk) \
			clk_disable_unprepare(clk); \
	} while (0)

#define MTKCLK_set_parent(clkC, clkP) \
	do { \
	if (clkC && clkP) { \
	if (clk_set_parent(clkC, clkP)) \
	pr_debug("PVR_K: clk_set_parent failed when enable " #clkC, #clkP); } \
	} while (0)
#else
#define MTKCLK_prepare_enable(clk)

#define MTKCLK_disable_unprepare(clk)

#define MTKCLK_set_parent(clkC, clkP)
#endif

#ifdef MTK_MFGMTCMOS_AO
static bool isPowerOn;
#endif
static void MTKEnableMfgMtcmos0(void)
{
#ifdef MTK_MFGMTCMOS_AO
	/* enable mfg mtcmos 0 whenever we need it */
	if (isPowerOn == false) {
		if (gpu_debug_enable)
			PVR_DPF((PVR_DBG_MESSAGE,
			"MTKEnableMfgMtcmos0 mfg0 (0x%p)", mtcmos_mfg0));
		MTKCLK_prepare_enable(mtcmos_mfg0);
		isPowerOn = true;
	}
#else
	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_MESSAGE,
		"MTKEnableMfgMtcmos0 mfg0 (0x%p)", mtcmos_mfg0));
	MTKCLK_prepare_enable(mtcmos_mfg0);
#endif
}

static void MTKDisableMfgMtcmos0(void)
{
#ifdef MTK_MFGMTCMOS_AO
	/* disable mfg mtcmos 0 only for suspend */
	if (isPowerOn == true) {
		if (gpu_debug_enable)
			PVR_DPF((PVR_DBG_MESSAGE, "MTKDisableMfgMtcmos0 mfg0"));
		MTKCLK_disable_unprepare(mtcmos_mfg0);
		isPowerOn = false;
	}
#else
	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_MESSAGE, "MTKDisableMfgMtcmos0 mfg0"));
	MTKCLK_disable_unprepare(mtcmos_mfg0);
#endif
}


static int MTKEnableMfgClock(IMG_BOOL bForce)
{
#ifdef PVR_MAINLINE
	int err = 0;

	mutex_lock(&g_mfg_power_lock);
	if (!g_pvr_dev)
		err = -ENODEV;
	else if (!g_mfg_powered) {
		/*
		 * MT6761's stock GPUFreq keeps the shared VCORE rail enabled
		 * while the GPU runs. Hold a conservative 800 mV floor and use
		 * the lowest stock GPU OPP until mainline DVFS is implemented.
		 */
		err = regulator_set_voltage(g_vcore_reg, 800000, 1250000);
		if (err) {
			dev_err(g_pvr_dev, "failed to set VCORE floor: %d\n", err);
			goto out;
		}
		err = regulator_enable(g_vcore_reg);
		if (err) {
			dev_err(g_pvr_dev, "failed to enable VCORE: %d\n", err);
			goto out;
		}
		g_mfg_vcore_enabled = true;

		err = pm_runtime_resume_and_get(g_pvr_dev);
		if (err < 0) {
			dev_err(g_pvr_dev, "failed to power MFG domain: %d\n", err);
			goto disable_vcore;
		}
		g_mfg_powered = true;
		err = clk_prepare_enable(g_mfg_clk);
		if (err) {
			dev_err(g_pvr_dev, "failed to enable MFG clock: %d\n", err);
			pm_runtime_put_sync(g_pvr_dev);
			g_mfg_powered = false;
			goto disable_vcore;
		}
		g_mfg_clk_enabled = true;
		dev_info(g_pvr_dev, "MFG clock enabled at %lu Hz\n",
			 clk_get_rate(g_mfg_clk));
		goto out;

	disable_vcore:
		if (g_mfg_vcore_enabled) {
			regulator_disable(g_vcore_reg);
			g_mfg_vcore_enabled = false;
		}
	}
	out:
	mutex_unlock(&g_mfg_power_lock);
	return err;
#else
#ifdef MTK_GPU_DVFS
	ged_log_buf_print2(_mtk_ged_log, GED_LOG_ATTR_TIME, "BUCK_ON");
	mt_gpufreq_voltage_enable_set(BUCK_ON);
#endif

#ifdef MTCMOS_CONTROL
#ifndef MTK_USE_HW_APM
	mt_gpufreq_enable_MTCMOS(false);
#else
	mt_gpufreq_enable_MTCMOS(true);
#endif
#endif

	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR, "MTKEnableMfgClock"));

	ged_dvfs_gpu_clock_switch_notify(1);
	mtk_notify_gpu_power_change(1);
	return 0;
#endif
}

#define MFG_BUS_IDLE_BIT (1 << 16)

static int MTKDisableMfgClock(IMG_BOOL bForce)
{
#ifdef PVR_MAINLINE
	int err = 0;

	mutex_lock(&g_mfg_power_lock);
	if (g_pvr_dev && g_mfg_powered) {
		dev_info(g_pvr_dev, "MFG power-off sequence started\n");
		if (g_mfg_clk_enabled) {
			clk_disable_unprepare(g_mfg_clk);
			g_mfg_clk_enabled = false;
		}
		dev_info(g_pvr_dev, "MFG gate clock disabled; suspending genpd\n");
		err = pm_runtime_put_sync(g_pvr_dev);
		dev_info(g_pvr_dev, "MFG genpd suspend returned %d\n", err);
		if (err >= 0) {
			g_mfg_powered = false;
			err = 0;
			if (g_mfg_vcore_enabled) {
				regulator_disable(g_vcore_reg);
				g_mfg_vcore_enabled = false;
			}
		} else {
			dev_err(g_pvr_dev, "failed to suspend MFG domain: %d\n", err);
			if (!clk_prepare_enable(g_mfg_clk))
				g_mfg_clk_enabled = true;
		}
	}
	mutex_unlock(&g_mfg_power_lock);
	return err;
#else
	int buck_state;

	mtk_notify_gpu_power_change(0);
	ged_dvfs_gpu_clock_switch_notify(0);

#ifdef MTCMOS_CONTROL
#ifndef MTK_USE_HW_APM
	mt_gpufreq_disable_MTCMOS(false);
#else
	mt_gpufreq_disable_MTCMOS(true);
#endif
#endif

#ifdef MTK_GPU_DVFS
	buck_state = mt_gpufreq_voltage_enable_set(BUCK_OFF);
#endif
	ged_log_buf_print2(_mtk_ged_log, GED_LOG_ATTR_TIME, "BUCK_OFF");

	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR, "MTKDisableMfgClock"));
	return 0;
#endif
}

#if defined(MTK_USE_HW_APM)
static int MTKInitHWAPM(void)
{
	unsigned int regval;

	if (!g_pvRegsKM)
		g_pvRegsKM = OSMapPhysToLin(gsRegsPBase, 0x1000, 0);

	if (gpu_debug_enable) {
		PVR_DPF((PVR_DBG_ERROR, "g_pvRegsKM = 0x%p", g_pvRegsKM));
		PVR_DPF((PVR_DBG_ERROR, "LV0 *g_pvRegsKM = 0x%x",
		mfg_readl(g_pvRegsKM+0x01c)));
	}

	mfg_writel(0x01a80000, (g_pvRegsKM + 0x504));
	mfg_writel(0x00080010, (g_pvRegsKM + 0x508));
	mfg_writel(0x00100008, (g_pvRegsKM + 0x50c));
	mfg_writel(0x00b800c8, (g_pvRegsKM + 0x510));
	mfg_writel(0x00b000c0, (g_pvRegsKM + 0x514));
	mfg_writel(0x00c000c8, (g_pvRegsKM + 0x518));
	mfg_writel(0x00b000b8, (g_pvRegsKM + 0x51c));
	mfg_writel(0x00d000d0, (g_pvRegsKM + 0x520));
	mfg_writel(0x00d000d0, (g_pvRegsKM + 0x524));
	mfg_writel(0x00d00000, (g_pvRegsKM + 0x528));

	mfg_writel(0x9004001b, (g_pvRegsKM + 0x24));
	mfg_writel(0x8004001b, (g_pvRegsKM + 0x24));

	if (gpu_debug_enable) {
		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x504), mfg_readl(g_pvRegsKM + 0x504)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x508), mfg_readl(g_pvRegsKM + 0x508)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x50c), mfg_readl(g_pvRegsKM + 0x50c)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x510), mfg_readl(g_pvRegsKM + 0x510)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x514), mfg_readl(g_pvRegsKM + 0x514)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x518), mfg_readl(g_pvRegsKM + 0x518)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x51c), mfg_readl(g_pvRegsKM + 0x51c)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x520), mfg_readl(g_pvRegsKM + 0x520)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x524), mfg_readl(g_pvRegsKM + 0x524)));

		PVR_DPF((PVR_DBG_ERROR, "HWAPM: *g_pvRegsKM+0x%x = 0x%x",
		(g_pvRegsKM + 0x528), mfg_readl(g_pvRegsKM + 0x528)));

		PVR_DPF((PVR_DBG_ERROR, "LV1 *g_pvRegsKM = 0x%x",
		mfg_readl(g_pvRegsKM+0x01c)));
	}

	return PVRSRV_OK;
}

static int MTKDeInitHWAPM(void)
{
#if 0 /* No need to unmap during APM on/off to reduce system overhead */
	if (g_pvRegsKM) {
		OSUnMapPhysToLin(g_pvRegsKM, 0x1000, 0);
		g_pvRegsKM = NULL;
	}
#endif
#if 0
	if (g_pvRegsKM) {
		DRV_WriteReg32(g_pvRegsKM + 0x24, 0x0);
		DRV_WriteReg32(g_pvRegsKM + 0x28, 0x0);
	}
#endif
	return PVRSRV_OK;
}
#endif

#ifdef MTK_GPU_DVFS
static IMG_BOOL MTKDoGpuDVFS(IMG_UINT32 ui32NewFreqID, IMG_BOOL bIdleDevice)
{
	PVRSRV_ERROR eResult;
	PVRSRV_DEVICE_NODE *psDevNode;
	IMG_BOOL bet = IMG_FALSE;

	/* bottom bound */
	if (ui32NewFreqID > g_bottom_freq_id)
		ui32NewFreqID = g_bottom_freq_id;
	if (ui32NewFreqID > g_cust_boost_freq_id)
		ui32NewFreqID = g_cust_boost_freq_id;

	/* up bound */
	if (ui32NewFreqID < g_cust_upbound_freq_id)
		ui32NewFreqID = g_cust_upbound_freq_id;

	/* thermal power limit */
	if (ui32NewFreqID < mt_gpufreq_get_thermal_limit_index())
		ui32NewFreqID = mt_gpufreq_get_thermal_limit_index();

	/* no change */
	if (ui32NewFreqID == mt_gpufreq_get_cur_freq_index())
		return IMG_FALSE;

	psDevNode = MTKGetRGXDevNode();
	if (!psDevNode)
		return IMG_FALSE;

	eResult = PVRSRVDevicePreClockSpeedChange(psDevNode,
			bIdleDevice, (void *)NULL);
	if ((eResult == PVRSRV_OK) || (eResult == PVRSRV_ERROR_RETRY)) {
		unsigned int ui32GPUFreq;
		unsigned int ui32CurFreqID;
		PVRSRV_DEV_POWER_STATE ePowerState;

		PVRSRVGetDevicePowerState(psDevNode, &ePowerState);
		if (ePowerState != PVRSRV_DEV_POWER_STATE_ON)
			MTKEnableMfgClock(IMG_FALSE);

		mt_gpufreq_target(ui32NewFreqID);
		ui32CurFreqID = mt_gpufreq_get_cur_freq_index();
		ui32GPUFreq = mt_gpufreq_get_frequency_by_level(ui32CurFreqID);
		gpu_freq = ui32GPUFreq;
#if defined(CONFIG_TRACING) && defined(CONFIG_MTK_SCHED_TRACERS)

		if (PVRGpuTraceIsEnabled())
			trace_gpu_freq(ui32GPUFreq);

#endif
		MTKWriteBackFreqToRGX(psDevNode, ui32GPUFreq);

#ifdef MTK_DEBUG
	if (gpu_debug_enable)
		pr_debug("PVR_K: 3DFreq=%d, Volt=%d\n",
		ui32GPUFreq, mt_gpufreq_get_cur_volt());
#endif

		if (ePowerState != PVRSRV_DEV_POWER_STATE_ON)
			MTKDisableMfgClock(IMG_TRUE);

		if (eResult == PVRSRV_OK)
			PVRSRVDevicePostClockSpeedChange(psDevNode,
			bIdleDevice, (void *)NULL);

		return IMG_TRUE;
	}

	return IMG_FALSE;
}

static void MTKFDVFSCommitFreqIdx(unsigned long ui32NewFreqID,
		GED_FDVFS_COMMIT_TYPE eCommitType, int *pbCommited)
{
	PVRSRV_DEV_POWER_STATE ePowerState;
	PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();
	PVRSRV_ERROR eResult;

	if (psDevNode) {
		eResult = PVRSRVDevicePreClockSpeedChange(psDevNode,
				IMG_FALSE, (void *)NULL);

		if ((eResult == PVRSRV_OK) || (eResult == PVRSRV_ERROR_RETRY)) {
			unsigned int ui32GPUFreq;
			unsigned int ui32CurFreqID;
			PVRSRV_DEV_POWER_STATE ePowerState;

			PVRSRVGetDevicePowerState(psDevNode, &ePowerState);

			if (ePowerState == PVRSRV_DEV_POWER_STATE_ON) {
				mt_gpufreq_target(ui32NewFreqID);
				g_bUnsync = IMG_FALSE;
			} else {
				g_ui32_unsync_freq_id = ui32NewFreqID;
				g_bUnsync = IMG_TRUE;
			}

			ui32CurFreqID = mt_gpufreq_get_cur_freq_index();

			ui32GPUFreq =
			mt_gpufreq_get_frequency_by_level(ui32CurFreqID);

			gpu_freq = ui32GPUFreq;
#if defined(CONFIG_TRACING) && defined(CONFIG_MTK_SCHED_TRACERS)


			if (PVRGpuTraceIsEnabled())
				trace_gpu_freq(ui32GPUFreq);
#endif
			MTKWriteBackFreqToRGX(psDevNode, ui32GPUFreq);

#ifdef MTK_DEBUG
		if (gpu_debug_enable)
			pr_debug("PVR_K: 3DFreq=%d, Volt=%d\n",
			ui32GPUFreq, mt_gpufreq_get_cur_volt());
#endif

			if (eResult == PVRSRV_OK)
				PVRSRVDevicePostClockSpeedChange(psDevNode,
				IMG_FALSE, (void *)NULL);


		/* Always return true because the APM would almost
		 * letting GPU power down with high possibility
		 * while DVFS committing
		 */
		if (pbCommited)
			*pbCommited = IMG_TRUE;
			return;
		}
	}

	if (pbCommited)
		*pbCommited = IMG_FALSE;
}

/* For ged_dvfs idx commit */
static void MTKCommitFreqIdx(unsigned long ui32NewFreqID,
	GED_DVFS_COMMIT_TYPE eCommitType, int *pbCommited)
{
	PVRSRV_DEV_POWER_STATE ePowerState;
	PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();
	PVRSRV_ERROR eResult;


	if (psDevNode) {
		eResult = PVRSRVDevicePreClockSpeedChange(psDevNode,
			IMG_FALSE, (void *)NULL);
		if ((eResult == PVRSRV_OK) || (eResult == PVRSRV_ERROR_RETRY)) {
			unsigned int ui32GPUFreq;
			unsigned int ui32CurFreqID;
			PVRSRV_DEV_POWER_STATE ePowerState;

			PVRSRVGetDevicePowerState(psDevNode, &ePowerState);

			if (ePowerState == PVRSRV_DEV_POWER_STATE_ON) {
				mt_gpufreq_target(ui32NewFreqID);
				g_bUnsync = IMG_FALSE;
			} else {
				g_ui32_unsync_freq_id = ui32NewFreqID;
				g_bUnsync = IMG_TRUE;
			}

			ui32CurFreqID = mt_gpufreq_get_cur_freq_index();

			ui32GPUFreq =
			mt_gpufreq_get_frequency_by_level(ui32CurFreqID);

			gpu_freq = ui32GPUFreq;
	#if defined(CONFIG_TRACING) && defined(CONFIG_MTK_SCHED_TRACERS)


			if (PVRGpuTraceIsEnabled())
				trace_gpu_freq(ui32GPUFreq);


	#endif
			MTKWriteBackFreqToRGX(psDevNode, ui32GPUFreq);

	#ifdef MTK_DEBUG
		if (gpu_debug_enable)
			pr_debug("PVR_K: 3DFreq=%d, Volt=%d\n",
			ui32GPUFreq, mt_gpufreq_get_cur_volt());
	#endif

			if (eResult == PVRSRV_OK)
				PVRSRVDevicePostClockSpeedChange(psDevNode,
				IMG_FALSE, (void *)NULL);

			/* Always return true because the APM would almost
			 * letting GPU power down with high possibility
			 * while DVFS committing
			 */
			if (pbCommited)
				*pbCommited = IMG_TRUE;
			return;
		}
	}

	if (pbCommited)
		*pbCommited = IMG_FALSE;
}
unsigned int MTKCommitFreqForPVR(unsigned long ui32NewFreq)
{
	int i32MaxLevel = (int)(mt_gpufreq_get_dvfs_table_num()-1);
	unsigned int ui32NewFreqID = 0;
	unsigned long gpu_freq;
	int i;
	int promoted = 0;

	/* promotion bit at LSB  */
	promoted = ui32NewFreq & 0x1;

	ui32NewFreq /= 1000; /* shrink to KHz */
	ui32NewFreqID = i32MaxLevel;
	for (i = 0; i <= i32MaxLevel; i++) {
		gpu_freq = mt_gpufreq_get_freq_by_idx(i);

		if (ui32NewFreq > gpu_freq) {
			if (i == 0)
				ui32NewFreqID = 0;
			else
				ui32NewFreqID = i-1;
			break;
		}
	}

	if (ui32NewFreqID != 0)
		ui32NewFreqID -= promoted;

	MTKCommitFreqIdx(ui32NewFreqID, 0x7788, NULL);

	gpu_freq = mt_gpufreq_get_freq_by_idx(ui32NewFreqID);
	return gpu_freq * 1000; /* scale up to Hz */
}

static void MTKFreqInputBoostCB(unsigned int ui32BoostFreqID)
{
	if (g_iSkipCount > 0)
		return;


	if (boost_gpu_enable == 0)
		return;

	OSLockAcquire(ghDVFSLock);

	if (ui32BoostFreqID < mt_gpufreq_get_cur_freq_index()) {
		if (MTKDoGpuDVFS(ui32BoostFreqID,
			gpu_dvfs_cb_force_idle == 0 ? IMG_FALSE : IMG_TRUE))
			g_sys_dvfs_time_ms = OSClockms();
	}

	OSLockRelease(ghDVFSLock);

}

static void MTKFreqPowerLimitCB(unsigned int ui32LimitFreqID)
{
	if (g_iSkipCount > 0)
		return;

	OSLockAcquire(ghDVFSLock);

	if (ui32LimitFreqID > mt_gpufreq_get_cur_freq_index()) {
		if (MTKDoGpuDVFS(ui32LimitFreqID,
			gpu_dvfs_cb_force_idle == 0 ? IMG_FALSE : IMG_TRUE))
			g_sys_dvfs_time_ms = OSClockms();
	}

	OSLockRelease(ghDVFSLock);
}
#endif /* ifdef MTK_GPU_DVFS */
#ifdef MTK_CAL_POWER_INDEX
static void MTKStartPowerIndex(void)
{
	if (!g_pvRegsBaseKM) {
		PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();

		if (psDevNode) {
			PVRSRV_RGXDEV_INFO *psDevInfo = psDevNode->pvDevice;

			if (psDevInfo)
				g_pvRegsBaseKM = psDevInfo->pvRegsBaseKM;
		}
	}

	if (g_pvRegsBaseKM)
		DRV_WriteReg32(g_pvRegsBaseKM + (uintptr_t)0x6320, 0x1);
}

static void MTKReStartPowerIndex(void)
{
	if (g_pvRegsBaseKM)
		DRV_WriteReg32(g_pvRegsBaseKM + (uintptr_t)0x6320, 0x1);
}

static void MTKStopPowerIndex(void)
{
	if (g_pvRegsBaseKM)
		DRV_WriteReg32(g_pvRegsBaseKM + (uintptr_t)0x6320, 0x0);
}

static IMG_UINT32 MTKCalPowerIndex(void)
{
	IMG_UINT32 ui32State, ui32Result;
	PVRSRV_DEV_POWER_STATE  ePowerState;
	IMG_BOOL bTimeout;
	IMG_UINT32 u32Deadline;
	void *pvGPIO_REG = g_pvRegsKM + (uintptr_t)MTK_GPIO_REG_OFFSET;
	void *pvPOWER_ESTIMATE_RESULT = g_pvRegsBaseKM + (uintptr_t)6328;

	if ((!g_pvRegsKM) || (!g_pvRegsBaseKM))
		return 0;

	if (PVRSRVPowerLock() != PVRSRV_OK)
		return 0;

	PVRSRVGetDevicePowerState(MTKGetRGXDevIdx(), &ePowerState);
	if (ePowerState != PVRSRV_DEV_POWER_STATE_ON) {
		PVRSRVPowerUnlock();
		return 0;
	}

	/* writes 1 to GPIO_INPUT_REQ, bit[0] */
	DRV_WriteReg32(pvGPIO_REG, DRV_Reg32(pvGPIO_REG) | 0x1);

	/* wait for 1 in GPIO_OUTPUT_REQ, bit[16] */
	bTimeout = IMG_TRUE;
	u32Deadline = OSClockus() + MTK_WAIT_FW_RESPONSE_TIMEOUT_US;

	while (OSClockus() < u32Deadline) {
		if (0x10000 & DRV_Reg32(pvGPIO_REG)) {
			bTimeout = IMG_FALSE;
			break;
		}
	}

	/* writes 0 to GPIO_INPUT_REQ, bit[0] */
	DRV_WriteReg32(pvGPIO_REG, DRV_Reg32(pvGPIO_REG) & (~0x1));
	if (bTimeout) {
		PVRSRVPowerUnlock();
		return 0;
	}

	/* read GPIO_OUTPUT_DATA, bit[24] */
	ui32State = DRV_Reg32(pvGPIO_REG) >> 24;

	/* read POWER_ESTIMATE_RESULT */
	ui32Result = DRV_Reg32(pvPOWER_ESTIMATE_RESULT);

	/* writes 1 to GPIO_OUTPUT_ACK, bit[17] */
	DRV_WriteReg32(pvGPIO_REG, DRV_Reg32(pvGPIO_REG)|0x20000);

	/* wait for 0 in GPIO_OUTPUT_REG, bit[16] */
	bTimeout = IMG_TRUE;
	u32Deadline = OSClockus() + MTK_WAIT_FW_RESPONSE_TIMEOUT_US;

	while (OSClockus() < u32Deadline) {
		if (!(0x10000 & DRV_Reg32(pvGPIO_REG))) {
			bTimeout = IMG_FALSE;
			break;
		}
	}

	/* writes 0 to GPIO_OUTPUT_ACK, bit[17] */
	DRV_WriteReg32(pvGPIO_REG, DRV_Reg32(pvGPIO_REG) & (~0x20000));
	if (bTimeout) {
		PVRSRVPowerUnlock();
		return 0;
	}

	MTKReStartPowerIndex();

	PVRSRVPowerUnlock();

	return (ui32State == 1) ? ui32Result : 0;
}
#endif

#ifdef MTK_GPU_DVFS
static void MTKCalGpuLoading(unsigned int *pui32Loading,
	unsigned int *pui32Block, unsigned int *pui32Idle)
{
	PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();

	if (!psDevNode) {
		PVR_DPF((PVR_DBG_ERROR, "psDevNode not found"));
		return;
	}

	PVRSRV_RGXDEV_INFO *psDevInfo = psDevNode->pvDevice;

	if (psDevInfo && psDevInfo->pfnGetGpuUtilStats) {
		RGXFWIF_GPU_UTIL_STATS sGpuUtilStats = {0};

		if (g_RGXutilUser == NULL)
			return;

		psDevInfo->pfnGetGpuUtilStats(psDevInfo->psDeviceNode,
		g_RGXutilUser, &sGpuUtilStats);

		if (sGpuUtilStats.bValid) {
#if 0
			PVR_DPF((PVR_DBG_ERROR, "Loading: A(%d), I(%d), B(%d)",
				sGpuUtilStats.ui64GpuStatActiveHigh,
				sGpuUtilStats.ui64GpuStatIdle,
				sGpuUtilStats.ui64GpuStatBlocked));
#endif
#if defined(__arm64__) || defined(__aarch64__)
		*pui32Loading =
			(100*(sGpuUtilStats.ui64GpuStatActiveHigh
				+ sGpuUtilStats.ui64GpuStatActiveLow))
			/ sGpuUtilStats.ui64GpuStatCumulative;
		*pui32Block =
			(100*(sGpuUtilStats.ui64GpuStatBlocked)) /
			sGpuUtilStats.ui64GpuStatCumulative;
		*pui32Idle =
			(100*(sGpuUtilStats.ui64GpuStatIdle)) /
			sGpuUtilStats.ui64GpuStatCumulative;
#else
		*pui32Loading =
		(unsigned long)(100*(sGpuUtilStats.ui64GpuStatActiveHigh +
		sGpuUtilStats.ui64GpuStatActiveLow)) /
		(unsigned long)sGpuUtilStats.ui64GpuStatCumulative;

		*pui32Block =
		(unsigned long)(100*(sGpuUtilStats.ui64GpuStatBlocked)) /
		(unsigned long)sGpuUtilStats.ui64GpuStatCumulative;

		*pui32Idle =
		(unsigned long)(100*(sGpuUtilStats.ui64GpuStatIdle)) /
		(unsigned long)sGpuUtilStats.ui64GpuStatCumulative;
#endif
		}
	}
}

static IMG_BOOL MTKGpuDVFSPolicy(IMG_UINT32 ui32GPULoading,
				unsigned int *pui32NewFreqID)
{
	int i32MaxLevel = (int)(mt_gpufreq_get_dvfs_table_num() - 1);
	int i32CurFreqID = (int)mt_gpufreq_get_cur_freq_index();
	int i32NewFreqID = i32CurFreqID;

	if (ui32GPULoading >= 99)
		i32NewFreqID = 0;
	else if (ui32GPULoading <= 1)
		i32NewFreqID = i32MaxLevel;
	else if (ui32GPULoading >= 85)
		i32NewFreqID -= 2;
	else if (ui32GPULoading <= 30)
		i32NewFreqID += 2;
	else if (ui32GPULoading >= 70)
		i32NewFreqID -= 1;
	else if (ui32GPULoading <= 50)
		i32NewFreqID += 1;

	if (i32NewFreqID < i32CurFreqID) {
		if (gpu_pre_loading * 17 / 10 < ui32GPULoading)
			i32NewFreqID -= 1;
	} else if (i32NewFreqID > i32CurFreqID) {
		if (ui32GPULoading * 17 / 10 < gpu_pre_loading)
			i32NewFreqID += 1;
	}

	if (i32NewFreqID > i32MaxLevel)
		i32NewFreqID = i32MaxLevel;
	else if (i32NewFreqID < 0)
		i32NewFreqID = 0;

	if (i32NewFreqID != i32CurFreqID) {

		*pui32NewFreqID = (unsigned int)i32NewFreqID;
		return IMG_TRUE;
	}

	return IMG_FALSE;
}

static void MTKDVFSTimerFuncCB(void *pvData)
{
	int i32MaxLevel = (int)(mt_gpufreq_get_dvfs_table_num() - 1);
	int i32CurFreqID = (int)mt_gpufreq_get_cur_freq_index();
	static IMG_UINT32 tmp_sys_dvfs_time_ms;

	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR, "MTKDVFSTimerFuncCB"));

	if (gpu_dvfs_enable == 0) {
		gpu_power = 0;
		gpu_loading = 0;
		gpu_block = 0;
		gpu_idle = 0;
		return;
	}

	if (g_iSkipCount > 0) {
		gpu_power = 0;
		gpu_loading = 0;
		gpu_block = 0;
		gpu_idle = 0;
		g_iSkipCount -= 1;
	} else if ((!g_bExit) || (i32CurFreqID < i32MaxLevel)) {
		IMG_UINT32 ui32NewFreqID;

		/* calculate power index */
#ifdef MTK_CAL_POWER_INDEX
		gpu_power = MTKCalPowerIndex();
#else
		gpu_power = 0;
#endif
		MTKCalGpuLoading(&gpu_loading, &gpu_block, &gpu_idle);
		OSLockAcquire(ghDVFSLock);

		tmp_sys_dvfs_time_ms = OSClockms() - g_sys_dvfs_time_ms;
		/* check system boost duration */
		if ((g_sys_dvfs_time_ms > 0) &&
			(tmp_sys_dvfs_time_ms < MTK_SYS_BOOST_DURATION_MS)) {
			OSLockRelease(ghDVFSLock);
			goto UNLOCK_RET;
		} else
			g_sys_dvfs_time_ms = 0;

		/* do gpu dvfs */
		if (MTKGpuDVFSPolicy(gpu_loading, &ui32NewFreqID))
			MTKDoGpuDVFS(ui32NewFreqID,
			gpu_dvfs_force_idle == 0 ? IMG_FALSE : IMG_TRUE);

		gpu_pre_loading = gpu_loading;

UNLOCK_RET:
		OSLockRelease(ghDVFSLock);
	}
}
#endif

static bool MTKCheckDeviceInit(void)
{
	PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();
	bool ret = false;

	if (psDevNode) {
		if (psDevNode->eDevState == PVRSRV_DEVICE_STATE_ACTIVE)
			ret = true;
	}
	return ret;
}

PVRSRV_ERROR MTKDevPrePowerState(IMG_HANDLE hSysData,
	PVRSRV_DEV_POWER_STATE eNewPowerState,
	PVRSRV_DEV_POWER_STATE eCurrentPowerState,
	IMG_BOOL bForced)
{
	int err;

	if (eNewPowerState == PVRSRV_DEV_POWER_STATE_OFF &&
		eCurrentPowerState == PVRSRV_DEV_POWER_STATE_ON) {
#ifdef PVR_MAINLINE
		/*
		 * The mainline genpd put currently fails to return during the first
		 * Android RGX firmware initialization. Keep MFG powered during
		 * bring-up diagnostics so we can observe firmware startup beyond the
		 * failing runtime-suspend path. This must be replaced with a real
		 * power-domain fix before treating the GPU port as complete.
		 */
		if (g_mfg_keep_powered_for_bringup) {
			dev_info(g_pvr_dev,
				 "keeping MFG powered during RGX bring-up diagnostics\n");
			return PVRSRV_OK;
		}
#endif
#ifndef ENABLE_COMMON_DVFS
		if (g_hDVFSTimer && g_bDeviceInit) {
#else
		if (g_bDeviceInit) {
#endif
			g_bExit = IMG_TRUE;

#ifdef MTK_CAL_POWER_INDEX
			MTKStopPowerIndex();
#endif
		} else
		g_bDeviceInit = MTKCheckDeviceInit();

#if defined(MTK_USE_HW_APM)
		MTKDeInitHWAPM();
#endif
		err = MTKDisableMfgClock(bForced);
		if (err)
			return PVRSRV_ERROR_INIT_FAILURE;
	}
#ifdef MTK_MFGMTCMOS_AO
	else if ((eNewPowerState == PVRSRV_DEV_POWER_STATE_OFF &&
			eCurrentPowerState == PVRSRV_DEV_POWER_STATE_OFF) &&
			bForced == true) {
		if (gpu_debug_enable)
			PVR_DPF((PVR_DBG_MESSAGE,
			"MTKDevPrePowerState MTKDisableMfgMtcmos0"));
		MTKDisableMfgMtcmos0();
	}
#endif
	return PVRSRV_OK;
}

PVRSRV_ERROR MTKDevPostPowerState(IMG_HANDLE hSysData,
	PVRSRV_DEV_POWER_STATE eNewPowerState,
	PVRSRV_DEV_POWER_STATE eCurrentPowerState,
	IMG_BOOL bForced)
{
	int err;

	if (eCurrentPowerState == PVRSRV_DEV_POWER_STATE_OFF &&
		eNewPowerState == PVRSRV_DEV_POWER_STATE_ON) {
		err = MTKEnableMfgClock(bForced);
		if (err)
			return PVRSRV_ERROR_INIT_FAILURE;
#if defined(MTK_USE_HW_APM)
		MTKInitHWAPM();
#endif
#ifndef ENABLE_COMMON_DVFS
		if (g_hDVFSTimer && g_bDeviceInit) {
#else
			if (g_bDeviceInit) {
#endif
#ifdef MTK_CAL_POWER_INDEX
				MTKStartPowerIndex();
#endif
				g_bExit = IMG_FALSE;
			} else
				g_bDeviceInit = MTKCheckDeviceInit();


			if (g_bUnsync == IMG_TRUE) {
#ifdef MTK_GPU_DVFS
				mt_gpufreq_target(g_ui32_unsync_freq_id);
#endif
				g_bUnsync = IMG_FALSE;
			}

		}

	return PVRSRV_OK;
}

PVRSRV_ERROR MTKSystemPrePowerState(PVRSRV_SYS_POWER_STATE eNewPowerState)
{
	if (eNewPowerState == PVRSRV_SYS_POWER_STATE_OFF)
		;

	return PVRSRV_OK;
}

PVRSRV_ERROR MTKSystemPostPowerState(PVRSRV_SYS_POWER_STATE eNewPowerState)
{
	if (eNewPowerState == PVRSRV_SYS_POWER_STATE_ON)
		;

	return PVRSRV_OK;
}

#ifdef MTK_GPU_DVFS
static void MTKBoostGpuFreq(void)
{
	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR, "MTKBoostGpuFreq"));

	MTKFreqInputBoostCB(0);
}

static void MTKSetBottomGPUFreq(unsigned int ui32FreqLevel)
{
	unsigned int ui32MaxLevel;

	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR,
		"MTKSetBottomGPUFreq: freq = %d", ui32FreqLevel));

	ui32MaxLevel = mt_gpufreq_get_dvfs_table_num() - 1;

	if (ui32MaxLevel < ui32FreqLevel)
		ui32FreqLevel = ui32MaxLevel;

	OSLockAcquire(ghDVFSLock);

	/* 0 => The highest frequency
	 * table_num - 1 => The lowest frequency
	 */

	g_bottom_freq_id = ui32MaxLevel - ui32FreqLevel;
	gpu_bottom_freq = mt_gpufreq_get_frequency_by_level(g_bottom_freq_id);

	if (g_bottom_freq_id < mt_gpufreq_get_cur_freq_index())
		MTKDoGpuDVFS(g_bottom_freq_id,
		gpu_dvfs_cb_force_idle == 0 ? IMG_FALSE : IMG_TRUE);

	OSLockRelease(ghDVFSLock);

}

static unsigned int MTKCustomGetGpuFreqLevelCount(void)
{
	return mt_gpufreq_get_dvfs_table_num();
}

static void MTKCustomBoostGpuFreq(unsigned int ui32FreqLevel)
{
	unsigned int ui32MaxLevel;

	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR,
		"MTKCustomBoostGpuFreq: freq = %d", ui32FreqLevel));


	ui32MaxLevel = mt_gpufreq_get_dvfs_table_num() - 1;

	if (ui32MaxLevel < ui32FreqLevel)
		ui32FreqLevel = ui32MaxLevel;

	OSLockAcquire(ghDVFSLock);

	/* 0 => The highest frequency
	 * table_num - 1 => The lowest frequency
	 */

	g_cust_boost_freq_id = ui32MaxLevel - ui32FreqLevel;

	gpu_cust_boost_freq
	= mt_gpufreq_get_frequency_by_level(g_cust_boost_freq_id);

	if (g_cust_boost_freq_id < mt_gpufreq_get_cur_freq_index())
		MTKDoGpuDVFS(g_cust_boost_freq_id,
		gpu_dvfs_cb_force_idle == 0 ? IMG_FALSE : IMG_TRUE);

	OSLockRelease(ghDVFSLock);
}

static void MTKCustomUpBoundGpuFreq(unsigned int ui32FreqLevel)
{
	unsigned int ui32MaxLevel;

	if (gpu_debug_enable)
		PVR_DPF((PVR_DBG_ERROR,
		"MTKCustomUpBoundGpuFreq: freq = %d", ui32FreqLevel));

	ui32MaxLevel = mt_gpufreq_get_dvfs_table_num() - 1;

	if (ui32MaxLevel < ui32FreqLevel)
		ui32FreqLevel = ui32MaxLevel;

	OSLockAcquire(ghDVFSLock);

	/* 0 => The highest frequency
	 * table_num - 1 => The lowest frequency
	 */

	g_cust_upbound_freq_id = ui32MaxLevel - ui32FreqLevel;
	gpu_cust_upbound_freq
	= mt_gpufreq_get_frequency_by_level(g_cust_upbound_freq_id);

	if (g_cust_upbound_freq_id > mt_gpufreq_get_cur_freq_index())
		MTKDoGpuDVFS(g_cust_upbound_freq_id,
			gpu_dvfs_cb_force_idle == 0 ? IMG_FALSE : IMG_TRUE);

	OSLockRelease(ghDVFSLock);
}

unsigned int MTKGetCustomBoostGpuFreq(void)
{
	unsigned int ui32MaxLevel = mt_gpufreq_get_dvfs_table_num() - 1;

	return ui32MaxLevel - g_cust_boost_freq_id;
}

unsigned int MTKGetCustomUpBoundGpuFreq(void)
{
	unsigned int ui32MaxLevel = mt_gpufreq_get_dvfs_table_num() - 1;

	return ui32MaxLevel - g_cust_upbound_freq_id;
}

static IMG_UINT32 MTKGetGpuLoading(void)
{
	return gpu_loading;
}

static IMG_UINT32 MTKGetGpuBlock(void)
{
	return gpu_block;
}

static IMG_UINT32 MTKGetGpuIdle(void)
{
	return gpu_idle;
}

static IMG_UINT32 MTKGetPowerIndex(void)
{
	return gpu_power;
}
#endif /* #ifdef MTK_GPU_DVFS */

/* extern int (*ged_dvfs_vsync_trigger_fp)(int idx); */

#ifdef SUPPORT_PDVFS
#include "rgxpdvfs.h"
#define  mt_gpufreq_get_freq_by_idx mt_gpufreq_get_frequency_by_level
static IMG_OPP  *gpasOPPTable;

static int MTKMFGOppUpdate(int ui32ThrottlePoint)
{
	PVRSRV_DEVICE_NODE *psDevNode;
	int i;
	int ui32OPPTableSize;

	static RGXFWIF_PDVFS_OPP sPDFVSOppInfo;
	static int bNotReady;

	bNotReady = 1;
	psDevNode = MTKGetRGXDevNode();

	if (bNotReady) {
		ui32OPPTableSize = mt_gpufreq_get_dvfs_table_num();
		gpasOPPTable
		= (IMG_OPP *)OSAllocZMem(sizeof(IMG_OPP) * ui32OPPTableSize);

		for (i = 0; i < ui32OPPTableSize; i++) {
			gpasOPPTable[i].ui32Volt
			= mt_gpufreq_get_volt_by_idx(i);

			gpasOPPTable[i].ui32Freq
			= mt_gpufreq_get_freq_by_idx(i) * 1000;
		}

		if (psDevNode) {
			PVRSRV_RGXDEV_INFO *psDevInfo = psDevNode->pvDevice;
			PVRSRV_DEVICE_CONFIG *psDevConfig;

			psDevConfig = psDevNode->psDevConfig;

			psDevConfig->sDVFS.sDVFSDeviceCfg.pasOPPTable
			= gpasOPPTable;

			psDevConfig->sDVFS.sDVFSDeviceCfg.ui32OPPTableSize
			= ui32OPPTableSize;

			bNotReady = 0;

			PVR_DPF((PVR_DBG_ERROR,
				"PDVFS opptab=%p size=%d init completed",
				psDevConfig->sDVFS.sDVFSDeviceCfg.pasOPPTable,
				ui32OPPTableSize));
		} else {
			if (gpasOPPTable)
				OSFreeMem(gpasOPPTable);
		}
	}

}
#endif

static void MTKFakeGpuLoading(unsigned int *pui32Loading,
			      unsigned int *pui32Block,
			      unsigned int *pui32Idle)
{
	*pui32Loading = 0;
	*pui32Block = 0;
	*pui32Idle = 0;
}

void mtk_fdvfs_update_cur_freq(int ui32GPUFreq)
{
	PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();
	PVRSRV_ERROR eResult;
	static int s_ui32GPUFreq;

	if (s_ui32GPUFreq != ui32GPUFreq) {
		if (psDevNode) {
		eResult = PVRSRVDevicePreClockSpeedChange(psDevNode,
			IMG_FALSE, (void *)NULL);
		if ((eResult == PVRSRV_OK) || (eResult == PVRSRV_ERROR_RETRY)) {
			MTKWriteBackFreqToRGX(psDevNode, ui32GPUFreq);
			if (eResult == PVRSRV_OK)
				PVRSRVDevicePostClockSpeedChange(psDevNode,
				IMG_FALSE, (void *)NULL);
		}
	}
	s_ui32GPUFreq = ui32GPUFreq;
}
}
EXPORT_SYMBOL(mtk_fdvfs_update_cur_freq);

PVRSRV_ERROR MTKMFGSystemInit(void)
{
	int i;
	PVRSRV_ERROR error;


#ifndef MTK_GPU_DVFS
	gpu_dvfs_enable = 0;
#else
	gpu_dvfs_enable = 1;


#ifndef ENABLE_COMMON_DVFS
	error = OSLockCreate(&ghDVFSLock);
	if (error != PVRSRV_OK) {
		PVR_DPF((PVR_DBG_ERROR, "Create DVFS Lock Failed"));
		goto ERROR;
	}

	error = OSLockCreate(&ghDVFSTimerLock);

	if (error != PVRSRV_OK)	{
		PVR_DPF((PVR_DBG_ERROR, "Create DVFS Timer Lock Failed"));
		goto ERROR;
	}

	g_iSkipCount = MTK_DEFER_DVFS_WORK_MS / MTK_DVFS_SWITCH_INTERVAL_MS;

	g_hDVFSTimer = OSAddTimer(MTKDVFSTimerFuncCB,
			(void *)NULL, MTK_DVFS_SWITCH_INTERVAL_MS);

	if (!g_hDVFSTimer) {
		PVR_DPF((PVR_DBG_ERROR, "Create DVFS Timer Failed"));
		goto ERROR;
	}

	if (OSEnableTimer(g_hDVFSTimer) == PVRSRV_OK)
		g_bTimerEnable = IMG_TRUE;

	boost_gpu_enable = 1;

	g_sys_dvfs_time_ms = 0;

	g_bottom_freq_id = mt_gpufreq_get_dvfs_table_num() - 1;
	gpu_bottom_freq = mt_gpufreq_get_frequency_by_level(g_bottom_freq_id);

	g_cust_boost_freq_id = mt_gpufreq_get_dvfs_table_num() - 1;

	gpu_cust_boost_freq =
	mt_gpufreq_get_frequency_by_level(g_cust_boost_freq_id);

	g_cust_upbound_freq_id = 0;

	gpu_cust_upbound_freq =
	mt_gpufreq_get_frequency_by_level(g_cust_upbound_freq_id);

	gpu_debug_enable = 0;

	mt_gpufreq_input_boost_notify_registerCB(MTKFreqInputBoostCB);
	mt_gpufreq_power_limit_notify_registerCB(MTKFreqPowerLimitCB);

	mtk_boost_gpu_freq_fp = MTKBoostGpuFreq;

	mtk_set_bottom_gpu_freq_fp = MTKSetBottomGPUFreq;

	mtk_custom_get_gpu_freq_level_count_fp = MTKCustomGetGpuFreqLevelCount;

	mtk_custom_boost_gpu_freq_fp = MTKCustomBoostGpuFreq;

	mtk_custom_upbound_gpu_freq_fp = MTKCustomUpBoundGpuFreq;

	mtk_get_custom_boost_gpu_freq_fp = MTKGetCustomBoostGpuFreq;

	mtk_get_custom_upbound_gpu_freq_fp = MTKGetCustomUpBoundGpuFreq;

	mtk_get_gpu_power_loading_fp = MTKGetPowerIndex;

	mtk_get_gpu_loading_fp = MTKGetGpuLoading;
	mtk_get_gpu_block_fp = MTKGetGpuBlock;
	mtk_get_gpu_idle_fp = MTKGetGpuIdle;
#else
#ifdef SUPPORT_PDVFS
	/* ged_dvfs_vsync_trigger_fp = MTKMFGOppUpdate; */
	/* turn-off GED loading based DVFS */
	ged_dvfs_cal_gpu_utilization_fp = MTKFakeGpuLoading;
	/* mt_gpufreq_power_limit_notify_registerCB( ); */
#else
	ged_dvfs_cal_gpu_utilization_fp = MTKCalGpuLoading;
	ged_dvfs_gpu_freq_commit_fp = MTKCommitFreqIdx;
#endif

#endif

#endif /* ifdef MTK_GPU_DVFS */


#ifdef CONFIG_MTK_HIBERNATION
	register_swsusp_restore_noirq_func(ID_M_GPU,
	gpu_pm_restore_noirq, NULL);
#endif

#if defined(MTK_USE_HW_APM)
	if (!g_pvRegsKM) {
		PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();

		if (psDevNode) {
			PVRSRV_RGXDEV_INFO *psDevInfo = psDevNode->pvDevice;

			PVRSRV_DEVICE_CONFIG *psDevConfig
				= psDevNode->psDevConfig;

			if (psDevConfig && (!g_pvRegsKM)) {
				gsRegsPBase = psDevConfig->sRegsCpuPBase;
				gsRegsPBase.uiAddr += 0xffe000;

				g_pvRegsKM =
				OSMapPhysToLin(gsRegsPBase, 0x1000, 0);

				PVR_DPF((PVR_DBG_ERROR,
				"g_pvRegsKM = 0x%p", g_pvRegsKM));
			}
		}
	}
#endif

	return PVRSRV_OK;

ERROR:
	MTKMFGSystemDeInit();

	return PVRSRV_ERROR_INIT_FAILURE;
}

void MTKMFGSystemDeInit(void)
{
#ifdef SUPPORT_PDVFS
	if (gpasOPPTable)
		OSFreeMem(gpasOPPTable);
#endif

#ifdef CONFIG_MTK_HIBERNATION
	unregister_swsusp_restore_noirq_func(ID_M_GPU);
#endif

	g_bExit = IMG_TRUE;

#ifdef MTK_GPU_DVFS
#ifndef ENABLE_COMMON_DVFS
	if (g_hDVFSTimer) {
		OSDisableTimer(g_hDVFSTimer);
		OSRemoveTimer(g_hDVFSTimer);
		g_hDVFSTimer = IMG_NULL;
	}

	if (ghDVFSLock) {
		OSLockDestroy(ghDVFSLock);
		ghDVFSLock = NULL;
	}

	if (ghDVFSTimerLock) {
		OSLockDestroy(ghDVFSTimerLock);
		ghDVFSTimerLock = NULL;
	}
#endif
#endif /* MTK_GPU_DVFS */

#ifdef MTK_CAL_POWER_INDEX
	g_pvRegsBaseKM = NULL;
#endif

#if defined(MTK_USE_HW_APM)
	if (g_pvRegsKM) {
		OSUnMapPhysToLin(g_pvRegsKM, 0x1000, 0);
		g_pvRegsKM = NULL;
	}
#endif
}


int MTKRGXDeviceInit(PVRSRV_DEVICE_CONFIG *psDevConfig)
{
#ifdef PVR_MAINLINE
	int err;
	unsigned long rate;

	if (!psDevConfig || !psDevConfig->pvOSDevice)
		return -ENODEV;
	g_pvr_dev = psDevConfig->pvOSDevice;
	g_mfg_keep_powered_for_bringup = true;
	dev_info(g_pvr_dev, "initializing MT6761 RGX power resources\n");
	g_mfg_clk = devm_clk_get(g_pvr_dev, "mfg");
	if (IS_ERR(g_mfg_clk)) {
		err = PTR_ERR(g_mfg_clk);
		dev_err(g_pvr_dev, "failed to get MFG clock: %d\n", err);
		return err;
	}
	g_mfgpll_clk = devm_clk_get(g_pvr_dev, "mfgpll");
	if (IS_ERR(g_mfgpll_clk)) {
		err = PTR_ERR(g_mfgpll_clk);
		dev_err(g_pvr_dev, "failed to get MFGPLL clock: %d\n", err);
		return err;
	}
	g_vcore_reg = devm_regulator_get(g_pvr_dev, "vcore");
	if (IS_ERR(g_vcore_reg)) {
		err = PTR_ERR(g_vcore_reg);
		dev_err(g_pvr_dev, "failed to get VCORE regulator: %d\n", err);
		return err;
	}

	/* Match the stock tree's lowest 390 MHz OPP for initial bring-up. */
	err = clk_set_rate(g_mfgpll_clk, 390000000);
	if (err) {
		dev_err(g_pvr_dev, "failed to set MFGPLL rate: %d\n", err);
		return err;
	}
	rate = clk_get_rate(g_mfgpll_clk);
	if (rate < 380000000 || rate > 400000000) {
		dev_err(g_pvr_dev, "unexpected MFGPLL rate: %lu Hz\n", rate);
		return -EINVAL;
	}
	/* MFG_SEL already selects mfgpll_ck in the MT6761 clock tree. */
	dev_info(g_pvr_dev, "MFGPLL set to %lu Hz (lowest stock OPP)\n",
		 rate);
#endif

#ifndef PVR_MAINLINE
	_mtk_ged_log = ged_log_buf_alloc(64, 64 * 32,
			GED_LOG_BUF_TYPE_RINGBUFFER, "PowerLog", "ppL");

	_track_ged_log = ged_log_buf_alloc(32, 32 * 32,
			GED_LOG_BUF_TYPE_RINGBUFFER, "RegStack", "RTrace");

	_mpu_ged_log = ged_log_buf_alloc(32, 32 * 32,
			GED_LOG_BUF_TYPE_RINGBUFFER, "GPUImport", "GImp");
#endif

#ifdef MTK_GPU_DVFS
	/* Only Enable buck to get cg & mtcmos */
	mt_gpufreq_voltage_enable_set(BUCK_ON);
#endif

#if !defined(MTK_BRINGUP) || defined(PVR_MAINLINE)
	/* Enable CG & mtcmos */
	err = MTKEnableMfgClock(IMG_TRUE);
	if (err)
		return err;
#endif
	if (psDevConfig && (!g_pvRegsKM)) {
		gsRegsPBase = psDevConfig->sRegsCpuPBase;
		gsRegsPBase.uiAddr += 0xffe000;
#if defined(MTK_USE_HW_APM)
		MTKInitHWAPM();
#endif
	} else
		PVR_DPF((PVR_DBG_ERROR,
		"psDevConfig = 0x%p, g_pvRegsKM = 0x%p",
		psDevConfig, g_pvRegsKM));

	/* 1.5+DDK support multiple user to query GPU utilization */
	/* Need Init here */
	if (g_RGXutilUser == NULL)
		SORgxGpuUtilStatsRegister(&g_RGXutilUser);

#if MTK_PM_SUPPORT && !defined(PVR_MAINLINE)
	MTKDisableMfgClock(IMG_TRUE);
#endif

	return 0;
}

int MTKRGXDeviceDeInit(PVRSRV_DEVICE_CONFIG *psDevConfig)
{
#ifdef PVR_MAINLINE
	int err = MTKDisableMfgClock(IMG_TRUE);

	g_pvr_dev = NULL;
	return err;
#else
	return 0;
#endif
}

#ifndef PVR_MAINLINE
void MTKSaveFrame(const char func_name[])
{
	ged_log_buf_print2(_track_ged_log, GED_LOG_ATTR_TIME, "%s", func_name);
}
EXPORT_SYMBOL(MTKSaveFrame);
#endif

void MTKFWDump(void)
{
	PVRSRV_DEVICE_NODE *psDevNode = MTKGetRGXDevNode();

	MTK_PVRSRVDebugRequestSetSilence(IMG_TRUE);
	PVRSRVDebugRequest(psDevNode, DEBUG_REQUEST_VERBOSITY_MAX, NULL, NULL);
	MTK_PVRSRVDebugRequestSetSilence(IMG_FALSE);
}
EXPORT_SYMBOL(MTKFWDump);

#if defined(MODULE)
int mtk_mfg_async_init(void)
#else
static int __init mtk_mfg_async_init(void)
#endif
{
	return 0;
}


#if defined(MODULE)
int mtk_mfg_2d_init(void)
#else
static int __init mtk_mfg_2d_init(void)
#endif
{
	return 0;
}


#ifndef ENABLE_COMMON_DVFS
module_param(gpu_loading, uint, 0644);
module_param(gpu_block, uint, 0644);
module_param(gpu_idle, uint, 0644);
module_param(gpu_dvfs_enable, uint, 0644);
module_param(boost_gpu_enable, uint, 0644);
module_param(gpu_dvfs_force_idle, uint, 0644);
module_param(gpu_dvfs_cb_force_idle, uint, 0644);
module_param(gpu_bottom_freq, uint, 0644);
module_param(gpu_cust_boost_freq, uint, 0644);
module_param(gpu_cust_upbound_freq, uint, 0644);
module_param(gpu_freq, uint, 0644);
#endif

module_param(gpu_power, uint, 0644);
module_param(gpu_debug_enable, uint, 0644);


#ifdef CONFIG_MTK_SEGMENT_TEST
module_param(efuse_mfg_enable, uint, 0644);
#endif
