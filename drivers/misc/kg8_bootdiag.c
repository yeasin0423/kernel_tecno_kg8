// SPDX-License-Identifier: GPL-2.0
/*
 * KG8 bring-up diagnostic.
 *
 * The phone resets on the hardware watchdog roughly 10 seconds after the OEM
 * logo appears, and the pstore console log simply stops without any oops.
 * This helper dumps PID 1's stack (the task that runs the late initcalls)
 * every ~1.3 s while the kernel is still in early init, so the next log shows
 * exactly where the boot is stuck.  It goes quiet as soon as userspace is
 * reached and is meant to be removed once the port boots.
 */
#include <linux/kernel.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/pid.h>

#define KG8_DIAG_TICKS		12
#define KG8_DIAG_FIRST_MS	600
#define KG8_DIAG_STEP_MS	900

static struct delayed_work kg8_diag_work;
static int kg8_diag_tick;

static void kg8_diag_dump(void)
{
	struct task_struct *p1;

	p1 = pid_task(find_vpid(1), PIDTYPE_PID);
	pr_emerg("KG8DIAG: tick %d t=%lus system_state=%d pid1=%s state=%c\n",
		 kg8_diag_tick, jiffies_to_msecs(jiffies) / 1000, system_state,
		 p1 ? p1->comm : "?",
		 p1 ? task_state_to_char(p1) : '?');
	if (p1)
		sched_show_task(p1);
}

static void kg8_diag_fn(struct work_struct *work)
{
	kg8_diag_tick++;

	if (system_state >= SYSTEM_RUNNING) {
		pr_emerg("KG8DIAG: userspace reached (tick %d), stopping\n",
			 kg8_diag_tick);
		return;
	}

	kg8_diag_dump();

	if (kg8_diag_tick < KG8_DIAG_TICKS)
		queue_delayed_work_on(0, system_wq, &kg8_diag_work,
				      msecs_to_jiffies(KG8_DIAG_STEP_MS));
}

static int __init kg8_bootdiag_init(void)
{
	INIT_DELAYED_WORK(&kg8_diag_work, kg8_diag_fn);
	/* device_initcall so this runs before the late_initcall that hangs */
	queue_delayed_work_on(0, system_wq, &kg8_diag_work,
			      msecs_to_jiffies(KG8_DIAG_FIRST_MS));
	return 0;
}
device_initcall(kg8_bootdiag_init);
