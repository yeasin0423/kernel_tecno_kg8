/* SPDX-License-Identifier: GPL-2.0 */
/*
 * KG8 reboot/poweroff progress tracer.
 *
 * The KG8 has no ramoops region in its DTB and the previous bring-up logs
 * showed that every reboot/poweroff mode ended in a dead, screen-off phone
 * with no kernel log left behind.  To find out where the kernel stops, the
 * shutdown path writes a stage/phase code into RTC_AL_DOW[15:8] and an 8-bit
 * hash of the name of the device currently being shut down into
 * RTC_AL_DOM[15:8].  Both bytes are reserved on MT6358 in this build
 * (CONFIG_OPLUS_BUG_STABILITY and CONFIG_OPLUS_CHARGER_MTK6771 are off, so
 * the Oplus spare-bit users do not exist) and battery backed, so they keep
 * the last shutdown state across a reset or a battery pull.
 *
 * Note: RTC_SPAR0[15:8] was used first, but the bootloader overwrites that
 * byte with 0x05 on every boot, so the stage byte moved to RTC_AL_DOW[15:8]
 * (RTC_NEW_SPARE2) and the device is recorded by name hash instead of by
 * index so that the value can still be resolved if the device list order
 * changes between boots.
 *
 * /proc/kg8_reboot_trace decodes the values after the next boot, lists the
 * devices whose name hash matches the recorded one, and prints the
 * shutdown-capable devices in device_shutdown() order with their hashes.
 */
#ifndef _LINUX_KG8_TRACE_H
#define _LINUX_KG8_TRACE_H

#include <linux/types.h>

enum kg8_trace_stage {
	KG8_TR_NONE = 0x00,
	KG8_TR_SYS_REBOOT = 0x01,
	KG8_TR_RESTART_PREPARE = 0x02,
	KG8_TR_NOTIFIER_DONE = 0x03,
	KG8_TR_UMH_DISABLED = 0x04,
	KG8_TR_DEVSHUT_ENTER = 0x05,
	KG8_TR_DEVSHUT_PROBED = 0x06,
	KG8_TR_DEVSHUT_BLOCKED = 0x07,
	KG8_TR_DEVSHUT_CPUFREQ = 0x08,
	KG8_TR_DEVSHUT_DONE = 0x09,
	KG8_TR_MIGRATE = 0x0a,
	KG8_TR_SYSCORE = 0x0b,
	KG8_TR_SYSCORE_DONE = 0x0c,
	KG8_TR_MACHINE_RESTART = 0x0d,
	KG8_TR_RESTART_RETURNED = 0x0e,
	KG8_TR_ARCH_RESET = 0x0f,
	KG8_TR_WDAPI_ERR = 0x10,
	KG8_TR_WD_SW_RESET = 0x11,
	KG8_TR_WD_SW_RESET_RETURNED = 0x12,
	KG8_TR_WDT_ARCH_RESET = 0x13,
	KG8_TR_WDT_BEFORE_PWRAP = 0x14,
	KG8_TR_SHUTDOWN_PREPARE = 0x15,
	KG8_TR_POWEROFF_ENTER = 0x16,
	KG8_TR_MACHINE_POWER_OFF = 0x17,
	KG8_TR_PM_POWER_OFF = 0x18,
	KG8_TR_PM_POWER_OFF_DONE = 0x19,
	KG8_TR_POWEROFF_RETURNED = 0x1a,
	KG8_TR_KERNEL_HALT = 0x1b,
	KG8_TR_MACHINE_HALT = 0x1c,
	KG8_TR_DEVSHUT_DEV = 0x1d,
	KG8_TR_DEVSHUT_DEV_DONE = 0x1e,
	/* Per-device phases inside the device_shutdown() loop. */
	KG8_TR_DEVSHUT_PRE_LOCK = 0x20,
	KG8_TR_DEVSHUT_POST_PARENT_LOCK = 0x21,
	KG8_TR_DEVSHUT_POST_DEV_LOCK = 0x22,
	KG8_TR_DEVSHUT_POST_PM_BARRIER = 0x23,
	KG8_TR_DEVSHUT_ITER_DONE = 0x24,
	/* Stages inside wait_for_device_probe() (drivers/base/dd.c). */
	KG8_TR_WAIT_PROBE_ENTER = 0x30,
	KG8_TR_WAIT_PROBE_FLUSHED = 0x31,
	KG8_TR_WAIT_PROBE_PROBING = 0x32,
	KG8_TR_WAIT_PROBE_COUNT0 = 0x33,
	KG8_TR_WAIT_PROBE_ASYNC_DONE = 0x34,
	KG8_TR_DEFERRED_WORK = 0x35,
};

/*
 * 8-bit djb2 hash of a device name.  Stored in RTC_AL_DOM[15:8] so the
 * device being shut down can be identified even if the devices_kset order
 * differs between the shutdown boot and the boot that reads the trace.
 */
static inline u8 kg8_dev_hash(const char *name)
{
	unsigned int h = 5381;

	while (*name)
		h = ((h << 5) + h) + (unsigned char)*name++;
	return (u8)h;
}

#if defined(CONFIG_MT6358_MISC)
void kg8_trace_stage(u8 stage);
void kg8_trace_dev(u8 hash);
u8 kg8_trace_get_stage(void);
u8 kg8_trace_get_dev(void);
/* drivers/base/dd.c: start logging the shutdown probe wait. */
void kg8_trace_begin_shutdown_wait(void);
#else
static inline void kg8_trace_stage(u8 stage) { }
static inline void kg8_trace_dev(u8 hash) { }
static inline u8 kg8_trace_get_stage(void) { return 0; }
static inline u8 kg8_trace_get_dev(void) { return 0; }
static inline void kg8_trace_begin_shutdown_wait(void) { }
#endif

/* drivers/base/core.c: shutdown-capable devices in device_shutdown() order. */
int kg8_trace_shutdown_dev_count(void);
int kg8_trace_shutdown_dev_name(int idx, char *buf, size_t len);
/* drivers/base/core.c: names of all devices whose name hash equals @hash. */
int kg8_trace_hash_names(u8 hash, char *buf, size_t len);

#endif /* _LINUX_KG8_TRACE_H */
