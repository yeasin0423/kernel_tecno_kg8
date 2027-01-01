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
 * FP5516WE4AF voice coil motor driver
 *
 * Ported from the stock KG8 kernel (FP5516WE4AF_Ioctl_Main /
 * FP5516WE4AF_Release_Main / FP5516WE4AF_SetI2Cclient_Main).
 */

#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/spinlock.h>
#include <linux/string.h>

#include "lens_info.h"

#define AF_DRVNAME "FP5516WE4AF_DRV"
#define AF_I2C_SLAVE_ADDR 0x0c

#define AF_DEBUG
#ifdef AF_DEBUG
#define LOG_INF(format, args...) \
	printk(AF_DRVNAME " [%s] " format, __func__, ##args)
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

static int i2c_write(struct i2c_client *client, const u8 *buf, int len)
{
	int ret;

	client->addr = AF_I2C_SLAVE_ADDR;
	ret = i2c_master_send(client, buf, len);
	if (ret < 0) {
		LOG_INF("i2c write failed %d\n", ret);
		return ret;
	}
	return 0;
}

static int i2c_read_reg(u8 reg, u8 *val)
{
	int ret;

	g_pstAF_I2Cclient->addr = AF_I2C_SLAVE_ADDR;
	ret = i2c_master_send(g_pstAF_I2Cclient, (const char *)&reg, 1);
	if (ret < 0) {
		LOG_INF("i2c send reg failed %d\n", ret);
		return ret;
	}
	ret = i2c_master_recv(g_pstAF_I2Cclient, (char *)val, 1);
	if (ret < 0) {
		LOG_INF("i2c recv failed %d\n", ret);
		return ret;
	}
	return 0;
}

static int s4AF_ReadReg(unsigned short *pu2Result)
{
	u8 hi = 0, lo = 0;
	int ret;

	ret = i2c_read_reg(0x03, &hi);
	if (ret)
		return ret;
	ret = i2c_read_reg(0x04, &lo);
	if (ret)
		return ret;

	*pu2Result = ((unsigned short)(hi & 0x03) << 8) | lo;
	return 0;
}

static int s4AF_WriteReg(unsigned short u2Data)
{
	u8 buf[3];

	buf[0] = 0x03;
	buf[1] = (u8)((u2Data >> 8) & 0x03);
	buf[2] = (u8)(u2Data & 0xff);

	return i2c_write(g_pstAF_I2Cclient, buf, 3);
}

static int initAF(void)
{
	static const u8 seq[][2] = {
		{0x02, 0x01},
		{0x02, 0x00},
		{0x02, 0x02},
		{0x06, 0x40},
		{0x07, 0x60},
	};
	int i, ret;

	LOG_INF("+\n");

	for (i = 0; i < ARRAY_SIZE(seq); i++) {
		ret = i2c_write(g_pstAF_I2Cclient, seq[i], 2);
		if (ret)
			return ret;
		if (i == 1 || i == ARRAY_SIZE(seq) - 1)
			usleep_range(1000, 1100);
	}

	LOG_INF("-\n");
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

static inline int moveAF(unsigned long a_u4Position)
{
	unsigned short InitPos = 0;
	int ret = 0;

	if (a_u4Position > g_u4AF_MACRO || a_u4Position < g_u4AF_INF) {
		LOG_INF("out of range %lu\n", a_u4Position);
		return -EINVAL;
	}

	if (*g_pAF_Opened == 1) {
		ret = initAF();
		if (ret == 0)
			ret = s4AF_ReadReg(&InitPos);
		if (ret == 0) {
			spin_lock(g_pAF_SpinLock);
			g_u4CurrPosition = (unsigned long)InitPos;
			spin_unlock(g_pAF_SpinLock);
		} else {
			spin_lock(g_pAF_SpinLock);
			g_u4CurrPosition = 0;
			spin_unlock(g_pAF_SpinLock);
		}
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 2;
		spin_unlock(g_pAF_SpinLock);
	}

	if (g_u4CurrPosition == a_u4Position)
		return 0;

	spin_lock(g_pAF_SpinLock);
	g_u4TargetPosition = a_u4Position;
	spin_unlock(g_pAF_SpinLock);

	ret = s4AF_WriteReg((unsigned short)g_u4TargetPosition);
	if (ret == 0) {
		spin_lock(g_pAF_SpinLock);
		g_u4CurrPosition = g_u4TargetPosition;
		spin_unlock(g_pAF_SpinLock);
		LOG_INF("TargetPosition = %lu\n", g_u4TargetPosition);
	} else {
		LOG_INF("set I2C failed when moving the motor\n");
		return ret;
	}

	return 0;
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

/*
 * The vendor AF HAL sends AFIOC_S_SETPARA during AF init (OIS mode/position
 * parameters).  FP5516WE4AF is a plain VCM without OIS, so accept the
 * command and ignore its payload instead of returning -EPERM: the HAL
 * aborts AF setup when this ioctl fails.
 */
static inline int setAFPara(__user struct stAF_MotorCmd *pstMotorCmd)
{
	struct stAF_MotorCmd stMotorCmd;

	if (copy_from_user(&stMotorCmd, pstMotorCmd, sizeof(stMotorCmd))) {
		LOG_INF("copy from user failed when getting motor command\n");
		return -EFAULT;
	}

	LOG_INF("SETPARA cmd=0x%x param=0x%x\n",
		stMotorCmd.u4CmdID, stMotorCmd.u4Param);

	return 0;
}

long FP5516WE4AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command,
		       unsigned long a_u4Param)
{
	long i4RetValue = 0;

	switch (a_u4Command) {
	case AFIOC_G_MOTORINFO:
		i4RetValue = getAFInfo(
			(__user struct stAF_MotorInfo *)(a_u4Param));
		break;

	case AFIOC_T_MOVETO:
		/* Match stock behaviour: 0 means park at mid stroke (512) */
		i4RetValue = moveAF(a_u4Param ? a_u4Param : 512);
		break;

	case AFIOC_T_SETINFPOS:
		i4RetValue = setAFInf(a_u4Param);
		break;

	case AFIOC_T_SETMACROPOS:
		i4RetValue = setAFMacro(a_u4Param);
		break;

	case AFIOC_S_SETPARA:
		i4RetValue = setAFPara(
			(__user struct stAF_MotorCmd *)(a_u4Param));
		break;

	default:
		LOG_INF("No CMD 0x%x\n", a_u4Command);
		i4RetValue = -EPERM;
		break;
	}

	return i4RetValue;
}

int FP5516WE4AF_Release(struct inode *a_pstInode, struct file *a_pstFile)
{
	u8 buf[3] = {0x03, 0x02, 0x00};
	int i;

	LOG_INF("Start opened=%d curr=%lu\n", *g_pAF_Opened, g_u4CurrPosition);

	if (*g_pAF_Opened == 2) {
		/* Park at middle position (0x0200) like stock release */
		i2c_write(g_pstAF_I2Cclient, buf, 3);
		for (i = 0; i < 12; i++)
			usleep_range(1000, 1100);
	}

	if (*g_pAF_Opened) {
		spin_lock(g_pAF_SpinLock);
		*g_pAF_Opened = 0;
		spin_unlock(g_pAF_SpinLock);
	}

	LOG_INF("End\n");
	return 0;
}

int FP5516WE4AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient,
			     spinlock_t *pAF_SpinLock, int *pAF_Opened)
{
	g_pstAF_I2Cclient = pstAF_I2Cclient;
	g_pAF_SpinLock = pAF_SpinLock;
	g_pAF_Opened = pAF_Opened;
	return 1;
}

int FP5516WE4AF_GetFileName(unsigned char *pFileName)
{
#if SUPPORT_GETTING_LENS_FOLDER_NAME
	strncpy(pFileName, "fp5516we4af", AF_MOTOR_NAME);
	pFileName[AF_MOTOR_NAME] = '\0';
	LOG_INF("FileName : %s\n", pFileName);
#else
	pFileName[0] = '\0';
#endif
	return 1;
}
