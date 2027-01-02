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

/*
 * DW9800WAF voice coil motor driver
 *
 *
 */

#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/uaccess.h>
#include <linux/fs.h>

#include "lens_info.h"


#define AF_DRVNAME "DW9800WAF_DRV"
#define AF_I2C_SLAVE_ADDR        0x18

#define AF_DEBUG
#ifdef AF_DEBUG
#define LOG_INF(format, args...) \
	pr_debug(AF_DRVNAME " [%s] " format, __func__, ##args)
#else
#define LOG_INF(format, args...)
#endif


static struct i2c_client *g_pstAF_I2Cclient;
static int *g_pAF_Opened;
static spinlock_t *g_pAF_SpinLock;


static unsigned long g_u4AF_INF;
static unsigned long g_u4AF_MACRO = 1023;
static unsigned long g_u4TargetPosition;
static unsigned long g_u4CurrPosition;

/*
 * KG8: the vendor camera HAL closes and re-opens the AF device on every
 * mode / camera switch.  Re-running initdrv() each time pulses the VCM
 * control register (0x02) which releases the lens (audible click) and
 * loses the current position.  When the AF rail stayed powered the VCM is
 * still initialised and holding its position, so only initialise it again
 * if it never was, or if the rail was powered off in the meantime.
 */
extern int g_kg8_af_rail_off_count;
static bool g_vcm_initialized;
static int g_vcm_rail_off_count = -1;

/*
 * KG8: the vendor camera HAL issues single DAC writes for every focus
 * move.  Jumping the lens straight to a new position (especially after a
 * mode / camera switch, where the HAL restarts its AF scan) makes the VCM
 * slam and click.  Ramp every move in small steps instead so the lens
 * glides silently.  4 units per ~1.5 ms -> 1023 units in ~390 ms.
 * Also keep the lens a few counts away from both mechanical end stops:
 * driving the VCM into the stop is what produces the loudest click.
 */
#define KG8_RAMP_STEP		4
#define KG8_RAMP_DELAY_US	1500
#define KG8_POS_MARGIN		8
#define KG8_HW_POS_UNKNOWN	0xFFFFFFFFUL
static unsigned long g_kg8_hw_pos = KG8_HW_POS_UNKNOWN;

static int i2c_read(u8 a_u2Addr, u8 *a_puBuff)
{
	int i4RetValue = 0;
	char puReadCmd[1] = { (char)(a_u2Addr) };

	i4RetValue = i2c_master_send(g_pstAF_I2Cclient, puReadCmd, 1);
	if (i4RetValue != 1) {
		LOG_INF(" I2C write failed!!\n");
		return -1;
	}

	i4RetValue = i2c_master_recv(g_pstAF_I2Cclient, (char *)a_puBuff, 1);
	if (i4RetValue != 1) {
		LOG_INF(" I2C read failed!!\n");
		return -1;
	}

	return 0;
}

static u8 read_data(u8 addr)
{
	u8 get_byte = 0;

	i2c_read(addr, &get_byte);

	return get_byte;
}

static int s4DW9800WAF_ReadReg(unsigned short *a_pu2Result)
{
	u8 hi = 0, lo = 0;

	if (i2c_read(0x03, &hi) || i2c_read(0x04, &lo))
		return -1;

	*a_pu2Result = ((unsigned short)hi << 8) | (lo & 0xff);
	return 0;
}

static int s4AF_WriteReg(u16 a_u2Data)
{
	int i4RetValue = 0;

	char puSendCmd[3] = { 0x03, (char)(a_u2Data >> 8),
		(char)(a_u2Data & 0xFF) };

	g_pstAF_I2Cclient->addr = AF_I2C_SLAVE_ADDR;

	g_pstAF_I2Cclient->addr = g_pstAF_I2Cclient->addr >> 1;

	i4RetValue = i2c_master_send(g_pstAF_I2Cclient, puSendCmd, 3);

	if (i4RetValue < 0) {
		LOG_INF("I2C send failed!!\n");
		return -1;
	}

	return 0;
}

static inline int getAFInfo(__user struct stAF_MotorInfo *pstMotorInfo)
{
	struct stAF_MotorInfo stMotorInfo;

	stMotorInfo.u4MacroPosition = g_u4AF_MACRO;
	stMotorInfo.u4InfPosition = g_u4AF_INF;
	stMotorInfo.u4CurrentPosition = g_u4CurrPosition;
	stMotorInfo.bIsSupportSR = 1;

	stMotorInfo.bIsMotorMoving = 1;

	if (*g_pAF_Opened >= 1)
		stMotorInfo.bIsMotorOpen = 1;
	else
		stMotorInfo.bIsMotorOpen = 0;

	if (copy_to_user(pstMotorInfo, &stMotorInfo,
				sizeof(struct stAF_MotorInfo)))
		LOG_INF("copy to user failed when getting motor information\n");

	return 0;
}

static int initdrv(void)
{
	int i4RetValue = 0;
	char pd_on[2] = {0x02, 0x01};
	char puSendCmdArray[6][2] = {
	{0x02, 0x00}, {0xFE, 0xFE},
	{0x02, 0x02}, {0x06, 0x40}, {0x07, 0x60}, {0xFE, 0xFE},
	};
	unsigned char cmd_number;

	LOG_INF("InitDrv[1] %p, %p\n", &(puSendCmdArray[1][0]),
			puSendCmdArray[1]);
	LOG_INF("InitDrv[2] %p, %p\n", &(puSendCmdArray[2][0]),
			puSendCmdArray[2]);

	/*
	 * KG8: put the chip in power-down, preset the DAC near the infinity
	 * rest position while the VCM output is off, then wake it up.  The
	 * chip's reset default is 512 (mid stroke): enabling it without the
	 * preset makes the lens snap from its spring rest to 512 on the
	 * first camera open, which is the remaining click.
	 */
	i4RetValue = i2c_master_send(g_pstAF_I2Cclient, pd_on, 2);
	if (i4RetValue < 0)
		return -1;
	if (s4AF_WriteReg(KG8_POS_MARGIN) != 0)
		return -1;
	udelay(100);

	for (cmd_number = 0; cmd_number < 6; cmd_number++) {
		if (puSendCmdArray[cmd_number][0] != 0xFE) {
			i4RetValue = i2c_master_send(g_pstAF_I2Cclient,
					puSendCmdArray[cmd_number], 2);

			if (i4RetValue < 0)
				return -1;
		} else {
			udelay(100);
		}
	}

	return i4RetValue;
}

/*
 * KG8: soft initialisation for a chip that is already powered (the AF rail
 * is enabled at boot).  Never touch PD here: pulsing PD releases the VCM
 * and the lens springs back with an audible click.  Only program the ring
 * control registers and leave the current DAC value alone.
 */
static int initdrv_soft(void)
{
	int ret;
	char cmds[3][2] = {
		{0x02, 0x02}, {0x06, 0x40}, {0x07, 0x60},
	};
	int i;

	for (i = 0; i < 3; i++) {
		ret = i2c_master_send(g_pstAF_I2Cclient, cmds[i], 2);
		if (ret < 0)
			return -1;
		udelay(100);
	}
	return 0;
}

/*
 * KG8: park the VCM at boot while the AF rail is powered up, so the first
 * camera open never power-cycles the driver chip.  The chip's power-on
 * default is mid-stroke (DAC 512); enabling the rail for the first time
 * inside AF_Open snapped the lens to 512 and clicked.  Called from the
 * main lens driver's probe after it has enabled the rail.
 */
void DW9800WAF_Park(void)
{
	int i, ret = -1;

	if (g_pstAF_I2Cclient == NULL)
		return;
	/* the chip may still be coming out of reset right after the rail is
	 * enabled; retry a few times before giving up */
	for (i = 0; i < 10; i++) {
		ret = initdrv();
		if (ret == 0)
			break;
		msleep(20);
	}
	if (ret != 0) {
		pr_info("DW9800WAF park: initdrv failed after %d tries\n", i);
		return;
	}
	g_kg8_hw_pos = KG8_POS_MARGIN;
	g_u4TargetPosition = KG8_POS_MARGIN;
	g_u4CurrPosition = KG8_POS_MARGIN;
	g_vcm_initialized = true;
	g_vcm_rail_off_count = g_kg8_af_rail_off_count;
	pr_info("DW9800WAF parked at %d (try %d)\n", KG8_POS_MARGIN, i + 1);
}
EXPORT_SYMBOL(DW9800WAF_Park);

bool DW9800WAF_Parked(void)
{
	return g_vcm_initialized;
}
EXPORT_SYMBOL(DW9800WAF_Parked);

static int kg8_move_smooth(unsigned long a_u4Position)
{
	unsigned long cur, step;
	int ret;

	if (g_pstAF_I2Cclient == NULL)
		return -1;

	cur = g_kg8_hw_pos;
	if (cur == KG8_HW_POS_UNKNOWN || cur > g_u4AF_MACRO) {
		/* position unknown: write the target directly */
		ret = s4AF_WriteReg((unsigned short)a_u4Position);
		if (ret == 0)
			g_kg8_hw_pos = a_u4Position;
		return ret;
	}

	while (cur != a_u4Position) {
		if (cur < a_u4Position) {
			step = a_u4Position - cur;
			if (step > KG8_RAMP_STEP)
				step = KG8_RAMP_STEP;
			step += cur;
		} else {
			step = cur - a_u4Position;
			if (step > KG8_RAMP_STEP)
				step = KG8_RAMP_STEP;
			step = cur - step;
		}

		ret = s4AF_WriteReg((unsigned short)step);
		if (ret != 0)
			return ret;

		cur = step;
		if (cur != a_u4Position)
			usleep_range(KG8_RAMP_DELAY_US,
				     KG8_RAMP_DELAY_US + 200);
	}

	g_kg8_hw_pos = a_u4Position;
	return 0;
}

static inline int moveAF(unsigned long a_u4Position)
{
	int ret = 0;
	unsigned long lo, hi;

	if ((a_u4Position > g_u4AF_MACRO) || (a_u4Position < g_u4AF_INF)) {
		LOG_INF("out of range\n");
		return -EINVAL;
	}

	if (*g_pAF_Opened == 1) {
		unsigned short hw_pos = 0;
		bool need_init = (!g_vcm_initialized) ||
			(g_vcm_rail_off_count != g_kg8_af_rail_off_count);

		/*
		 * Read the real lens position before touching the chip: it is
		 * the starting point of the first ramp of this session.
		 */
		if (s4DW9800WAF_ReadReg(&hw_pos) == 0 && hw_pos <= g_u4AF_MACRO)
			g_kg8_hw_pos = hw_pos;
		else
			g_kg8_hw_pos = KG8_HW_POS_UNKNOWN;

		if (need_init) {
			/*
			 * KG8: the rail has been powered since boot, so the chip
			 * is already active at the DAC value we just read.  Use
			 * the soft init (no PD pulse, no DAC change) so the
			 * lens does not move and no click is produced.
			 */
			if (initdrv_soft() == 0) {
				g_vcm_initialized = true;
				g_vcm_rail_off_count =
					g_kg8_af_rail_off_count;
			} else {
				LOG_INF("soft init failed\n");
			}
		}

		/*
		 * KG8: the vendor camera HAL always starts a session with
		 * MOVETO 0 (infinity).  Keep the rail powered (the VCM holds
		 * its position across sessions, like stock) and report the
		 * current position as 0 so that first move is a no-op: the
		 * lens is left where it was instead of being driven to the
		 * stop on every mode / camera switch.
		 */
		pr_info("DW9800WAF reopen: target=%lu hw_pos=%u need_init=%d\n",
			a_u4Position, hw_pos, need_init);

		spin_lock(g_pAF_SpinLock);
		g_u4CurrPosition = 0;
		*g_pAF_Opened = 2;
		spin_unlock(g_pAF_SpinLock);

		if (a_u4Position == 0)
			return 0;
	}

	/*
	 * KG8: never drive the VCM into its mechanical end stops.  Clamp the
	 * requested position a few counts inside both stops.
	 */
	lo = g_u4AF_INF + KG8_POS_MARGIN;
	hi = g_u4AF_MACRO > KG8_POS_MARGIN ?
		g_u4AF_MACRO - KG8_POS_MARGIN : g_u4AF_MACRO;
	if (lo > hi) {
		lo = g_u4AF_INF;
		hi = g_u4AF_MACRO;
	}
	if (a_u4Position < lo)
		a_u4Position = lo;
	if (a_u4Position > hi)
		a_u4Position = hi;

	if (g_u4CurrPosition == a_u4Position)
		return 0;

	spin_lock(g_pAF_SpinLock);
	g_u4TargetPosition = a_u4Position;
	spin_unlock(g_pAF_SpinLock);

	if (kg8_move_smooth(g_u4TargetPosition) == 0) {
		spin_lock(g_pAF_SpinLock);
		g_u4CurrPosition = (unsigned long)g_u4TargetPosition;
		spin_unlock(g_pAF_SpinLock);
	} else {
		LOG_INF("set I2C failed when moving the motor\n");
		ret = -1;
	}

	return ret;
}

static inline int setAFInf(unsigned long a_u4Position)
{
	spin_lock(g_pAF_SpinLock);
	g_u4AF_INF = a_u4Position;
	spin_unlock(g_pAF_SpinLock);
	return 0;
}

static inline int setAFMacro(unsigned long a_u4Position)
{
	spin_lock(g_pAF_SpinLock);
	g_u4AF_MACRO = a_u4Position;
	spin_unlock(g_pAF_SpinLock);
	return 0;
}

/* ////////////////////////////////////////////////////////////// */
long DW9800WAF_Ioctl_Main(struct file *a_pstFile,
		unsigned int a_u4Command, unsigned long a_u4Param)
{
	long i4RetValue = 0;

	switch (a_u4Command) {
	case AFIOC_G_MOTORINFO:
		i4RetValue = getAFInfo((__user struct
					stAF_MotorInfo *) (a_u4Param));
		break;

	case AFIOC_T_MOVETO:
		i4RetValue = moveAF(a_u4Param);
		break;

	case AFIOC_T_SETINFPOS:
		i4RetValue = setAFInf(a_u4Param);
		break;

	case AFIOC_T_SETMACROPOS:
		i4RetValue = setAFMacro(a_u4Param);
		break;

	default:
		LOG_INF("No CMD\n");
		i4RetValue = -EPERM;
		break;
	}

	return i4RetValue;
}

/* Main jobs: */
/* 1.Deallocate anything that "open" allocated in private_data. */
/* 2.Shut down the device on last close. */
/* 3.Only called once on last time. */
/* Q1 : Try release multiple times. */
int DW9800WAF_Release_Main(struct inode *a_pstInode, struct file *a_pstFile)
{
	LOG_INF("Start\n");

	if (*g_pAF_Opened == 2)
		LOG_INF("Wait\n");

	if (*g_pAF_Opened) {
		LOG_INF("Free\n");

		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
	}

	LOG_INF("End\n");

	return 0;
}

int DW9800WAF_SetI2Cclient_Main(struct i2c_client *pstAF_I2Cclient,
		spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;

	return 1;
}

int DW9800WAF_GetFileName_Main(unsigned char *pFileName)
{
	#if SUPPORT_GETTING_LENS_FOLDER_NAME
	char FilePath[256];
	char *FileString;

	sprintf(FilePath, "%s", __FILE__);
	FileString = strrchr(FilePath, '/');
	*FileString = '\0';
	FileString = (strrchr(FilePath, '/') + 1);
	strncpy(pFileName, FileString, AF_MOTOR_NAME);
	LOG_INF("FileName : %s\n", pFileName);
	#else
	pFileName[0] = '\0';
	#endif
	return 1;
}
