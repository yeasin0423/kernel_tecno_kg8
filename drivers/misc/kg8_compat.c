// SPDX-License-Identifier: GPL-2.0
/*
 * KG8 (Tecno Spark 8 Pro / H698) compatibility shims.
 *
 * This kernel tree originates from the Realme C25 OSS release, whose MTK core
 * files contain Oplus/ColorOS hooks.  The Oplus driver stack is disabled for
 * KG8 (see kg8/README.md), so the remaining call sites need neutral
 * implementations.  All functions below return "feature not present" values.
 */
#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/sched.h>
#include <linux/device.h>
#include <linux/of.h>

/* drivers/soc/oplus/system/oplus_project */
unsigned int is_project(int project) { return 0; }
unsigned int get_project(void) { return 0; }
unsigned int get_eng_version(void) { return 0; }
int get_Operator_Version(void) { return 0; }

/* drivers/soc/oplus/system/oplus_phoenix */
int phx_is_system_boot_completed(void) { return 0; }

/* drivers/soc/oplus/device_info */
int register_device_proc(char *name, char *version, char *vendor) { return 0; }

/* kernel/sched_assist (Oplus UX) */
bool test_task_ux(struct task_struct *task) { return false; }
void sf_task_util_record(struct task_struct *p) { }

/* drivers/power/oplus (Oplus charging / gauge / voocphy) */
int odm_select_bat_ntc_support;
int oplus_chg_get_voocphy_support(void) { return 0; }
int oplus_chg_get_subboard_temp_cal(void) { return 250; }
int oplus_force_get_subboard_temp(void) { return 250; }
int oplus_gauge_get_batt_temperature(void) { return 250; }
int oplus_battery_get_bat_temperature(void) { return 250; }
int oplus_voocphy_get_cp_vbat(void) { return 0; }
void oplus_chg_set_camera_status(bool val) { }
bool prj_for_mtk_60w_support(void) { return false; }
bool prj_is_subboard_temp_support(void) { return false; }
int battery_type_check(void) { return 0; }

/* sensors-1.0/oplus_sensor_devinfo */
bool is_support_mtk_origin_cali_func(void) { return false; }
