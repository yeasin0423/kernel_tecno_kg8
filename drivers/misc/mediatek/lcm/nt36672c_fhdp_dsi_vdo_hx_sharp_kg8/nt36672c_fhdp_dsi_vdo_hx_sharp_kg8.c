/*
 * Copyright (C) 2021 MediaTek Inc.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * KG8 (Tecno Spark 8 Pro, 1080x2460, Novatek NT36672C, hx_sharp) panel driver.
 *
 * Reconstructed from the stock KG8 kernel image (stock_vmlinux.elf): the
 * init/suspend command tables and the DSI timings were read out of the
 * compiled lcm_init()/lcm_get_params() of the stock panel driver, so they
 * are bit-identical to what the shipped kernel sends to the panel.
 */

#define LOG_TAG "LCM"

#ifndef BUILD_LK
#include <linux/string.h>
#include <linux/kernel.h>
#include <linux/i2c.h>
#endif

#include "lcm_drv.h"

#ifdef BUILD_LK
#define LCM_LOGI(string, args...)  dprintf(CRITICAL, "[LK/"LOG_TAG"]"string, ##args)
#define LCM_LOGD(string, args...)  dprintf(INFO, "[LK/"LOG_TAG"]"string, ##args)
#else
#define LCM_LOGI(fmt, args...)  pr_notice("[KERNEL/"LOG_TAG"]"fmt, ##args)
#define LCM_LOGD(fmt, args...)  pr_debug("[KERNEL/"LOG_TAG"]"fmt, ##args)
#endif

static const unsigned int BL_MIN_LEVEL = 20;
static struct LCM_UTIL_FUNCS lcm_util;

#define SET_RESET_PIN(v)	(lcm_util.set_reset_pin((v)))
#define MDELAY(n)	   (lcm_util.mdelay(n))
#define UDELAY(n)	   (lcm_util.udelay(n))

#define dsi_set_cmdq_V2(cmd, count, ppara, force_update) \
	lcm_util.dsi_set_cmdq_V2(cmd, count, ppara, force_update)
#define dsi_set_cmdq(pdata, queue_size, force_update) \
	lcm_util.dsi_set_cmdq(pdata, queue_size, force_update)
#define read_reg_v2(cmd, buffer, buffer_size) \
	lcm_util.dsi_dcs_read_lcm_reg_v2(cmd, buffer, buffer_size)

#ifndef BUILD_LK
extern struct i2c_client *_lcm_i2c_client;
#endif

#define FRAME_WIDTH					(1080)
#define FRAME_HEIGHT					(2460)

#define REGFLAG_DELAY	   0xFFFC
#define REGFLAG_UDELAY	   0xFFFB
#define REGFLAG_END_OF_TABLE	0xFFFD

struct LCM_setting_table {
	unsigned int cmd;
	unsigned char count;
	unsigned char para_list[64];
};

static struct LCM_setting_table lcm_suspend_setting[] = {
	{0x3A, 1, {0x04} },
	{0x10, 0, {} },
	{REGFLAG_DELAY, 120, {} },
};

static struct LCM_setting_table init_setting[] = {
	{0xFF, 1, {0x10} },
	{0xFB, 1, {0x01} },
	{0xB0, 1, {0x00} },
	{0xC0, 1, {0x00} },
	{0xC2, 2, {0x1B, 0xA0} },
	{0xFF, 1, {0x20} },
	{0xFB, 1, {0x01} },
	{0x01, 1, {0x66} },
	{0x06, 1, {0x5B} },
	{0x07, 1, {0x27} },
	{0x1B, 1, {0x01} },
	{0x5C, 1, {0x90} },
	{0x5E, 1, {0xE6} },
	{0x69, 1, {0xD0} },
	{0x95, 1, {0xE0} },
	{0x96, 1, {0xE0} },
	{0xF2, 1, {0x64} },
	{0xF4, 1, {0x64} },
	{0xF6, 1, {0x64} },
	{0xF8, 1, {0x64} },
	{0xFF, 1, {0x21} },
	{0xFB, 1, {0x01} },
	{0xFF, 1, {0x24} },
	{0xFB, 1, {0x01} },
	{0x00, 1, {0x00} },
	{0x07, 1, {0x18} },
	{0x08, 1, {0x16} },
	{0x09, 1, {0x14} },
	{0x0A, 1, {0x17} },
	{0x0B, 1, {0x15} },
	{0x0C, 1, {0x13} },
	{0x0D, 1, {0x0F} },
	{0x0E, 1, {0x2C} },
	{0x0F, 1, {0x32} },
	{0x10, 1, {0x30} },
	{0x11, 1, {0x2E} },
	{0x12, 1, {0x01} },
	{0x13, 1, {0x10} },
	{0x14, 1, {0x10} },
	{0x15, 1, {0x10} },
	{0x16, 1, {0x10} },
	{0x17, 1, {0x10} },
	{0x18, 1, {0x00} },
	{0x1F, 1, {0x18} },
	{0x20, 1, {0x16} },
	{0x21, 1, {0x14} },
	{0x22, 1, {0x17} },
	{0x23, 1, {0x15} },
	{0x24, 1, {0x13} },
	{0x25, 1, {0x0F} },
	{0x26, 1, {0x2D} },
	{0x27, 1, {0x33} },
	{0x28, 1, {0x31} },
	{0x29, 1, {0x2F} },
	{0x2A, 1, {0x01} },
	{0x2B, 1, {0x10} },
	{0x2D, 1, {0x10} },
	{0x2F, 1, {0x10} },
	{0x30, 1, {0x10} },
	{0x31, 1, {0x10} },
	{0x32, 1, {0x05} },
	{0x35, 1, {0x01} },
	{0x36, 1, {0x7B} },
	{0x4D, 1, {0x03} },
	{0x4E, 1, {0x72} },
	{0x4F, 1, {0x72} },
	{0x53, 1, {0x70} },
	{0x7A, 1, {0x83} },
	{0x7B, 1, {0x1F} },
	{0x7C, 1, {0x00} },
	{0x7D, 1, {0x04} },
	{0x80, 1, {0x04} },
	{0x81, 1, {0x04} },
	{0x82, 1, {0x13} },
	{0x84, 1, {0x31} },
	{0x85, 1, {0x00} },
	{0x86, 1, {0x00} },
	{0x87, 1, {0x00} },
	{0x90, 1, {0x13} },
	{0x92, 1, {0x31} },
	{0x93, 1, {0x00} },
	{0x94, 1, {0x00} },
	{0x95, 1, {0x00} },
	{0x9C, 1, {0xF4} },
	{0x9D, 1, {0x01} },
	{0xA0, 1, {0x1F} },
	{0xA2, 1, {0x1F} },
	{0xA3, 1, {0x03} },
	{0xA4, 1, {0x04} },
	{0xA5, 1, {0x04} },
	{0xC4, 1, {0x80} },
	{0xC6, 1, {0xC0} },
	{0xC9, 1, {0x00} },
	{0xD9, 1, {0x80} },
	{0xE9, 1, {0x03} },
	{0xFF, 1, {0x25} },
	{0xFB, 1, {0x01} },
	{0x0F, 1, {0x1B} },
	{0x19, 1, {0xE4} },
	{0x68, 1, {0x58} },
	{0x69, 1, {0x10} },
	{0x6B, 1, {0x00} },
	{0x77, 1, {0x72} },
	{0x78, 1, {0x15} },
	{0x81, 1, {0x00} },
	{0x84, 1, {0x2D} },
	{0x8E, 1, {0x10} },
	{0xC4, 1, {0x11} },
	{0xC5, 1, {0x11} },
	{0xC6, 1, {0x11} },
	{0xFF, 1, {0x26} },
	{0xFB, 1, {0x01} },
	{0x14, 1, {0x06} },
	{0x15, 1, {0x01} },
	{0x74, 1, {0xAF} },
	{0x81, 1, {0x1F} },
	{0x83, 1, {0x03} },
	{0x84, 1, {0x03} },
	{0x85, 1, {0x01} },
	{0x86, 1, {0x03} },
	{0x87, 1, {0x01} },
	{0x88, 1, {0x11} },
	{0x8A, 1, {0x1A} },
	{0x8B, 1, {0x11} },
	{0x8C, 1, {0x24} },
	{0x8E, 1, {0x42} },
	{0x8F, 1, {0x11} },
	{0x90, 1, {0x11} },
	{0x91, 1, {0x11} },
	{0x9A, 1, {0x80} },
	{0x9B, 1, {0x04} },
	{0x9C, 1, {0x00} },
	{0x9D, 1, {0x00} },
	{0x9E, 1, {0x00} },
	{0xFF, 1, {0x27} },
	{0xFB, 1, {0x01} },
	{0x01, 1, {0x9C} },
	{0x20, 1, {0x82} },
	{0x21, 1, {0xCE} },
	{0x25, 1, {0x83} },
	{0x26, 1, {0x1C} },
	{0x6E, 1, {0x12} },
	{0x6F, 1, {0x00} },
	{0x70, 1, {0x00} },
	{0x71, 1, {0x00} },
	{0x72, 1, {0x00} },
	{0x73, 1, {0x76} },
	{0x74, 1, {0x10} },
	{0x75, 1, {0x32} },
	{0x76, 1, {0x54} },
	{0x77, 1, {0x00} },
	{0x7D, 1, {0x09} },
	{0x7E, 1, {0xA1} },
	{0x80, 1, {0x27} },
	{0x82, 1, {0x09} },
	{0x83, 1, {0xA1} },
	{0x88, 1, {0x01} },
	{0x89, 1, {0x01} },
	{0xFF, 1, {0x2A} },
	{0xFB, 1, {0x01} },
	{0x00, 1, {0x91} },
	{0x03, 1, {0x20} },
	{0x07, 1, {0x50} },
	{0x0A, 1, {0x60} },
	{0x0D, 1, {0x40} },
	{0x0E, 1, {0x02} },
	{0x11, 1, {0xF6} },
	{0x15, 1, {0x0F} },
	{0x16, 1, {0x88} },
	{0x19, 1, {0x0F} },
	{0x1A, 1, {0x5C} },
	{0x1B, 1, {0x14} },
	{0x1D, 1, {0x36} },
	{0x1E, 1, {0x7C} },
	{0x1F, 1, {0x7C} },
	{0x20, 1, {0x7C} },
	{0x28, 1, {0xB6} },
	{0x29, 1, {0x03} },
	{0x2A, 1, {0x84} },
	{0x2D, 1, {0x04} },
	{0x2F, 1, {0x01} },
	{0x30, 1, {0x04} },
	{0x31, 1, {0xAD} },
	{0x33, 1, {0x47} },
	{0x34, 1, {0xB8} },
	{0x35, 1, {0x1C} },
	{0x36, 1, {0xC9} },
	{0x37, 1, {0xB5} },
	{0x38, 1, {0x1E} },
	{0x39, 1, {0xC7} },
	{0x3A, 1, {0x04} },
	{0xFF, 1, {0x2C} },
	{0xFB, 1, {0x01} },
	{0xFF, 1, {0xE0} },
	{0xFB, 1, {0x01} },
	{0x35, 1, {0x82} },
	{0xFF, 1, {0xF0} },
	{0xFB, 1, {0x01} },
	{0x1C, 1, {0x01} },
	{0x33, 1, {0x01} },
	{0x5A, 1, {0x00} },
	{0xFF, 1, {0xD0} },
	{0xFB, 1, {0x01} },
	{0x53, 1, {0x22} },
	{0x54, 1, {0x02} },
	{0xFF, 1, {0xC0} },
	{0xFB, 1, {0x01} },
	{0x9C, 1, {0x11} },
	{0x9D, 1, {0x11} },
	{0xFF, 1, {0x2B} },
	{0xFB, 1, {0x01} },
	{0xB7, 1, {0x12} },
	{0xB8, 1, {0x02} },
	{0xC0, 1, {0x02} },
	{0xFF, 1, {0x10} },
	{0xFB, 1, {0x01} },
	{0xC0, 1, {0x00} },
	{0x35, 1, {0x00} },
	{0x11, 0, {} },
	{REGFLAG_DELAY, 120, {} },
	{0x29, 0, {} },
	{REGFLAG_DELAY, 40, {} },
};

static struct LCM_setting_table bl_level[] = {
	{0x51, 1, {0xFF} },
	{REGFLAG_END_OF_TABLE, 0x00, {} }
};

static void push_table(struct LCM_setting_table *table, unsigned int count,
	unsigned char force_update)
{
	unsigned int i;

	for (i = 0; i < count; i++) {
		unsigned int cmd;

		cmd = table[i].cmd;

		switch (cmd) {
		case REGFLAG_DELAY:
			MDELAY(table[i].count);
			break;
		case REGFLAG_UDELAY:
			UDELAY(table[i].count);
			break;
		case REGFLAG_END_OF_TABLE:
			break;
		default:
			dsi_set_cmdq_V2(cmd, table[i].count,
				table[i].para_list, force_update);
			break;
		}
	}
}

static void lcm_set_util_funcs(const struct LCM_UTIL_FUNCS *util)
{
	memcpy(&lcm_util, util, sizeof(struct LCM_UTIL_FUNCS));
}

static void lcm_get_params(struct LCM_PARAMS *params)
{
	memset(params, 0, sizeof(struct LCM_PARAMS));

	params->type = LCM_TYPE_DSI;

	params->width = FRAME_WIDTH;
	params->height = FRAME_HEIGHT;

	params->dsi.mode = SYNC_PULSE_VDO_MODE;
	params->dsi.switch_mode = CMD_MODE;
	params->dsi.switch_mode_enable = 0;

	/* DSI */
	params->dsi.LANE_NUM = LCM_FOUR_LANE;
	params->dsi.data_format.color_order = LCM_COLOR_ORDER_RGB;
	params->dsi.data_format.trans_seq = LCM_DSI_TRANS_SEQ_MSB_FIRST;
	params->dsi.data_format.padding = LCM_DSI_PADDING_ON_LSB;
	params->dsi.data_format.format = LCM_DSI_FORMAT_RGB888;
	params->dsi.PS = LCM_PACKED_PS_24BIT_RGB888;

	/* video mode timing */
	params->dsi.vertical_sync_active = 10;
	params->dsi.vertical_backporch = 10;
	params->dsi.vertical_frontporch = 54;
	params->dsi.vertical_active_line = 2460;

	params->dsi.horizontal_sync_active = 12;
	params->dsi.horizontal_backporch = 51;
	params->dsi.horizontal_frontporch = 21;
	params->dsi.horizontal_active_pixel = 1080;

	params->dsi.PLL_CLOCK = 569;
	params->dsi.ssc_disable = 1;
	params->dsi.ssc_range = 4;
	params->dsi.HS_TRAIL = 0x00;
	params->dsi.clk_lp_per_line_enable = 0;

	params->dsi.esd_check_enable = 0;
	params->dsi.customization_esd_check_enable = 0;
	params->dsi.lcm_esd_check_table[0].cmd = 0x0A;
	params->dsi.lcm_esd_check_table[0].count = 1;
	params->dsi.lcm_esd_check_table[0].para_list[0] = 0x9C;

	params->dsi.lane_swap_en = 0;

	params->physical_width = 69;
	params->physical_height = 157;
	params->physical_width_um = 69174;
	params->physical_height_um = 157563;
}

#ifndef BUILD_LK
static void lcm_bias_write(unsigned char addr, unsigned char value)
{
	struct i2c_client *client = _lcm_i2c_client;
	unsigned char write_data[2];

	if (client == NULL) {
		LCM_LOGI("ERROR!! _lcm_i2c_client is null\n");
		return;
	}

	write_data[0] = addr;
	write_data[1] = value;
	if (i2c_master_send(client, write_data, 2) < 0)
		LCM_LOGI("bias i2c write 0x%02x=0x%02x failed\n", addr, value);
}
#endif

static void lcm_init_power(void)
{
	/* LCD bias: ENP -> ENN, then OCP2130 register setup (as stock) */
	if (lcm_util.set_gpio_lcd_enp_bias)
		lcm_util.set_gpio_lcd_enp_bias(1);
	MDELAY(5);
	if (lcm_util.set_gpio_lcd_enn_bias)
		lcm_util.set_gpio_lcd_enn_bias(1);

#ifndef BUILD_LK
	lcm_bias_write(0x00, 0x12);
	MDELAY(1);
	lcm_bias_write(0x01, 0x12);
	MDELAY(1);
	lcm_bias_write(0x03, 0x33);
	MDELAY(1);
	lcm_bias_write(0xFF, 0x80);
#endif
	MDELAY(10);
}

static void lcm_suspend_power(void)
{
	if (lcm_util.set_gpio_lcd_enn_bias)
		lcm_util.set_gpio_lcd_enn_bias(0);
	MDELAY(5);
	if (lcm_util.set_gpio_lcd_enp_bias)
		lcm_util.set_gpio_lcd_enp_bias(0);
}

static void lcm_resume_power(void)
{
	lcm_init_power();
}

static void lcm_init(void)
{
	SET_RESET_PIN(1);
	MDELAY(5);
	SET_RESET_PIN(0);
	MDELAY(5);
	SET_RESET_PIN(1);
	MDELAY(15);

	push_table(init_setting, sizeof(init_setting) / sizeof(struct LCM_setting_table), 1);
}

static void lcm_suspend(void)
{
	push_table(lcm_suspend_setting,
		sizeof(lcm_suspend_setting) / sizeof(struct LCM_setting_table), 1);
	LCM_LOGI("%s\n", __func__);
}

static void lcm_resume(void)
{
	lcm_init();
}

static unsigned int lcm_compare_id(void)
{
	return 1;
}

static unsigned int lcm_esd_check(void)
{
#ifndef BUILD_LK
	char buffer[3];
	int array[4];

	array[0] = 0x00013700;
	dsi_set_cmdq(array, 1, 1);

	read_reg_v2(0x0A, buffer, 1);

	if (buffer[0] != 0x9C) {
		LCM_LOGI("[LCM ERROR] [0x0A]=0x%02x\n", buffer[0]);
		return 1;
	}
	return 0;
#else
	return 0;
#endif
}

static unsigned int lcm_ata_check(unsigned char *buffer)
{
	return 0;
}

static void lcm_setbacklight(unsigned int level)
{
	bl_level[0].para_list[0] = level;
	push_table(bl_level, sizeof(bl_level) / sizeof(struct LCM_setting_table), 1);
}

static void lcm_setbacklight_cmdq(void *handle, unsigned int level)
{
	bl_level[0].para_list[0] = level;
	push_table(bl_level, sizeof(bl_level) / sizeof(struct LCM_setting_table), 1);
}

static void lcm_update(unsigned int x, unsigned int y, unsigned int width, unsigned int height)
{
}

static void *lcm_switch_mode(int mode)
{
	return NULL;
}

struct LCM_DRIVER nt36672c_fhdp_dsi_vdo_hx_sharp_kg8_lcm_drv = {
	.name = "nt36672c_fhdp_dsi_vdo_hx_sharp_kg8_lcm_drv",
	.set_util_funcs = lcm_set_util_funcs,
	.get_params = lcm_get_params,
	.init = lcm_init,
	.suspend = lcm_suspend,
	.resume = lcm_resume,
	.compare_id = lcm_compare_id,
	.init_power = lcm_init_power,
	.resume_power = lcm_resume_power,
	.suspend_power = lcm_suspend_power,
	.esd_check = lcm_esd_check,
	.set_backlight = lcm_setbacklight,
	.set_backlight_cmdq = lcm_setbacklight_cmdq,
	.ata_check = lcm_ata_check,
	.update = lcm_update,
	.switch_mode = lcm_switch_mode,
};
