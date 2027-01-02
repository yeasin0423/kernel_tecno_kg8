/*
 * Copyright (C) 2016 MediaTek Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See http://www.gnu.org/licenses/gpl-2.0.html for more details.
 */

#include <generated/autoconf.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/interrupt.h>
#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/kthread.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>
//#include <linux/pm_wakeup.h>
#include <linux/device.h>
#include <linux/kdev_t.h>
#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/platform_device.h>
#include <linux/syscalls.h>
#include <linux/sched.h>
#include <linux/writeback.h>
#include <linux/seq_file.h>
#include <linux/power_supply.h>
#include <linux/time.h>
#include <linux/uaccess.h>
#include <linux/reboot.h>

#include <mt-plat/mtk_battery.h>
#include <mt-plat/upmu_common.h>
#include <mach/upmu_sw.h>
#include <mach/upmu_hw.h>
#include <mt-plat/mtk_boot.h>
#include <mt-plat/charger_type.h>
#include <mt-plat/charger_class.h>

extern bool is_usb_rdy(void);

#define __SW_CHRDET_IN_PROBE_PHASE__

static enum charger_type g_chr_type;
#ifdef __SW_CHRDET_IN_PROBE_PHASE__
static struct work_struct chr_work;
#endif

static DEFINE_MUTEX(chrdet_lock);

static struct power_supply *chrdet_psy;
static int chrdet_inform_psy_changed(enum charger_type chg_type,
				bool chg_online)
{
	int ret = 0;
	union power_supply_propval propval;

	pr_debug("charger type: %s: online = %d, type = %d\n",
		__func__, chg_online, chg_type);

	/* Inform chg det power supply */
	if (chg_online) {
		propval.intval = chg_online;
		ret = power_supply_set_property(chrdet_psy,
			POWER_SUPPLY_PROP_ONLINE, &propval);
		if (ret < 0)
			pr_debug("%s: psy online failed, ret = %d\n",
				__func__, ret);

		propval.intval = chg_type;
		ret = power_supply_set_property(chrdet_psy,
			POWER_SUPPLY_PROP_CHARGE_TYPE, &propval);
		if (ret < 0)
			pr_debug("%s: psy type failed, ret = %d\n",
				__func__, ret);

		return ret;
	}

	propval.intval = chg_type;
	ret = power_supply_set_property(chrdet_psy,
		POWER_SUPPLY_PROP_CHARGE_TYPE, &propval);
	if (ret < 0)
		pr_debug("%s: psy type failed, ret(%d)\n",
			__func__, ret);

	propval.intval = chg_online;
	ret = power_supply_set_property(chrdet_psy,
		POWER_SUPPLY_PROP_ONLINE, &propval);
	if (ret < 0)
		pr_debug("%s: psy online failed, ret(%d)\n",
			__func__, ret);
	return ret;
}


bool __attribute__((weak)) usb_gadget_data_connected(void)
{
	return false;
}

static struct charger_device *kg8_primary_chg;

static struct charger_device *kg8_get_primary_chg(void)
{
	if (!kg8_primary_chg)
		kg8_primary_chg = get_charger_by_name("primary_chg");
	return kg8_primary_chg;
}

/*
 * KG8: ask the primary switching charger (RT9470D/RT9471D) for its BC1.2
 * port type instead of always reporting STANDARD_HOST. This mirrors the
 * stock hw_charging_get_charger_type(): wait for USB ready once per boot,
 * then query charger_dev_get_ext_chgtyp(primary_chg).
 */
int hw_charging_get_charger_type(void)
{
	int boot_mode = get_boot_mode();
	struct charger_device *chg;
	int chg_type;
	static bool usb_rdy_waited;

	pr_info("%s: boot_mode = %d\n", __func__, boot_mode);
	msleep(200);

	if (boot_mode != RECOVERY_BOOT && !usb_rdy_waited) {
		if (!is_usb_rdy()) {
			int i;

			pr_info("%s: usb not ready, wait\n", __func__);
			for (i = 0; i < 200; i++) {
				msleep(100);
				if (is_usb_rdy())
					break;
			}
			if (i >= 200)
				pr_info("%s: usb ready timeout\n", __func__);
			else
				pr_info("%s: usb ready\n", __func__);
		} else {
			pr_info("%s: usb ready\n", __func__);
		}
		usb_rdy_waited = true;
	}

	chg = kg8_get_primary_chg();
	if (!chg) {
		pr_info("%s: no primary_chg, use STANDARD_HOST\n", __func__);
		return STANDARD_HOST;
	}

	chg_type = charger_dev_get_ext_chgtyp(chg);
	if (chg_type < 0) {
		pr_info("%s: get_ext_chgtyp fail(%d), use STANDARD_HOST\n",
			__func__, chg_type);
		return STANDARD_HOST;
	}

	pr_info("%s: charger type = %d\n", __func__, chg_type);
	return chg_type;
}

static void kg8_usb_recheck_work(struct work_struct *work);
static DECLARE_DELAYED_WORK(kg8_usb_recheck_dwork, kg8_usb_recheck_work);
static int kg8_usb_recheck_left;

/*
 * KG8: a PC USB host port is reported by the RT9471 BC1.2 block as NSDP,
 * which Android shows as "AC powered".  Once the USB gadget actually
 * enumerates against a host, re-classify the port as STANDARD_HOST.  Retry
 * for a while because enumeration can take a couple of seconds after the
 * plug-in interrupt runs the detection.
 */
static void kg8_usb_recheck_work(struct work_struct *work)
{
	if (!pmic_get_register_value(PMIC_RGS_CHRDET))
		return;
	if (g_chr_type != NONSTANDARD_CHARGER)
		return;
	if (usb_gadget_data_connected()) {
		mutex_lock(&chrdet_lock);
		if (g_chr_type == NONSTANDARD_CHARGER) {
			g_chr_type = STANDARD_HOST;
			chrdet_inform_psy_changed(g_chr_type, 1);
			pr_info("kg8: NSDP port enumerated as USB host -> STANDARD_HOST\n");
		}
		mutex_unlock(&chrdet_lock);
		return;
	}
	if (--kg8_usb_recheck_left > 0)
		schedule_delayed_work(&kg8_usb_recheck_dwork,
				      msecs_to_jiffies(1000));
}

/*****************************************************************************
 * Charger Detection
 ******************************************************************************/
void __attribute__((weak)) mtk_pmic_enable_chr_type_det(bool en)
{
}

void do_charger_detect(void)
{
	if (!mt_usb_is_device()) {
		g_chr_type = CHARGER_UNKNOWN;
		pr_debug("charger type: UNKNOWN, Now is usb host mode. Skip detection!!!\n");
		return;
	}

	mutex_lock(&chrdet_lock);

	if (pmic_get_register_value(PMIC_RGS_CHRDET)) {
		pr_info("charger type: charger IN\n");
		g_chr_type = hw_charging_get_charger_type();
		chrdet_inform_psy_changed(g_chr_type, 1);
		if (g_chr_type == NONSTANDARD_CHARGER) {
			kg8_usb_recheck_left = 15;
			schedule_delayed_work(&kg8_usb_recheck_dwork,
					      msecs_to_jiffies(2000));
		}
	} else {
		pr_info("charger type: charger OUT\n");
		g_chr_type = CHARGER_UNKNOWN;
		chrdet_inform_psy_changed(g_chr_type, 0);
	}

	mutex_unlock(&chrdet_lock);
}



/*****************************************************************************
 * PMIC Int Handler
 ******************************************************************************/
void chrdet_int_handler(void)
{
	/*
	 * pr_info("[chrdet_int_handler]CHRDET status = %d....\n",
	 *	pmic_get_register_value(PMIC_RGS_CHRDET));
	 */
#ifdef CONFIG_MTK_KERNEL_POWER_OFF_CHARGING
	if (!pmic_get_register_value(PMIC_RGS_CHRDET)) {
		int boot_mode = 0;

		boot_mode = get_boot_mode();

		if (boot_mode == KERNEL_POWER_OFF_CHARGING_BOOT ||
		    boot_mode == LOW_POWER_OFF_CHARGING_BOOT) {
			pr_info("[%s] Unplug Charger/USB\n", __func__);
#ifndef CONFIG_TCPC_CLASS
			orderly_poweroff(true);
#else
			return;
#endif
		}
	}
#endif
	do_charger_detect();
}


/************************************************
 * Charger Probe Related
 ************************************************/
#ifdef __SW_CHRDET_IN_PROBE_PHASE__
static void do_charger_detection_work(struct work_struct *data)
{
	if (pmic_get_register_value(PMIC_RGS_CHRDET))
		do_charger_detect();
}
#endif

static int __init pmic_chrdet_init(void)
{
	mutex_init(&chrdet_lock);
	chrdet_psy = power_supply_get_by_name("charger");
	if (!chrdet_psy) {
		pr_debug("%s: get power supply failed\n", __func__);
		return -EINVAL;
	}

#ifdef __SW_CHRDET_IN_PROBE_PHASE__
	/* do charger detect here to prevent HW miss interrupt*/
	INIT_WORK(&chr_work, do_charger_detection_work);
	schedule_work(&chr_work);
#endif

	pmic_register_interrupt_callback(INT_CHRDET_EDGE, chrdet_int_handler);
	pmic_enable_interrupt(INT_CHRDET_EDGE, 1, "PMIC");

	return 0;
}

late_initcall(pmic_chrdet_init);
