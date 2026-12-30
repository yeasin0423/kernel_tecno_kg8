/*
 * Copyright (C) 2018 MediaTek, Inc.
 * Author: Wilma Wu <wilma.wu@mediatek.com>
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */
#include <linux/module.h>
#include <linux/regmap.h>
#include <linux/rtc.h>
#include <linux/sched/clock.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/irqdomain.h>
#include <linux/platform_device.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/of_irq.h>
#include <linux/kg8_trace.h>
#include <linux/io.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/mfd/mt6358/core.h>
#include <linux/mfd/mt6358/rtc_misc.h>
#if defined(CONFIG_MTK_PMIC_CHIP_MT6358)
#include <linux/mfd/mt6358/registers.h>
#elif defined(CONFIG_MTK_PMIC_CHIP_MT6359)
#include <linux/mfd/mt6359/registers.h>
#elif defined(CONFIG_MTK_PMIC_CHIP_MT6359P)
#include <linux/mfd/mt6359p/registers.h>
#elif defined(CONFIG_MTK_PMIC_CHIP_MT6390)
#include <linux/mfd/mt6390/registers.h>
#endif


#ifdef pr_fmt
#undef pr_fmt
#endif
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

/* we map HW YEA 0 (2000) to 1968 not 1970 because 2000 is the leap year */
#define RTC_MIN_YEAR		1968

/*
 * Reset to default date if RTC time is over 2038/1/19 3:14:7
 * Year (YEA)        : 1970 ~ 2037
 * Month (MTH)       : 1 ~ 12
 * Day of Month (DOM): 1 ~ 31
 */

#define RTC_DEFAULT_YEA		2010
#define RTC_DEFAULT_MTH		1
#define RTC_DEFAULT_DOM		1

/* Min, Hour, Dom... register offset to RTC_TC_SEC */
#define RTC_OFFSET_SEC		0
#define RTC_OFFSET_MIN		1
#define RTC_OFFSET_HOUR		2
#define RTC_OFFSET_DOM		3
#define RTC_OFFSET_DOW		4
#define RTC_OFFSET_MTH		5
#define RTC_OFFSET_YEAR		6
#define RTC_OFFSET_COUNT	7



#define RTC_DSN_ID				0x580
#define RTC_BBPU				0x8
#define RTC_IRQ_STA				0xa
#define RTC_IRQ_EN				0xc
#define RTC_AL_MASK				0x10
#define RTC_TC_SEC				0x12
#define RTC_AL_SEC				0x20
#define RTC_AL_MIN				0x22
#define RTC_AL_HOU				0x24
#define RTC_AL_DOM				0x26
#define RTC_AL_DOW				0x28
#define RTC_AL_MTH				0x2a
#define RTC_AL_YEA				0x2c
#define RTC_PDN1				0x34
#define RTC_PDN2				0x36
#define RTC_SPAR0				0x38
#define RTC_SPAR1				0x3a
#define RTC_WRTGR				0x42
#define RTC_OSC32CON			0x2e
#define RTC_POWERKEY1			0x30
#define RTC_POWERKEY2			0x32
#define RTC_PROT				0x3c
#define RTC_CON					0x44

#define RTC_AL_SEC_MASK			0x3f
#define RTC_AL_MIN_MASK			0x3f
#define RTC_AL_HOU_MASK			0x1f
#define RTC_AL_DOM_MASK			0x1f
#define RTC_AL_DOW_MASK			0x7
#define RTC_AL_MTH_MASK			0xf
#define RTC_AL_YEA_MASK			0x7f

#define RTC_PWRON_SEC_MASK		0x3f
#define RTC_PWRON_MIN_MASK		0x3f
#define RTC_PWRON_HOU_MASK		0x7c0
#define RTC_PWRON_DOM_MASK		0xf800
#define RTC_PWRON_MTH_MASK		0xf
#define RTC_PWRON_YEA_MASK		0x7f00
#define RTC_PWRON_SEC_SHIFT		0x0
#define RTC_PWRON_MIN_SHIFT		0x0
#define RTC_PWRON_HOU_SHIFT		0x6
#define RTC_PWRON_DOM_SHIFT		0xb
#define RTC_PWRON_MTH_SHIFT		0x0
#define RTC_PWRON_YEA_SHIFT		0x8

#define	RTC_IRQ_EN_AL			BIT(0)

#define RTC_BBPU_KEY			0x4300
#define RTC_BBPU_CBUSY			BIT(6)
#define RTC_BBPU_RELOAD			BIT(5)
#define RTC_BBPU_CLR			BIT(1)
#define RTC_BBPU_PWREN			BIT(0)

#define RTC_AL_MASK_DOW			BIT(4)

#define RTC_GPIO_USER_MASK		0x1f00
#define RTC_PDN1_PWRON_TIME		BIT(7)
#define RTC_PDN2_PWRON_LOGO		BIT(15)


#define RTC_CON_F32KOB			BIT(5)

#define RTC_OSC32CON_UNLOCK1	0x1a57
#define RTC_OSC32CON_UNLOCK2	0x2b68
#define RTC_EMBCK_SRC_SEL		BIT(8)

#define RTC_K_EOSC_RSV_0		BIT(8)
#define RTC_K_EOSC_RSV_1		BIT(9)
#define RTC_K_EOSC_RSV_2		BIT(10)

#define RTC_BBPU_2SEC_EN		BIT(8)
#define RTC_BBPU_AUTO_PDN_SEL	BIT(6)

#define RTC_RG_EOSC_CALI_TD_MASK	7
#define RTC_RG_EOSC_CALI_TD_SHIFT	5

#define IPIMB


enum rtc_spare_enum {
	RTC_FGSOC = 0,
	RTC_ANDROID,
	RTC_FAC_RESET,
	RTC_BYPASS_PWR,
	RTC_PWRON_TIME,
	RTC_FAST_BOOT,
	RTC_KPOC,
	RTC_DEBUG,
	RTC_PWRON_AL,
	RTC_UART,
	RTC_AUTOBOOT,
	RTC_PWRON_LOGO,
	RTC_32K_LESS,
	RTC_LP_DET,
	RTC_FG_INIT,
	#ifdef OPLUS_BUG_STABILITY
	/* Bin.Li@EXP.BSP.bootloader.bootflow, 2017/05/24,, Add for /panic mode/silence mode/meta mode/SAU mode */
	RTC_REBOOT_KERNEL, // 15
	RTC_SILENCE_BOOT,//16
	RTC_META_BOOT,//17
	RTC_SAU_BOOT,//18
	#endif /* OPLUS_BUG_STABILITY */
	#ifdef OPLUS_BUG_STABILITY
	/* Qiao.Hu@EXP.BSP.BaseDrv.CHG.Basic, 2017/08/02, Add for charger memory electricity */
	RTC_OPPO_BATTERY,//19
	#endif /* OPLUS_BUG_STABILITY */
#ifdef OPLUS_BUG_STABILITY
	RTC_FACTORY_BOOT,
#endif /* OPLUS_BUG_STABILITY */
#ifdef OPLUS_BUG_STABILITY
	RTC_SENSOR_CAUSE_PANIC,
#endif /* OPLUS_BUG_STABILITY */
	RTC_SAFE_BOOT,
#ifdef OPLUS_FEATURE_AGINGTEST
	RTC_AGINGTEST_BOOT,
#endif /*OPLUS_FEATURE_AGINGTEST */
#ifdef OPLUS_BUG_STABILITY
	RTC_EDL_BOOT,
#endif /* OPLUS_BUG_STABILITY */
	RTC_SPAR_NUM
};

enum rtc_reg_set {
	RTC_REG,
	RTC_MASK,
	RTC_SHIFT
};

u16 rtc_spare_reg[RTC_SPAR_NUM][3] = {
	{RTC_AL_MTH, 0xff, 8},
	{RTC_PDN1, 0xf, 0},
	{RTC_PDN1, 0x3, 4},
	{RTC_PDN1, 0x1, 6},
	{RTC_PDN1, 0x1, 7},
	{RTC_PDN1, 0x1, 13},
	{RTC_PDN1, 0x1, 14},
	{RTC_PDN1, 0x1, 15},
	{RTC_PDN2, 0x1, 4},
	{RTC_PDN2, 0x3, 5},
	{RTC_PDN2, 0x1, 7},
	{RTC_PDN2, 0x1, 15},
	{RTC_SPAR0, 0x1, 6},
	{RTC_SPAR0, 0x1, 7},
	{RTC_AL_HOU, 0xff, 8},
#ifdef OPLUS_BUG_STABILITY
/* Bin.Li@EXP.BSP.bootloader.bootflow, 2017/05/24,, Add for /panic mode/silence mode/meta mode/SAU mode */
	{RTC_SPAR0, 0x1, 8},
	{RTC_SPAR0, 0x1, 9},
	{RTC_SPAR0, 0x1, 10},
	{RTC_SPAR0, 0x1, 11},
#endif /* OPLUS_BUG_STABILITY */
	#ifdef OPLUS_BUG_STABILITY
	/* Qiao.Hu@EXP.BSP.BaseDrv.CHG.Basic, 2017/08/02, Add for charger memory electricity */
	{RTC_AL_DOW, 0xff, 8},//battery electricity
	#endif /* OPLUS_BUG_STABILITY */
#ifdef OPLUS_BUG_STABILITY
	{RTC_SPAR0, 0x1, 12},
#endif /* OPLUS_BUG_STABILITY */
#ifdef OPLUS_BUG_STABILITY
	{RTC_SPAR0, 0x1, 13},
#endif /* OPLUS_BUG_STABILITY */
#ifdef OPLUS_BUG_STABILITY
	{RTC_SPAR0, 0x1, 15},
#ifdef OPLUS_FEATURE_AGINGTEST
	{RTC_SPAR0, 0x01, 14},
#endif /*OPLUS_FEATURE_AGINGTEST */
	{RTC_AL_DOW, 0x1, 15},
#endif /* OPLUS_BUG_STABILITY */
};

/*
 * RTC_PDN1:
 *     bit 0 - 3  : Android bits
 *     bit 4 - 5  : Recovery bits (0x10: factory data reset)
 *     bit 6      : Bypass PWRKEY bit
 *     bit 7      : Power-On Time bit
 *     bit 8      : RTC_GPIO_USER_WIFI bit
 *     bit 9      : RTC_GPIO_USER_GPS bit
 *     bit 10     : RTC_GPIO_USER_BT bit
 *     bit 11     : RTC_GPIO_USER_FM bit
 *     bit 12     : RTC_GPIO_USER_PMIC bit
 *     bit 13     : Fast Boot
 *     bit 14	  : Kernel Power Off Charging
 *     bit 15     : Debug bit
 */

/*
 * RTC_PDN2:
 *     bit 0 - 3 : MTH in power-on time
 *     bit 4     : Power-On Alarm bit
 *     bit 5 - 6 : UART bits
 *     bit 7     : POWER DROP AUTO BOOT bit
 *     bit 8 - 14: YEA in power-on time
 *     bit 15    : Power-On Logo bit
 */

/*
 * RTC_SPAR0:
 *     bit 0 - 5 : SEC in power-on time
 *     bit 6	 : 32K less bit. True:with 32K, False:Without 32K
 *     bit 7     : Low power detected in preloader
 *     bit 8 - 15: reserved bits
 */

/*
 * RTC_SPAR1:
 *     bit 0 - 5  : MIN in power-on time
 *     bit 6 - 10 : HOU in power-on time
 *     bit 11 - 15: DOM in power-on time
 */


/*
 * RTC_NEW_SPARE0: RTC_AL_HOU bit8~15
 *	   bit 8 ~ 14 : Fuel Gauge
 *     bit 15     : reserved bits
 */

/*
 * RTC_NEW_SPARE1: RTC_AL_DOM bit8~15
 *	   bit 8 ~ 15 : reserved bits
 */

/*
 * RTC_NEW_SPARE2: RTC_AL_DOW bit8~15
 *	   bit 8 ~ 15 : reserved bits
 */

/*
 * RTC_NEW_SPARE3: RTC_AL_MTH bit8~15
 *	   bit 8 ~ 15 : reserved bits
 */

static u16 rtc_alarm_reg[RTC_OFFSET_COUNT][3] = {
	{RTC_AL_SEC, RTC_AL_SEC_MASK, 0},
	{RTC_AL_MIN, RTC_AL_MIN_MASK, 0},
	{RTC_AL_HOU, RTC_AL_HOU_MASK, 0},
	{RTC_AL_DOM, RTC_AL_DOM_MASK, 0},
	{RTC_AL_DOW, RTC_AL_DOW_MASK, 0},
	{RTC_AL_MTH, RTC_AL_MTH_MASK, 0},
	{RTC_AL_YEA, RTC_AL_YEA_MASK, 0},
};

static u16 rtc_pwron_reg[RTC_OFFSET_COUNT][3] = {
	{RTC_SPAR0, RTC_PWRON_SEC_MASK, RTC_PWRON_SEC_SHIFT},
	{RTC_SPAR1, RTC_PWRON_MIN_MASK, RTC_PWRON_MIN_SHIFT},
	{RTC_SPAR1, RTC_PWRON_HOU_MASK, RTC_PWRON_HOU_SHIFT},
	{RTC_SPAR1, RTC_PWRON_DOM_MASK, RTC_PWRON_DOM_SHIFT},
	{0, 0, 0},
	{RTC_PDN2, RTC_PWRON_MTH_MASK, RTC_PWRON_MTH_SHIFT},
	{RTC_PDN2, RTC_PWRON_YEA_MASK, RTC_PWRON_YEA_SHIFT},
};

struct mtk_rtc_compat_data {
	void (*enable_eosc_cali)(void);
};

struct mt6358_misc {
	struct device		*dev;
	spinlock_t	lock;
	struct regmap		*regmap;
	u32			addr_base;
	const struct mtk_rtc_compat_data	*variant;
};

static struct mt6358_misc *rtc_misc;
#ifdef IPIMB
struct regmap *pmic_regmap;
#endif

static void mtk_rtc_enable_k_eosc_revised(void);

static const struct mtk_rtc_compat_data mt6359p_cdata = {
	.enable_eosc_cali = mtk_rtc_enable_k_eosc_revised,
};

static int rtc_eosc_cali_td;
static int dcxo_switch;
module_param(rtc_eosc_cali_td, int, 0664);


static int rtc_read(unsigned int reg, unsigned int *val)
{
	return regmap_read(rtc_misc->regmap, rtc_misc->addr_base + reg, val);
}

static int rtc_write(unsigned int reg, unsigned int val)
{
	return regmap_write(rtc_misc->regmap, rtc_misc->addr_base + reg, val);
}

static int rtc_update_bits(unsigned int reg,
		       unsigned int mask, unsigned int val)
{
	return regmap_update_bits(rtc_misc->regmap,
			rtc_misc->addr_base + reg, mask, val);
}

static int rtc_field_read(unsigned int reg,
		       unsigned int mask, unsigned int shift, unsigned int *val)
{
	int ret;
	unsigned int reg_val = 0;

	ret = rtc_read(reg, &reg_val);
	if (ret != 0)
		return ret;

	reg_val &= mask;
	reg_val >>= shift;
	*val = reg_val;

	return ret;
}

static int rtc_busy_wait(void)
{
	unsigned long long timeout = sched_clock() + 500000000;
	int ret;
	unsigned int bbpu = 0;
	u32 pwrkey1 = 0, pwrkey2 = 0, sec = 0;

	do {
		ret = rtc_read(RTC_BBPU, &bbpu);
		if (ret < 0)
			break;
		if ((bbpu & RTC_BBPU_CBUSY) == 0)
			break;
		else if (sched_clock() > timeout) {
			rtc_read(RTC_BBPU, &bbpu);
			rtc_read(RTC_POWERKEY1, &pwrkey1);
			rtc_read(RTC_POWERKEY2, &pwrkey2);
			rtc_read(RTC_TC_SEC, &sec);
			pr_err("%s, wait cbusy timeout, %x, %x, %x, %d\n",
				__func__, bbpu, pwrkey1, pwrkey2, sec);
			ret = -ETIMEDOUT;
			break;
		}
	} while (1);

	return ret;
}

static int rtc_write_trigger(void)
{
	int ret;

	ret = rtc_write(RTC_WRTGR, 1);
	if (ret < 0)
		return ret;

	return rtc_busy_wait();
}

/*
 * KG8 reboot/poweroff progress trace.
 *
 * RTC_AL_DOW[15:8] (RTC_NEW_SPARE2) and RTC_AL_DOM[15:8] (RTC_NEW_SPARE1)
 * are reserved bits on MT6358 in this build and are battery backed, so they
 * keep the last shutdown stage and the device-name hash across a reset (or a
 * battery pull).  RTC_SPAR0[15:8] is NOT used: the bootloader overwrites it
 * with 0x05 on every boot.
 * /proc/kg8_reboot_trace decodes them after the next boot.
 */
static u8 kg8_saved_stage;
static u8 kg8_saved_dev;

u8 kg8_trace_get_stage(void)
{
	unsigned int v = 0;

	if (!rtc_misc)
		return 0;
	if (rtc_field_read(RTC_AL_DOW, 0xff00, 8, &v))
		return 0;
	return (u8)v;
}
EXPORT_SYMBOL(kg8_trace_get_stage);

void kg8_trace_stage(u8 stage)
{
	if (!rtc_misc)
		return;
	rtc_update_bits(RTC_AL_DOW, 0xff00, ((unsigned int)stage) << 8);
	rtc_write_trigger();
}
EXPORT_SYMBOL(kg8_trace_stage);

u8 kg8_trace_get_dev(void)
{
	unsigned int v = 0;

	if (!rtc_misc)
		return 0;
	if (rtc_field_read(RTC_AL_DOM, 0xff00, 8, &v))
		return 0;
	return (u8)v;
}
EXPORT_SYMBOL(kg8_trace_get_dev);

void kg8_trace_dev(u8 hash)
{
	if (!rtc_misc)
		return;
	rtc_update_bits(RTC_AL_DOM, 0xff00, ((unsigned int)hash) << 8);
	rtc_write_trigger();
}
EXPORT_SYMBOL(kg8_trace_dev);

static const char *kg8_trace_stage_name(u8 stage)
{
	switch (stage) {
	case KG8_TR_NONE: return "NONE";
	case KG8_TR_SYS_REBOOT: return "SYS_REBOOT (reboot syscall)";
	case KG8_TR_RESTART_PREPARE: return "RESTART_PREPARE";
	case KG8_TR_NOTIFIER_DONE: return "RESTART_NOTIFIER_DONE";
	case KG8_TR_UMH_DISABLED: return "USERMODEHELPER_DISABLED";
	case KG8_TR_DEVSHUT_ENTER: return "DEVICE_SHUTDOWN_ENTER";
	case KG8_TR_DEVSHUT_PROBED: return "DEVICE_SHUTDOWN_WAIT_PROBE_DONE";
	case KG8_TR_DEVSHUT_BLOCKED: return "DEVICE_SHUTDOWN_PROBING_BLOCKED";
	case KG8_TR_DEVSHUT_CPUFREQ: return "DEVICE_SHUTDOWN_CPUFREQ_SUSPENDED";
	case KG8_TR_DEVSHUT_DONE: return "DEVICE_SHUTDOWN_DONE";
	case KG8_TR_DEVSHUT_DEV: return "DEVICE_SHUTDOWN_IN_CALLBACK";
	case KG8_TR_DEVSHUT_DEV_DONE: return "DEVICE_SHUTDOWN_CALLBACK_DONE";
	case KG8_TR_DEVSHUT_PRE_LOCK: return "DEVICE_SHUTDOWN_PRE_LOCK";
	case KG8_TR_DEVSHUT_POST_PARENT_LOCK: return "DEVICE_SHUTDOWN_POST_PARENT_LOCK";
	case KG8_TR_DEVSHUT_POST_DEV_LOCK: return "DEVICE_SHUTDOWN_POST_DEV_LOCK";
	case KG8_TR_DEVSHUT_POST_PM_BARRIER: return "DEVICE_SHUTDOWN_POST_PM_BARRIER";
	case KG8_TR_DEVSHUT_ITER_DONE: return "DEVICE_SHUTDOWN_ITER_DONE";
	case KG8_TR_WAIT_PROBE_ENTER: return "WAIT_FOR_DEVICE_PROBE_ENTER";
	case KG8_TR_WAIT_PROBE_FLUSHED: return "WAIT_FOR_DEVICE_PROBE_DEFERRED_FLUSHED";
	case KG8_TR_WAIT_PROBE_PROBING: return "WAIT_FOR_DEVICE_PROBE_WAITING_PROBE_COUNT";
	case KG8_TR_WAIT_PROBE_COUNT0: return "WAIT_FOR_DEVICE_PROBE_ASYNC_WAIT";
	case KG8_TR_WAIT_PROBE_ASYNC_DONE: return "WAIT_FOR_DEVICE_PROBE_DONE";
	case KG8_TR_DEFERRED_WORK: return "DEFERRED_PROBE_WORK";
	case KG8_TR_MIGRATE: return "MIGRATE_TO_REBOOT_CPU";
	case KG8_TR_SYSCORE: return "SYSCORE_SHUTDOWN";
	case KG8_TR_SYSCORE_DONE: return "SYSCORE_SHUTDOWN_DONE";
	case KG8_TR_MACHINE_RESTART: return "MACHINE_RESTART";
	case KG8_TR_RESTART_RETURNED: return "MACHINE_RESTART_RETURNED";
	case KG8_TR_ARCH_RESET: return "ARCH_RESET";
	case KG8_TR_WDAPI_ERR: return "WD_API_ERROR";
	case KG8_TR_WD_SW_RESET: return "WD_SW_RESET";
	case KG8_TR_WD_SW_RESET_RETURNED: return "WD_SW_RESET_RETURNED";
	case KG8_TR_WDT_ARCH_RESET: return "WDT_ARCH_RESET";
	case KG8_TR_WDT_BEFORE_PWRAP: return "WDT_RESET_BEFORE_PWRAP_DISABLE";
	case KG8_TR_SHUTDOWN_PREPARE: return "SHUTDOWN_PREPARE";
	case KG8_TR_POWEROFF_ENTER: return "POWEROFF_ENTER";
	case KG8_TR_MACHINE_POWER_OFF: return "MACHINE_POWER_OFF";
	case KG8_TR_PM_POWER_OFF: return "MT_POWER_OFF";
	case KG8_TR_PM_POWER_OFF_DONE: return "MT_POWER_OFF_DONE";
	case KG8_TR_POWEROFF_RETURNED: return "MACHINE_POWER_OFF_RETURNED";
	case KG8_TR_KERNEL_HALT: return "KERNEL_HALT";
	case KG8_TR_MACHINE_HALT: return "MACHINE_HALT";
	default: return "UNKNOWN";
	}
}

static int kg8_trace_proc_show(struct seq_file *m, void *v)
{
	unsigned int spar0 = 0, aldow = 0, aldom = 0;
	char name[64], cand[256];
	int i, n, matches;

	if (rtc_misc) {
		rtc_read(RTC_SPAR0, &spar0);
		rtc_read(RTC_AL_DOW, &aldow);
		rtc_read(RTC_AL_DOM, &aldom);
	}

	seq_printf(m, "stage=0x%02x (%s)\n", kg8_saved_stage,
		   kg8_trace_stage_name(kg8_saved_stage));
	seq_printf(m, "dev_hash=0x%02x\n", kg8_saved_dev);
	matches = kg8_trace_hash_names(kg8_saved_dev, cand, sizeof(cand));
	if (matches)
		seq_printf(m, "dev_name=%s (hash matches %d)\n",
			   cand, matches);
	else
		seq_puts(m, "dev_name=?\n");
	seq_printf(m, "raw_spar0=0x%04x raw_al_dow=0x%04x raw_al_dom=0x%04x\n",
		   spar0, aldow, aldom);

	n = kg8_trace_shutdown_dev_count();
	seq_printf(m, "shutdown_devices=%d\n", n);
	for (i = 0; i < n && i < 255; i++) {
		if (!kg8_trace_shutdown_dev_name(i, name, sizeof(name)))
			seq_printf(m, "[%d] 0x%02x %s%s\n", i,
				   kg8_dev_hash(name), name,
				   kg8_dev_hash(name) == kg8_saved_dev ?
				   " *" : "");
	}
	return 0;
}

static int kg8_trace_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, kg8_trace_proc_show, NULL);
}

static ssize_t kg8_trace_proc_write(struct file *file, const char __user *ubuf,
				    size_t count, loff_t *ppos)
{
	/* Writing anything clears the recorded trace. */
	kg8_trace_stage(0);
	kg8_trace_dev(0);
	kg8_saved_stage = 0;
	kg8_saved_dev = 0;
	return count;
}

static const struct file_operations kg8_trace_fops = {
	.open = kg8_trace_proc_open,
	.read = seq_read,
	.write = kg8_trace_proc_write,
	.llseek = seq_lseek,
	.release = single_release,
};

static void kg8_trace_snapshot(void)
{
	kg8_saved_stage = kg8_trace_get_stage();
	kg8_saved_dev = kg8_trace_get_dev();
}

static int mtk_rtc_get_spare_register(enum rtc_spare_enum cmd)
{
	unsigned int tmp_val = 0;
	int ret = -EINVAL;

	if (cmd >= 0 && cmd < RTC_SPAR_NUM) {

		ret = rtc_field_read(rtc_spare_reg[cmd][RTC_REG],
				rtc_spare_reg[cmd][RTC_MASK]
					<< rtc_spare_reg[cmd][RTC_SHIFT],
				rtc_spare_reg[cmd][RTC_SHIFT],
				&tmp_val);

		if (ret < 0)
			goto exit;

		pr_notice("%s: cmd[%d], get rg[0x%x, 0x%x , %d] = 0x%x\n",
			      __func__, cmd,
				  rtc_spare_reg[cmd][RTC_REG],
			      rtc_spare_reg[cmd][RTC_MASK],
			      rtc_spare_reg[cmd][RTC_SHIFT], tmp_val);

		return tmp_val;
	}

exit:
	return ret;
}

static void mtk_rtc_set_spare_register(enum rtc_spare_enum cmd, u16 val)
{
	u32 tmp_val = 0;
	int ret;

	if (cmd >= 0 && cmd < RTC_SPAR_NUM) {

		pr_notice("%s: cmd[%d], set rg[0x%x, 0x%x , %d] = 0x%x\n",
				  __func__, cmd,
			      rtc_spare_reg[cmd][RTC_REG],
			      rtc_spare_reg[cmd][RTC_MASK],
			      rtc_spare_reg[cmd][RTC_SHIFT], val);

		tmp_val = ((val & rtc_spare_reg[cmd][RTC_MASK])
					<< rtc_spare_reg[cmd][RTC_SHIFT]);
		ret = rtc_update_bits(rtc_spare_reg[cmd][RTC_REG],
				rtc_spare_reg[cmd][RTC_MASK]
					<< rtc_spare_reg[cmd][RTC_SHIFT],
				tmp_val);
		if (ret < 0)
			goto exit;
		ret = rtc_write_trigger();
		if (ret < 0)
			goto exit;
	}
	return;
exit:
	pr_err("%s error\n", __func__);
}

int get_rtc_spare_fg_value(void)
{
	/* RTC_AL_HOU bit8~14 */
	u16 temp;
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	temp = mtk_rtc_get_spare_register(RTC_FGSOC);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	return temp;
}

int set_rtc_spare_fg_value(int val)
{
	/* RTC_AL_HOU bit8~14 */
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_FGSOC, val);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	return 0;
}

int get_rtc_spare0_fg_value(void)
{
	u16 temp;
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	temp = mtk_rtc_get_spare_register(RTC_FG_INIT);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	return temp;
}

int set_rtc_spare0_fg_value(int val)
{
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_FG_INIT, val);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	return 0;
}

bool crystal_exist_status(void)
{
	unsigned long flags;
	u16 ret;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	ret = mtk_rtc_get_spare_register(RTC_32K_LESS);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	if (ret)
		return true;
	else
		return false;
}
EXPORT_SYMBOL(crystal_exist_status);


static void mtk_rtc_set_gpio_32k_status(u16 user, bool enable)
{
	unsigned int pdn1 = 0;
	int ret;

	if (enable)
		pdn1 = (1U << user);
	ret = rtc_update_bits(RTC_PDN1, (1U << user), pdn1);
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	if (enable) {
		ret = rtc_update_bits(RTC_CON, RTC_CON_F32KOB, 0);
		if (ret < 0)
			goto exit;
	} else {
		ret = rtc_field_read(RTC_PDN1,
				RTC_GPIO_USER_MASK, RTC_GPIO_USER_WIFI, &pdn1);
		if (ret < 0)
			goto exit;
		/* disable 32K export if there are no RTC_GPIO users */
		if (!pdn1) {
			ret = rtc_update_bits(RTC_CON,
						RTC_CON_F32KOB,	RTC_CON_F32KOB);
			if (ret < 0)
				goto exit;
		}
	}

	pr_notice("RTC_GPIO user %d enable = %d 32k (0x%x)\n",
		user, enable, pdn1);
	return;

exit:
	pr_err("%s error\n", __func__);
}

void rtc_gpio_enable_32k(enum rtc_gpio_user_t user)
{
	unsigned long flags;

	pr_notice("%s: user = %d\n", __func__, user);

	if (user < RTC_GPIO_USER_WIFI || user > RTC_GPIO_USER_PMIC)
		return;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_gpio_32k_status(user, true);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}
EXPORT_SYMBOL(rtc_gpio_enable_32k);

void rtc_gpio_disable_32k(enum rtc_gpio_user_t user)
{
	unsigned long flags;

	pr_notice("%s: user = %d\n", __func__, user);

	if (user < RTC_GPIO_USER_WIFI || user > RTC_GPIO_USER_PMIC)
		return;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_gpio_32k_status(user, false);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}
EXPORT_SYMBOL(rtc_gpio_disable_32k);

static void mtk_rtc_clear_pwron_alarm(void)
{
	u16 data[RTC_OFFSET_COUNT];
	int ret, i;

	pr_err("%s\n", __func__);

	data[RTC_OFFSET_SEC] = 0;
	data[RTC_OFFSET_MIN] = 0;
	data[RTC_OFFSET_HOUR] = 0;
	data[RTC_OFFSET_DOM] =
		((RTC_DEFAULT_DOM << RTC_PWRON_DOM_SHIFT) & RTC_PWRON_DOM_MASK);
	data[RTC_OFFSET_MTH] =
		((RTC_DEFAULT_MTH << RTC_PWRON_MTH_SHIFT) & RTC_PWRON_MTH_MASK);
	data[RTC_OFFSET_YEAR] =
		(((RTC_DEFAULT_YEA - RTC_MIN_YEAR) << RTC_PWRON_YEA_SHIFT)
		& RTC_PWRON_YEA_MASK);

	for (i = RTC_OFFSET_SEC; i < RTC_OFFSET_COUNT; i++) {
		if (i == RTC_OFFSET_DOW)
			continue;
		ret = rtc_update_bits(rtc_pwron_reg[i][RTC_REG],
					rtc_pwron_reg[i][RTC_MASK], data[i]);
		if (ret < 0)
			goto exit;
		ret = rtc_write_trigger();
		if (ret < 0)
			goto exit;
	}

	ret = rtc_update_bits(RTC_PDN1, RTC_PDN1_PWRON_TIME, 0);
	if (ret < 0)
		goto exit;
	ret = rtc_update_bits(RTC_PDN2, RTC_PDN2_PWRON_LOGO, 0);
	if (ret < 0)
		goto exit;

	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	return;

exit:
	pr_err("%s error\n", __func__);
}

static void mtk_rtc_clear_alarm(void)
{
	unsigned int irqsta;
	u16 data[RTC_OFFSET_COUNT];
	int i, ret;

	ret = rtc_update_bits(RTC_IRQ_EN, RTC_IRQ_EN_AL, 0);
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	ret = rtc_read(RTC_IRQ_STA, &irqsta);	/* read clear */
	if (ret < 0)
		goto exit;

	data[RTC_OFFSET_SEC] = 0;
	data[RTC_OFFSET_MIN] = 0;
	data[RTC_OFFSET_HOUR] = 0;
	data[RTC_OFFSET_DOM] = RTC_DEFAULT_DOM & RTC_AL_DOM_MASK;
	data[RTC_OFFSET_MTH] = RTC_DEFAULT_MTH & RTC_AL_MTH_MASK;
	data[RTC_OFFSET_YEAR] =
		((RTC_DEFAULT_YEA - RTC_MIN_YEAR) & RTC_AL_YEA_MASK);

	for (i = RTC_OFFSET_SEC; i < RTC_OFFSET_COUNT; i++) {
		if (i == RTC_OFFSET_DOW)
			continue;
		ret = rtc_update_bits(rtc_alarm_reg[i][RTC_REG],
					rtc_alarm_reg[i][RTC_MASK], data[i]);
		if (ret < 0)
			goto exit;
	}

	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	return;
exit:
	pr_err("%s error\n", __func__);
}

void rtc_mark_recovery(void)
{
	unsigned long flags;

	pr_notice("%s\n", __func__);

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_FAC_RESET, 0x1);
	/* Clear alarm setting when doing factory recovery. */
	mtk_rtc_clear_pwron_alarm();
	mtk_rtc_clear_alarm();
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void rtc_mark_kpoc(void)
{
	unsigned long flags;

	pr_notice("%s\n", __func__);

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_KPOC, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void rtc_mark_fast(void)
{
	unsigned long flags;

	pr_notice("%s\n", __func__);

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_FAST_BOOT, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

#ifdef OPLUS_BUG_STABILITY
/* Bin.Li@EXP.BSP.bootloader.bootflow, 2017/05/24,, Add for /panic mode/silence mode/meta mode/SAU mode */
void oppo_rtc_mark_reboot_kernel(void)
{
	unsigned long flags;

	pr_notice("oppo_rtc_mark_reboot_kernel\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_REBOOT_KERNEL, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}


void oppo_rtc_mark_silence(void)
{
	unsigned long flags;

	pr_notice("oppo_rtc_mark_silence\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_SILENCE_BOOT, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void oppo_rtc_mark_meta(void)
{
	unsigned long flags;

	pr_notice("oppo_rtc_mark_meta\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_META_BOOT, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void oppo_rtc_mark_sau(void)
{
	unsigned long flags;

	pr_notice("rtc_mark_sau\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_SAU_BOOT, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

#ifdef OPLUS_FEATURE_AGINGTEST
void oppo_rtc_mark_agingtest(void)
{
	unsigned long flags;

	pr_notice("rtc_mark_agingtest\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_AGINGTEST_BOOT, 0x01);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}
#endif /*OPLUS_FEATURE_AGINGTEST */

void oppo_rtc_mark_factory(void)
{
	unsigned long flags;

	pr_notice("rtc_mark_factory\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_FACTORY_BOOT, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void oppo_rtc_mark_safe(void)
{
	unsigned long flags;

	pr_notice("rtc_mark_safe\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_SAFE_BOOT, 0x01);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void oppo_rtc_mark_edl(void)
{
	unsigned long flags;

	pr_notice("rtc_mark_edl\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_EDL_BOOT, 0x01);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

void oppo_rtc_mark_sensor_cause_panic(void)
{
	unsigned long flags;

	pr_notice("rtc mark sensor i2c cause panic\n");
	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_SENSOR_CAUSE_PANIC, 0x1);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

int oppo_get_rtc_sensor_cause_panic_value(void)
{
	u16 temp;
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	temp = mtk_rtc_get_spare_register(RTC_SENSOR_CAUSE_PANIC);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	return temp;
}

void oppo_clear_rtc_sensor_cause_panic(void)
{
	unsigned long flags = 0;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_SENSOR_CAUSE_PANIC, 0x0);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}

u16  is_kernel_panic_reboot(void)
{
	/* RTC_SPAR0 bit8 */
	u16 temp;
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	temp = mtk_rtc_get_spare_register(RTC_REBOOT_KERNEL);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	if(temp != 0)
	 	return 1;
	else
		return 0;
}
void  hal_rtc_clear_spar0_bit8(void)
{
	unsigned long flags;

	spin_lock_irqsave(&rtc_misc->lock, flags);
	mtk_rtc_set_spare_register(RTC_REBOOT_KERNEL, 0x0);
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
}
#endif/* OPLUS_BUG_STABILITY */

static int pmic_config_interface(unsigned int RegNum, unsigned int val,
			    unsigned int MASK, unsigned int SHIFT)
{
	int ret = 0;

#ifdef IPIMB
	ret = regmap_update_bits(pmic_regmap, RegNum,
				(MASK << SHIFT), (val << SHIFT));
#else
	ret = regmap_update_bits(rtc_misc->regmap, RegNum,
				(MASK << SHIFT), (val << SHIFT));
#endif
	if (ret) {
		pr_notice("[%s]ret=%d Reg=0x%x val=0x%x MASK=0x%x SHIFT=%d\n",
			__func__, ret, RegNum, val, MASK, SHIFT);
		return ret;
	}

	return ret;
}

void rtc_enable_32k1v8_1(void)
{
#if defined(CONFIG_MTK_PMIC_CHIP_MT6390)
	unsigned int reg_val = 0;
	int ret;

#ifdef IPIMB
	ret = regmap_read(pmic_regmap, PMIC_SWCID_ADDR, &reg_val);
#else
	ret = regmap_read(rtc_misc->regmap, PMIC_SWCID_ADDR, &reg_val);
#endif
	if (ret < 0)
		return;
	else if (((reg_val >> PMIC_SWCID_SHIFT) & PMIC_SWCID_MASK) == 0x90) {
		pmic_config_interface(PMIC_XO_RESERVED3_ADDR, 1,
					PMIC_XO_RESERVED3_MASK,
					PMIC_XO_RESERVED3_SHIFT);
		pmic_config_interface(PMIC_RG_RTC_32K1V8_1_SEL_ADDR, 0,
					PMIC_RG_RTC_32K1V8_1_SEL_MASK,
					PMIC_RG_RTC_32K1V8_1_SEL_SHIFT);
		pmic_config_interface(PMIC_RG_RTC32K_1V8_1_PDN_ADDR, 0,
					PMIC_RG_RTC32K_1V8_1_PDN_MASK,
					PMIC_RG_RTC32K_1V8_1_PDN_SHIFT);
	}
#endif
}

void rtc_disable_32k1v8_1(void)
{
#if defined(CONFIG_MTK_PMIC_CHIP_MT6390)
	unsigned int reg_val = 0;
	int ret;

#ifdef IPIMB
	ret = regmap_read(pmic_regmap, PMIC_SWCID_ADDR, &reg_val);
#else
	ret = regmap_read(rtc_misc->regmap, PMIC_SWCID_ADDR, &reg_val);
#endif
	if (ret < 0)
		return;
	else if (((reg_val >> PMIC_SWCID_SHIFT) & PMIC_SWCID_MASK) == 0x90) {
		pmic_config_interface(PMIC_XO_RESERVED3_ADDR, 0,
			 PMIC_XO_RESERVED3_MASK,
			 PMIC_XO_RESERVED3_SHIFT);
		pmic_config_interface(PMIC_RG_RTC_32K1V8_1_SEL_ADDR, 1,
				PMIC_RG_RTC_32K1V8_1_SEL_MASK,
				PMIC_RG_RTC_32K1V8_1_SEL_SHIFT);
		pmic_config_interface(PMIC_RG_RTC32K_1V8_1_PDN_ADDR, 1,
				PMIC_RG_RTC32K_1V8_1_PDN_MASK,
				PMIC_RG_RTC32K_1V8_1_PDN_SHIFT);
	}
#endif
}

static void mtk_rtc_enable_k_eosc_revised(void)
{
	u32 td;
	int ret;

	pr_notice("%s\n", __func__);

	/* Truning on eosc cali mode clock */
	pmic_config_interface(PMIC_SCK_TOP_CKPDN_CON0_CLR_ADDR, 1,
					PMIC_RG_RTC_EOSC32_CK_PDN_MASK,
					PMIC_RG_RTC_EOSC32_CK_PDN_SHIFT);

	/* We use solution 2 of eosc cali to fix mt6359p 32k */
	ret = rtc_update_bits(RTC_AL_YEA, RTC_K_EOSC_RSV_2, RTC_K_EOSC_RSV_2);
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	if (rtc_eosc_cali_td) {
		pr_notice("%s: rtc_eosc_cali_td = %d\n",
						__func__, rtc_eosc_cali_td);
		switch (rtc_eosc_cali_td) {
		case 1:
			td = 0x3;
			break;
		case 2:
			td = 0x4;
			break;
		case 4:
			td = 0x5;
			break;
		case 16:
			td = 0x7;
			break;
		default:
			td = 0x6;
			break;
		}
		ret = rtc_update_bits(RTC_AL_DOW,
			(RTC_RG_EOSC_CALI_TD_MASK << RTC_RG_EOSC_CALI_TD_SHIFT),
			(td << RTC_RG_EOSC_CALI_TD_SHIFT));
		if (ret < 0)
			goto exit;
		ret = rtc_write_trigger();
		if (ret < 0)
			goto exit;
	}
	return;
exit:
	pr_err("%s error\n", __func__);
}

static void mtk_rtc_enable_k_eosc(void)
{
	pr_notice("%s\n", __func__);

	/* Truning on eosc cali mode clock */
	pmic_config_interface(PMIC_SCK_TOP_CKPDN_CON0_CLR_ADDR, 1,
					PMIC_RG_RTC_EOSC32_CK_PDN_MASK,
					PMIC_RG_RTC_EOSC32_CK_PDN_SHIFT);

	if (rtc_eosc_cali_td) {
		pr_notice("%s: rtc_eosc_cali_td = %d\n",
						__func__, rtc_eosc_cali_td);
		switch (rtc_eosc_cali_td) {
		case 1:
			pmic_config_interface(PMIC_EOSC_CALI_TD_ADDR, 0x3,
						PMIC_EOSC_CALI_TD_MASK,
						PMIC_EOSC_CALI_TD_SHIFT);
			break;
		case 2:
			pmic_config_interface(PMIC_EOSC_CALI_TD_ADDR, 0x4,
						PMIC_EOSC_CALI_TD_MASK,
						PMIC_EOSC_CALI_TD_SHIFT);
			break;
		case 4:
			pmic_config_interface(PMIC_EOSC_CALI_TD_ADDR, 0x5,
						PMIC_EOSC_CALI_TD_MASK,
						PMIC_EOSC_CALI_TD_SHIFT);
			break;
		case 16:
			pmic_config_interface(PMIC_EOSC_CALI_TD_ADDR, 0x7,
						PMIC_EOSC_CALI_TD_MASK,
						PMIC_EOSC_CALI_TD_SHIFT);
			break;
		default:
			pmic_config_interface(PMIC_EOSC_CALI_TD_ADDR, 0x6,
						PMIC_EOSC_CALI_TD_MASK,
						PMIC_EOSC_CALI_TD_SHIFT);
			break;
		}
	}
	/*
	 * Switch the DCXO from 32k-less mode to RTC mode,
	 * otherwise, EOSC cali will fail
	 * RTC mode will have only OFF mode and FPM
	 */
	if (dcxo_switch) {
		pr_notice("%s: dcxo_switch\n", __func__);
		pmic_config_interface(PMIC_XO_EN32K_MAN_ADDR, 0,
				     PMIC_XO_EN32K_MAN_MASK,
					 PMIC_XO_EN32K_MAN_SHIFT);
	}
}

static void mtk_rtc_spar_alarm_clear_wait(void)
{
	unsigned long long timeout = sched_clock() + 500000000;
	u32 bbpu = 0;
	int ret;

	do {
		ret = rtc_read(RTC_BBPU, &bbpu);
		if (ret < 0)
			break;
		if ((bbpu & RTC_BBPU_CLR) == 0)
			break;
		else if (sched_clock() > timeout) {
			pr_err("%s, spar/alarm clear time out,\n", __func__);
			break;
		}
	} while (1);
}

void mt_power_off(void)
{
	unsigned long flags;
	u32 pdn1 = 0, al_mask = 0, irq_en = 0;
	int ret;

	pr_notice("%s\n", __func__);
	dump_stack();
	kg8_trace_stage(KG8_TR_PM_POWER_OFF);

	spin_lock_irqsave(&rtc_misc->lock, flags);

	ret = rtc_field_read(RTC_PDN1,
			RTC_GPIO_USER_MASK, RTC_GPIO_USER_WIFI, &pdn1);
	if (ret < 0)
		goto exit;
	/* disable 32K export if there are no RTC_GPIO users */
	if (!pdn1) {
		ret = rtc_update_bits(RTC_CON, RTC_CON_F32KOB, RTC_CON_F32KOB);
		if (ret < 0)
			goto exit;
		ret = rtc_write_trigger();
		if (ret < 0)
			goto exit;
	}

	/* lpsd */
	pr_notice("clear lpsd solution\n");
	ret = rtc_write(RTC_BBPU, RTC_BBPU_KEY | RTC_BBPU_CLR | RTC_BBPU_PWREN);
	if (ret < 0)
		goto exit;
	ret = rtc_write(RTC_AL_MASK, RTC_AL_MASK_DOW);	/* mask DOW */
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;
	mtk_rtc_spar_alarm_clear_wait();

	ret = rtc_update_bits(RTC_BBPU,
					(RTC_BBPU_KEY | RTC_BBPU_RELOAD),
					(RTC_BBPU_KEY | RTC_BBPU_RELOAD));
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	ret = rtc_read(RTC_AL_MASK, &al_mask);
	if (ret < 0)
		goto exit;
	ret = rtc_read(RTC_IRQ_EN, &irq_en);
	if (ret < 0)
		goto exit;
	pr_notice("%s: RTC_AL_MASK= 0x%x RTC_IRQ_EN= 0x%x\n",
				__func__, al_mask, irq_en);

	spin_unlock_irqrestore(&rtc_misc->lock, flags);

	//wk_pmic_enable_sdn_delay();
	pmic_config_interface(PMIC_TMA_KEY_ADDR, 0x9CA7,
			PMIC_TMA_KEY_MASK, PMIC_TMA_KEY_SHIFT);
	pmic_config_interface(PMIC_RG_SDN_DLY_ENB_ADDR, 0,
			PMIC_RG_SDN_DLY_ENB_MASK, PMIC_RG_SDN_DLY_ENB_SHIFT);
	pmic_config_interface(PMIC_TMA_KEY_ADDR, 0,
			PMIC_TMA_KEY_MASK, PMIC_TMA_KEY_SHIFT);


	pmic_config_interface(PMIC_RG_PWRHOLD_ADDR, 0,
			PMIC_RG_PWRHOLD_MASK, PMIC_RG_PWRHOLD_SHIFT);

	kg8_trace_stage(KG8_TR_PM_POWER_OFF_DONE);
	return;

exit:
	spin_unlock_irqrestore(&rtc_misc->lock, flags);
	pr_err("%s error\n", __func__);

}

static void mtk_rtc_lpsd_restore_al_mask(void)
{
	int ret;
	u32 val = 0;

	ret = rtc_update_bits(RTC_BBPU,
					(RTC_BBPU_KEY | RTC_BBPU_RELOAD),
					(RTC_BBPU_KEY | RTC_BBPU_RELOAD));
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	ret = rtc_read(RTC_AL_MASK, &val);
	if (ret < 0)
		goto exit;
	pr_notice("%s: 1st RTC_AL_MASK = 0x%x\n", __func__, val);

	/* mask DOW */
	ret = rtc_write(RTC_AL_MASK, RTC_AL_MASK_DOW);
	if (ret < 0)
		goto exit;
	ret = rtc_write_trigger();
	if (ret < 0)
		goto exit;

	ret = rtc_read(RTC_AL_MASK, &val);
	if (ret < 0)
		goto exit;
	pr_notice("%s: 2nd RTC_AL_MASK = 0x%x\n", __func__, val);

	return;
exit:
	pr_err("%s error\n", __func__);
}

static void mt6358_misc_shutdown(struct platform_device *pdev)
{
	if (rtc_misc->variant && rtc_misc->variant->enable_eosc_cali)
		rtc_misc->variant->enable_eosc_cali();
	else
		mtk_rtc_enable_k_eosc();
}

static int mt6358_misc_probe(struct platform_device *pdev)
{
	struct mt6358_chip *mt6358_chip = dev_get_drvdata(pdev->dev.parent);
	struct mt6358_misc *misc;
	unsigned long flags;

	misc = devm_kzalloc(&pdev->dev, sizeof(struct mt6358_misc), GFP_KERNEL);
	if (!misc)
		return -ENOMEM;

#ifdef IPIMB
	pmic_regmap = mt6358_chip->regmap;
	misc->regmap = dev_get_regmap(pdev->dev.parent->parent, NULL);
#else
	misc->regmap = mt6358_chip->regmap;
#endif
	if (!misc->regmap) {
		pr_notice("get regmap failed\n");
		return -ENODEV;
	}

	misc->dev = &pdev->dev;
	spin_lock_init(&misc->lock);
	rtc_misc = misc;
	platform_set_drvdata(pdev, misc);

	misc->variant =
	(struct mtk_rtc_compat_data *)of_device_get_match_data(misc->dev);
	if (misc->variant)
		dev_err(misc->dev, "no match data\n");

	if (of_property_read_u32(pdev->dev.of_node, "base",
							&rtc_misc->addr_base))
		rtc_misc->addr_base = RTC_DSN_ID;
	pr_notice("%s: rtc_misc->addr_base =0x%x\n",
				__func__, rtc_misc->addr_base);

	kg8_trace_snapshot();
	proc_create("kg8_reboot_trace", 0644, NULL, &kg8_trace_fops);

	if (of_property_read_bool(pdev->dev.of_node, "apply-lpsd-solution")) {
		spin_lock_irqsave(&misc->lock, flags);
		mtk_rtc_lpsd_restore_al_mask();
		spin_unlock_irqrestore(&misc->lock, flags);

		pm_power_off = mt_power_off;
	}

	if (of_property_read_bool(pdev->dev.of_node, "dcxo-switch"))
		dcxo_switch = 1;

	pr_notice("%s done\n", __func__);

	return 0;
}

static const struct of_device_id mt6358_misc_of_match[] = {
	{ .compatible = "mediatek,mt6357-misc", },
	{ .compatible = "mediatek,mt6358-misc", },
	{ .compatible = "mediatek,mt6359-misc", },
	{ .compatible = "mediatek,mt6359p-misc", .data = &mt6359p_cdata},
	{ }
};
MODULE_DEVICE_TABLE(of, mt6358_misc_of_match);

static struct platform_driver mt6358_misc_driver = {
	.driver = {
		.name = "mt6358-misc",
		.of_match_table = mt6358_misc_of_match,
	},
	.probe = mt6358_misc_probe,
	.shutdown = mt6358_misc_shutdown,
};

module_platform_driver(mt6358_misc_driver);

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Wilma Wu <wilma.wu@mediatek.com>");
MODULE_DESCRIPTION("Misc Driver for MediaTek MT6358 PMIC");
